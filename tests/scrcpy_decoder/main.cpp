// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  scrcpy 视频解码链路测试
//
//  目的：在没有真机、没有窗口的情况下，把“Annex-B 码流 → YUV 帧 → RGB 位图”
//  这条算路钉死。
//
//  ## 为什么用**颜色**断言，而不是"解出了几帧"
//
//  只数帧数的话，色度平面搞反、U/V 互换、stride 定位错、色彩矩阵用错，全都察觉不到
//  —— 它们都能"解出 10 帧"，只是画面颜色或位置不对。素材特意选**已知颜色的纯色/
//  双色**画面，于是每个像素都有确定的期望值。
//
//  ## 喂包方式刻意照抄生产路径
//
//  见 runProductionPath()：SPS/PPS 当作**一个** config 包（MediaCodec 的 csd-0
//  就是这个形状：SPS+PPS 拼在一起），经 H26xConfigMerger 前置合并到下一条媒体包，
//  而不是塞进 AVCodecContext::extradata。这与 MirrorSession::onFrameArrived 一致。
//
//  ## 素材的起始码混用了 3 字节与 4 字节两种
//
//  这是 x264 的实际行为（实测一份 860 字节的码流里 11 个 4 字节 + 2 个 3 字节），
//  所以切分器两种都得认 —— 只认 4 字节会把 IDR 整条漏掉。
// =============================================================================
#include <QByteArray>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QImage>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>
#include <cstring>

#include "ffmpegvideodecoder.h"
#include "h26xconfigmerger.h"
#include "scrcpyprotocol.h"
#include "videodecoder.h"
#include "yuvconvert.h"

using namespace Scrcpy;
using namespace ScrcpyProtocol;

namespace {

int g_failures = 0;
bool g_preferHardware = false;
int g_checks = 0;

/// 自己接管 Qt 的消息输出 —— 理由与 tests/scrcpy_parser 里相同：
/// Windows 上 stderr 被重定向时 Qt 会把日志转投 OutputDebugString，
/// 结果测试跑了却什么都看不到。直接写 stdout/stderr 并强制 UTF-8。
void messageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg)
{
    const bool toErr = (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg);
    QTextStream ts(toErr ? stderr : stdout);
    ts.setEncoding(QStringConverter::Utf8);
    ts << msg << Qt::endl;
}

void check(bool ok, const char* what, int line)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        qWarning("  FAIL  第 %d 行: %s", line, what);
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

// ---------------------------------------------------------------------------
//  素材
// ---------------------------------------------------------------------------

QByteArray readAsset(const char* name)
{
    const QString path = QStringLiteral(TEST_DATA_DIR "/%1").arg(QLatin1String(name));
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
    {
        qWarning("  无法读取素材：%s", qUtf8Printable(path));
        return {};
    }
    return f.readAll();
}

// ---------------------------------------------------------------------------
//  Annex-B 切分（3 字节与 4 字节起始码都要认）
// ---------------------------------------------------------------------------

struct Nal
{
    int type = -1;
    QByteArray bytes; ///< **含**起始码 —— 这样它就是一段可直接喂解码器的 Annex-B
    bool isConfig = false; ///< SPS/PPS（h264：7/8；h265：VPS/SPS/PPS = 32/33/34）
    bool isVcl = false;    ///< 切片数据
    bool isKey = false;    ///< 是否关键帧（用作 AVPacket 的 KEY 提示）
};

QList<Nal> splitAnnexB(const QByteArray& s, bool hevc)
{
    QList<Nal> out;
    const auto* p = reinterpret_cast<const uchar*>(s.constData());
    const int n = s.size();

    // 先找出所有起始码的位置与长度。
    QList<QPair<int, int>> starts; // (偏移, 起始码长度)
    int i = 0;
    while (i < n)
    {
        if (i + 3 < n && p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 0 && p[i + 3] == 1)
        {
            starts.append({i, 4});
            i += 4;
        }
        else if (i + 2 < n && p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1)
        {
            starts.append({i, 3});
            i += 3;
        }
        else
        {
            ++i;
        }
    }

    for (int k = 0; k < starts.size(); ++k)
    {
        const int begin = starts[k].first;
        const int end = (k + 1 < starts.size()) ? starts[k + 1].first : n;
        if (end <= begin)
        {
            continue;
        }

        const int payload = begin + starts[k].second;
        if (payload >= end)
        {
            continue;
        }
        const uchar hdr = p[payload];

        Nal nal;
        nal.bytes = QByteArray(reinterpret_cast<const char*>(p + begin), end - begin);

        if (hevc)
        {
            nal.type = (hdr >> 1) & 0x3F;
            nal.isConfig = (nal.type == 32 || nal.type == 33 || nal.type == 34);
            nal.isVcl = (nal.type <= 31);
            // HEVC 的 IRAP（BLA/IDR/CRA）在 16..23。
            nal.isKey = (nal.type >= 16 && nal.type <= 23);
        }
        else
        {
            nal.type = hdr & 0x1F;
            nal.isConfig = (nal.type == 7 || nal.type == 8);
            nal.isVcl = (nal.type >= 1 && nal.type <= 5);
            nal.isKey = (nal.type == 5);
        }

        out.append(nal);
    }

    return out;
}

// ---------------------------------------------------------------------------
//  按生产路径喂一遍
// ---------------------------------------------------------------------------

struct DecodeRun
{
    bool openOk = false;
    bool submitFailed = false;
    QString error;
    QList<VideoFrame> frames;
    int mediaPackets = 0;
    int configPackets = 0;
    int failedNalType = -1;   ///< 失败发生在哪条 NAL 上
    const char* failedStage = ""; ///< "config" 或 "media"
};

void drainInto(FfmpegVideoDecoder& dec, DecodeRun& run)
{
    for (;;)
    {
        VideoFrame f = dec.takeFrame();
        if (!f.isValid())
        {
            break;
        }
        run.frames.append(f);
    }
}

/// 把一段 Annex-B 码流按生产路径喂进**已打开**的解码器。
///
/// 抽成独立函数是为了让“会话重建”测试能把**同一个**解码器喂两遍
/// （open → 喂 → close → open → 喂）。
///
/// config 包只交给合并器（**不**送解码器），媒体包先过合并器再送解码器 ——
/// 与 MirrorSession::onFrameArrived 同构。useMerger=false 时改成把 config 包
/// 直接送解码器，用来验证"解码器本身也吃内联 config"这条退路。
void feedStream(FfmpegVideoDecoder& dec, const QByteArray& stream, quint32 codecId,
                bool useMerger, DecodeRun& run)
{
    const bool hevc = (codecId == kCodecH265);
    const QList<Nal> nals = splitAnnexB(stream, hevc);

    H26xConfigMerger merger;
    QByteArray pendingConfig;
    qint64 pts = 0;

    for (const Nal& nal : nals)
    {
        if (nal.isConfig)
        {
            // 连续几个 config NAL 合成**一个**包 —— MediaCodec 的 csd-0 就是这个形状。
            // 分开送会踩到合并器的"覆盖"语义（后一个盖掉前一个），从而丢掉 SPS。
            pendingConfig += nal.bytes;
            continue;
        }
        if (!nal.isVcl)
        {
            continue; // SEI / AUD 之类不参与解码
        }

        if (!pendingConfig.isEmpty())
        {
            ++run.configPackets;
            if (useMerger)
            {
                merger.merge(true, pendingConfig); // 生产路径：返回值丢掉，不送解码器
            }
            else
            {
                if (!dec.submit(-1, false, pendingConfig))
                {
                    run.submitFailed = true;
                    run.error = dec.lastError();
                    run.failedNalType = nal.type;
                    run.failedStage = "config";
                    return;
                }
                drainInto(dec, run);
            }
            pendingConfig.clear();
        }

        const QByteArray media = useMerger ? merger.merge(false, nal.bytes) : nal.bytes;
        ++run.mediaPackets;
        if (!dec.submit(pts, nal.isKey, media))
        {
            run.submitFailed = true;
            run.error = dec.lastError();
            run.failedNalType = nal.type;
            run.failedStage = "media";
            return;
        }
        drainInto(dec, run);

        pts += 100000; // 10 fps，单位微秒（与 scrcpy 流一致）
    }
}

DecodeRun runProductionPath(const QByteArray& stream, quint32 codecId, const QSize& size,
                            bool useMerger)
{
    DecodeRun run;

    SessionInfo info;
    info.codecId = codecId;
    info.videoSize = size;
    info.preferHardware = g_preferHardware;

    FfmpegVideoDecoder dec;
    run.openOk = dec.open(info);
    if (!run.openOk)
    {
        run.error = dec.lastError();
        return run;
    }

    feedStream(dec, stream, codecId, useMerger, run);
    if (g_preferHardware) qInfo().noquote() << dec.backendName();
    return run;
}

/// 打印一段码流的 NAL 类型序列 —— 素材结构一眼可见，排查时非常省事。
void dumpNals(const QByteArray& stream, bool hevc, const char* label)
{
    const QList<Nal> nals = splitAnnexB(stream, hevc);
    QString seq;
    int i = 0;
    for (const Nal& n : nals)
    {
        if (i++ >= 24)
        {
            seq += QStringLiteral(" …");
            break;
        }
        seq += QStringLiteral("%1%2 ").arg(n.type)
                   .arg(n.isConfig ? QStringLiteral("(cfg)") : (n.isKey ? QStringLiteral("(K)") : QString()));
    }
    qInfo("  %s：%lld 条 NAL → %s", label, qint64(nals.size()), qUtf8Printable(seq.trimmed()));
}

// ---------------------------------------------------------------------------
//  颜色断言
// ---------------------------------------------------------------------------

struct Rgb
{
    int r = 0;
    int g = 0;
    int b = 0;
};

Rgb pixelAt(const QImage& img, int x, int y)
{
    const QRgb p = img.pixel(x, y);
    return {qRed(p), qGreen(p), qBlue(p)};
}

QString rgbText(const Rgb& c)
{
    return QStringLiteral("R%1 G%2 B%3").arg(c.r).arg(c.g).arg(c.b);
}

// 纯红：ffmpeg 从 #FF0000 编码再解出，实测 R253 G0 B0。
bool looksRed(const Rgb& c) { return c.r >= 200 && c.g <= 60 && c.b <= 60; }
// 纯蓝：同理实测 R0 G0 B254。
bool looksBlue(const Rgb& c) { return c.b >= 200 && c.r <= 60 && c.g <= 60; }
// 绿：CSS 的 "green" 是 #008000（半亮绿），所以 G 只到 127 左右，不是 255。
bool looksGreen(const Rgb& c) { return c.g >= 80 && c.g <= 180 && c.r <= 60 && c.b <= 60; }

/// 把解码帧转成位图；失败返回空 QImage。
QImage toImage(const VideoFrame& f)
{
    // nv12ToRgb32() 需要目标画布已有尺寸；默认构造的 QImage 是 0×0，
    // 会直接走 source/target 检查的失败分支，所有像素断言都会变成“空图”。
    QImage img(f.size, QImage::Format_RGB32);
    if (!Yuv::nv12ToRgb32(f, img))
    {
        return QImage();
    }
    return img;
}

// ---------------------------------------------------------------------------
//  用例
// ---------------------------------------------------------------------------

void testSolidRed()
{
    qInfo("== 纯红 h264（走生产路径：config 经合并器）==");
    const QByteArray stream = readAsset("solid_red_64x64.h264");
    CHECK(!stream.isEmpty());

    const DecodeRun run = runProductionPath(stream, kCodecH264, QSize(64, 64), true);
    qInfo("  openOk=%d media包=%d config包=%d 帧=%lld 错误=%s",
          run.openOk, run.mediaPackets, run.configPackets, qint64(run.frames.size()),
          qUtf8Printable(run.error));

    CHECK(run.openOk);
    CHECK(!run.submitFailed);
    CHECK(run.frames.size() == 10);
    CHECK(run.configPackets == 1);
    CHECK(run.mediaPackets == 10);

    // 每一帧都验颜色：P 帧解错的话，只验第一帧是抓不到的。
    int redFrames = 0;
    bool geometryOk = true;
    for (const VideoFrame& f : run.frames)
    {
        if (f.size != QSize(64, 64))
        {
            geometryOk = false;
            continue;
        }
        // NV12 平面数据量与 stride / 尺寸必须自洽，否则渲染层会越界读。
        const int chromaW = 32;
        const int chromaH = 32;
        if (f.strideY != 64 || f.strideUV != chromaW * 2
            || f.data.size() != 64 * 64 + f.strideUV * chromaH)
        {
            geometryOk = false;
            continue;
        }
        if (f.pts < 0)
        {
            geometryOk = false;
        }

        const QImage img = toImage(f);
        if (img.isNull())
        {
            continue;
        }
        if (looksRed(pixelAt(img, 0, 0)) && looksRed(pixelAt(img, 32, 32))
            && looksRed(pixelAt(img, 63, 63)))
        {
            ++redFrames;
        }
        else if (redFrames >= 0 && f.pts == 0)
        {
            qWarning("  首帧像素不对：(0,0)=%s (32,32)=%s (63,63)=%s",
                     qUtf8Printable(rgbText(pixelAt(img, 0, 0))),
                     qUtf8Printable(rgbText(pixelAt(img, 32, 32))),
                     qUtf8Printable(rgbText(pixelAt(img, 63, 63))));
        }
    }

    CHECK(geometryOk);
    CHECK(redFrames == int(run.frames.size()));
}

void testHalfRedBlue()
{
    qInfo("== 左红右蓝 h264（抓平面 / 轴向搞错）==");
    const QByteArray stream = readAsset("half_red_blue_64x64.h264");
    CHECK(!stream.isEmpty());

    const DecodeRun run = runProductionPath(stream, kCodecH264, QSize(64, 64), true);
    CHECK(run.openOk);
    CHECK(!run.submitFailed);
    CHECK(run.frames.size() == 10);
    if (run.frames.isEmpty())
    {
        return;
    }

    const QImage img = toImage(run.frames.first());
    CHECK(!img.isNull());
    if (img.isNull())
    {
        return;
    }

    // 左半（x=5/30）必须红、右半（x=34/58）必须蓝。
    // U/V 互换 → 红蓝颠倒；横向镜像 → 左右颠倒；stride 错位 → 边界错乱。三种都会在这里露馅。
    const Rgb left1 = pixelAt(img, 5, 32);
    const Rgb left2 = pixelAt(img, 30, 32);
    const Rgb right1 = pixelAt(img, 34, 32);
    const Rgb right2 = pixelAt(img, 58, 32);
    qInfo("  (5,32)=%s (30,32)=%s (34,32)=%s (58,32)=%s",
          qUtf8Printable(rgbText(left1)), qUtf8Printable(rgbText(left2)),
          qUtf8Printable(rgbText(right1)), qUtf8Printable(rgbText(right2)));

    CHECK(looksRed(left1));
    CHECK(looksRed(left2));
    CHECK(looksBlue(right1));
    CHECK(looksBlue(right2));

    // 再验一行的远端（y=60）：抓"只在首行正确"这类行距 / stride 错误。
    CHECK(looksRed(pixelAt(img, 5, 60)));
    CHECK(looksBlue(pixelAt(img, 58, 60)));
    CHECK(looksRed(pixelAt(img, 5, 2)));
    CHECK(looksBlue(pixelAt(img, 58, 2)));
}

void testHevcGreen()
{
    qInfo("== 纯绿 h265（HEVC 编码映射 + 合并器）==");
    const QByteArray stream = readAsset("solid_green_64x64.h265");
    CHECK(!stream.isEmpty());

    const DecodeRun run = runProductionPath(stream, kCodecH265, QSize(64, 64), true);
    qInfo("  openOk=%d media包=%d config包=%d 帧=%lld 错误=%s",
          run.openOk, run.mediaPackets, run.configPackets, qint64(run.frames.size()),
          qUtf8Printable(run.error));

    CHECK(run.openOk);
    CHECK(!run.submitFailed);
    CHECK(!run.frames.isEmpty());

    const QImage img = toImage(run.frames.first());
    CHECK(!img.isNull());
    if (img.isNull())
    {
        return;
    }
    const Rgb c = pixelAt(img, 32, 32);
    qInfo("  (32,32)=%s", qUtf8Printable(rgbText(c)));
    CHECK(looksGreen(c));
}

void testConfigMustBeMerged()
{
    qInfo("== config 包必须经合并器（把“直接送解码器”这条死路钉住）==");
    //
    // 这条用例是在**确认一个约束**，不是在期待成功：
    //   SPS/PPS 单独成一包送给 FFmpeg 的 H.264 解码器会被拒（AVERROR_INVALIDDATA）。
    //   scrcpy 也正因为如此，在 decoder.c 里对 config 包直接 return（连
    //   avcodec_send_packet 都不调），并在 packet_merger.c 里把 config 前置到
    //   下一条媒体包上。所以“前置合并”不是优化，是**必要条件**。
    //   若将来换成能接受独立 config 包的实现，这条会失败，提醒我们把设计说明也改掉。
    const QByteArray stream = readAsset("solid_red_64x64.h264");
    CHECK(!stream.isEmpty());

    const DecodeRun bare = runProductionPath(stream, kCodecH264, QSize(64, 64), false);
    qInfo("  裸 config 包 -> 失败阶段=%s 失败NAL类型=%d 错误=%s", bare.failedStage,
          bare.failedNalType, qUtf8Printable(bare.error));

    CHECK(bare.openOk);
    CHECK(bare.submitFailed);      // 预期就是失败
    CHECK(!bare.error.isEmpty());  // 且必须给出可读原因
    CHECK(bare.frames.isEmpty());  // 一帧也解不出

    // 同一份码流走合并器则必须成功 —— 两者对照，才说明问题出在"config 怎么送"，
    // 而不是码流本身有毛病。
    const DecodeRun merged = runProductionPath(stream, kCodecH264, QSize(64, 64), true);
    CHECK(!merged.submitFailed);
    CHECK(merged.frames.size() == 10);
}

void testHevcNormalSize()
{
    qInfo("== 256x256 HEVC（正常硬解尺寸与 NV12 颜色）==");
    const auto run = runProductionPath(readAsset("solid_green_256x256.h265"), kCodecH265, QSize(256, 256), true);
    CHECK(run.openOk && !run.submitFailed);
    CHECK(run.frames.size() == 10);
    if (run.frames.isEmpty()) return;
    const auto image = toImage(run.frames.first());
    CHECK(image.size() == QSize(256, 256));
    if (!image.isNull()) {
        CHECK(looksGreen(pixelAt(image, 8, 8)));
        CHECK(looksGreen(pixelAt(image, 240, 240)));
    }
}

void testNv12OddDimensions()
{
    qInfo("== NV12 奇数有效尺寸（stride / 平面长度边界）==");
    VideoFrame f;
    f.size = QSize(5, 3);
    f.strideY = 5;
    f.strideUV = ((5 + 1) / 2) * 2;
    f.data = QByteArray(f.strideY * f.size.height()
                            + f.strideUV * ((f.size.height() + 1) / 2),
                        char(128));
    CHECK(f.isValid());
    // 有限范围黑（Y=16）与中性色度（UV=128）应为黑色。
    memset(f.data.data(), 16, f.strideY * f.size.height());
    memset(f.data.data() + f.yPlaneSize(), 128,
           f.data.size() - f.yPlaneSize());
    QImage img(f.size, QImage::Format_RGB32);
    CHECK(Yuv::nv12ToRgb32(f, img));
    const Rgb black = pixelAt(img, 4, 2);
    CHECK(black.r <= 2 && black.g <= 2 && black.b <= 2);

    // stride 不足以容纳 ceil(width/2)*2 字节时必须拒绝，不能越界读。
    f.strideUV = 4;
    QImage bad(f.size, QImage::Format_RGB32);
    CHECK(!Yuv::nv12ToRgb32(f, bad));
}

void testErrorPaths()
{
    qInfo("== 错误路径 ==");

    // 1) 不认识的 codec：必须明确失败，且给出可读原因（而不是默默当成 H.264 试）
    {
        FfmpegVideoDecoder dec;
        SessionInfo info;
        info.codecId = 0x12345678;
        info.videoSize = QSize(64, 64);
        CHECK(!dec.open(info));
        CHECK(!dec.lastError().isEmpty());
        qInfo("  未知 codec -> %s", qUtf8Printable(dec.lastError()));
    }

    // 2) 没 open 就 submit：必须失败并说明
    {
        FfmpegVideoDecoder dec;
        CHECK(!dec.submit(0, true, QByteArray("x")));
        CHECK(!dec.lastError().isEmpty());
        qInfo("  未打开就送包 -> %s", qUtf8Printable(dec.lastError()));
    }

    // 3) close() 可重复调用（未 open 时也应安全）
    {
        FfmpegVideoDecoder dec;
        dec.close();
        dec.close();
        CHECK(true); // 走到这里不崩即为通过
    }

    // 4) 空包是 no-op，不算失败
    {
        FfmpegVideoDecoder dec;
        SessionInfo info;
        info.codecId = kCodecH264;
        info.videoSize = QSize(64, 64);
        CHECK(dec.open(info));
        CHECK(dec.submit(0, true, QByteArray()));
        dec.close();
    }
}

void testSessionRebuild()
{
    qInfo("== 会话重建（open → 喂 → close → 再 open → 喂）==");
    const QByteArray stream = readAsset("solid_red_64x64.h264");
    CHECK(!stream.isEmpty());
    if (stream.isEmpty())
    {
        return;
    }

    FfmpegVideoDecoder dec;
    SessionInfo info;
    info.codecId = kCodecH264;
    info.videoSize = QSize(64, 64);

    CHECK(dec.open(info));
    DecodeRun first;
    feedStream(dec, stream, kCodecH264, true, first);
    qInfo("  第一轮帧数 = %lld，错误=%s", qint64(first.frames.size()),
          qUtf8Printable(first.error));
    CHECK(!first.submitFailed);
    CHECK(first.frames.size() == 10);

    // 会话重建：再 open 一次必须等价于全新开始 —— 解码器状态要收干净。
    // feedStream 每次都会新建 H26xConfigMerger，与生产路径下 MirrorSession 的做法一致。
    CHECK(dec.open(info));
    DecodeRun second;
    feedStream(dec, stream, kCodecH264, true, second);
    qInfo("  第二轮帧数 = %lld，错误=%s", qint64(second.frames.size()),
          qUtf8Printable(second.error));
    CHECK(!second.submitFailed);
    CHECK(second.frames.size() == 10);

    dec.close();
}

} // namespace

int main(int argc, char** argv)
{
    // 必须早于任何输出：见 messageHandler 的注释。
    qInstallMessageHandler(messageHandler);

    QCoreApplication app(argc, argv);
    g_preferHardware = app.arguments().contains(QStringLiteral("--hardware"));
    qInfo("素材目录：%s", TEST_DATA_DIR);

    // 先把素材结构打出来 —— 后面所有失败都能对照它判断"是码流的问题还是解码的问题"。
    dumpNals(readAsset("solid_red_64x64.h264"), false, "solid_red(h264)");
    dumpNals(readAsset("solid_green_64x64.h265"), true, "solid_green(h265)");

    testSolidRed();
    testHalfRedBlue();
    testHevcGreen();
    testHevcNormalSize();
    testNv12OddDimensions();
    testConfigMustBeMerged();
    testErrorPaths();
    testSessionRebuild();

    qInfo("");
    qInfo("检查 %d 项，失败 %d 项", g_checks, g_failures);
    qInfo("RESULT=%s", g_failures == 0 ? "OK" : "FAIL");
    return g_failures == 0 ? 0 : 1;
}
