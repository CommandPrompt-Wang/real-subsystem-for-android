// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  scrcpy 视频流线格式解析器测试
//
//  目的：在没有真机的情况下验证 ScrcpyStreamParser 的字节级行为。
//
//  权威来源是 scrcpy 4.1 上游源码（本机对照副本在 local/docs/reference/scrcpy/）：
//    - server/.../device/Streamer.java          服务端如何写 header
//    - server/.../device/DesktopConnection.java 设备名字段
//    - app/src/demuxer.c                        客户端如何读（本测试镜像它）
//
//  做法：用真实的服务端写法**手工构造**字节流，再断言解析结果。
//  重点是“分片无关性”—— 网络一次 recv 拿不全一个协议单元，所以逐字节喂
//  必须与一次性喂得到完全相同的事件序列。
// =============================================================================
#include <QByteArray>
#include <QCoreApplication>
#include <QDebug>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringConverter>
#include <QTextStream>
#include <QtEndian>

#include <cstdio>

#include "audiostreamparser.h"
#include "h26xconfigmerger.h"
#include "scrcpyprotocol.h"
#include "scrcpystreamparser.h"

using namespace ScrcpyProtocol;
using namespace Scrcpy;

namespace {

int g_failures = 0;
int g_checks = 0;

/// 自己接管 Qt 的消息输出。
///
/// 不这么做的话，输出在 Windows 上会"凭空消失"：Qt 检测到 stderr 不是控制台
/// （被管道/重定向接走时就是这种情况），就把 qInfo/qWarning 转投 OutputDebugString，
/// 于是重定向到文件时一片空白 —— 测试明明跑了、却什么也看不到。
/// 直接按级别写 stdout/stderr 并强制 UTF-8，行为和构建方式、重定向方式都无关。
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
//  按服务端写法构造字节流
// ---------------------------------------------------------------------------

void appendBE32(QByteArray& out, quint32 value)
{
    char buf[4];
    qToBigEndian<quint32>(value, reinterpret_cast<uchar*>(buf));
    out.append(buf, 4);
}

void appendBE64(QByteArray& out, quint64 value)
{
    char buf[8];
    qToBigEndian<quint64>(value, reinterpret_cast<uchar*>(buf));
    out.append(buf, 8);
}

/// 64 字节定长设备名字段：UTF-8、NUL 补齐、最长 63 字节（DesktopConnection.java:155-165）。
QByteArray deviceNameField(const QByteArray& name)
{
    const int limit = int(kDeviceNameFieldLength) - 1;
    const int len = qMin(name.size(), limit);
    QByteArray out(kDeviceNameFieldLength, '\0');
    for (int i = 0; i < len; ++i)
    {
        out[i] = name.at(i);
    }
    return out;
}

/// session 包：writeSessionMeta() 写的是 4B flags + 4B width + 4B height（全大端），
/// 不是 8 字节 pts。flags 最高位恒为 1，最低位是"客户端 resize"标志。
QByteArray sessionHeader(quint32 width, quint32 height, bool clientResized)
{
    QByteArray out;
    appendBE32(out, 0x80000000u | (clientResized ? 1u : 0u));
    appendBE32(out, width);
    appendBE32(out, height);
    Q_ASSERT(out.size() == kPacketHeaderSize);
    return out;
}

/// 媒体包：8B ptsAndFlags + 4B packetSize（大端）+ 负载。
QByteArray mediaPacket(quint64 pts, bool config, bool keyFrame, const QByteArray& payload)
{
    quint64 ptsAndFlags = pts;
    if (config)
    {
        ptsAndFlags = kPacketFlagConfig;
    }
    else if (keyFrame)
    {
        ptsAndFlags |= kPacketFlagKeyFrame;
    }

    QByteArray out;
    appendBE64(out, ptsAndFlags);
    appendBE32(out, quint32(payload.size()));
    out.append(payload);
    Q_ASSERT(out.size() == kPacketHeaderSize + payload.size());
    return out;
}

// ---------------------------------------------------------------------------
//  事件记录
// ---------------------------------------------------------------------------

struct Event
{
    enum class Kind
    {
        DeviceName,
        Codec,
        Session,
        Frame,
        Fatal,
    };

    Kind kind = Kind::Fatal;
    QString text;        // DeviceName / Fatal
    quint32 codec = 0;   // Codec
    QSize size;          // Session
    bool clientResized = false;
    quint64 pts = 0;     // Frame
    bool hasPts = false;
    bool keyFrame = false;
    QByteArray data;
};

/// 把解析器发出的事件按顺序收集下来；用 parser 作 context，parser 死掉自动断开。
struct Recorder
{
    QList<Event> events;

    void attach(ScrcpyStreamParser* parser)
    {
        QObject::connect(parser, &ScrcpyStreamParser::deviceNameParsed, parser,
                         [this](const QString& name) {
                             Event e;
                             e.kind = Event::Kind::DeviceName;
                             e.text = name;
                             events.append(e);
                         });
        QObject::connect(parser, &ScrcpyStreamParser::codecParsed, parser,
                         [this](quint32 codecId) {
                             Event e;
                             e.kind = Event::Kind::Codec;
                             e.codec = codecId;
                             events.append(e);
                         });
        QObject::connect(
            parser, &ScrcpyStreamParser::sessionParsed, parser,
            [this](const QSize& size, bool clientResized) {
                Event e;
                e.kind = Event::Kind::Session;
                e.size = size;
                e.clientResized = clientResized;
                events.append(e);
            });
        QObject::connect(
            parser, &ScrcpyStreamParser::frameParsed, parser,
            [this](quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data) {
                Event e;
                e.kind = Event::Kind::Frame;
                e.pts = pts;
                e.hasPts = hasPts;
                e.keyFrame = keyFrame;
                e.data = data;
                events.append(e);
            });
        QObject::connect(parser, &ScrcpyStreamParser::fatalError, parser,
                         [this](const QString& reason) {
                             Event e;
                             e.kind = Event::Kind::Fatal;
                             e.text = reason;
                             events.append(e);
                         });
    }
};

// ---------------------------------------------------------------------------
//  构造规范样本流
// ---------------------------------------------------------------------------

const QByteArray kDeviceName = "Pixel 7 Pro";

/// 一个覆盖全部包型的样本流：
///   设备名 → codec → session(1080x2400) → config 包 → 关键帧 → 普通帧 → session(720x1280, resize)
QByteArray sampleStream(bool withDummyByte)
{
    QByteArray stream;
    if (withDummyByte)
    {
        stream.append('\0'); // forward 模式：服务端在第一个 socket 上先写 1 字节
    }
    stream.append(deviceNameField(kDeviceName));
    appendBE32(stream, kCodecH264);
    stream.append(sessionHeader(1080, 2400, false));
    stream.append(mediaPacket(0, /*config=*/true, false, QByteArray("avcC-sps-pps")));
    stream.append(mediaPacket(12345, /*config=*/false, /*keyFrame=*/true, QByteArray("IDR!!")));
    stream.append(mediaPacket(99999, /*config=*/false, false, QByteArray("P")));
    stream.append(sessionHeader(720, 1280, true));
    return stream;
}

/// 把样本流的期望事件写死下来，供两条测试（一次性喂 / 逐字节喂）共用。
QList<Event> expectedSampleEvents()
{
    QList<Event> want;

    Event name;
    name.kind = Event::Kind::DeviceName;
    name.text = QString::fromLatin1(kDeviceName);
    want.append(name);

    Event codec;
    codec.kind = Event::Kind::Codec;
    codec.codec = kCodecH264;
    want.append(codec);

    Event s1;
    s1.kind = Event::Kind::Session;
    s1.size = QSize(1080, 2400);
    s1.clientResized = false;
    want.append(s1);

    Event cfg;
    cfg.kind = Event::Kind::Frame;
    cfg.hasPts = false;
    cfg.keyFrame = false;
    cfg.data = QByteArray("avcC-sps-pps");
    want.append(cfg);

    Event key;
    key.kind = Event::Kind::Frame;
    key.pts = 12345;
    key.hasPts = true;
    key.keyFrame = true;
    key.data = QByteArray("IDR!!");
    want.append(key);

    Event normal;
    normal.kind = Event::Kind::Frame;
    normal.pts = 99999;
    normal.hasPts = true;
    normal.keyFrame = false;
    normal.data = QByteArray("P");
    want.append(normal);

    Event s2;
    s2.kind = Event::Kind::Session;
    s2.size = QSize(720, 1280);
    s2.clientResized = true;
    want.append(s2);

    return want;
}

bool sameEvent(const Event& a, const Event& b)
{
    if (a.kind != b.kind)
    {
        return false;
    }
    switch (a.kind)
    {
    case Event::Kind::DeviceName:
    case Event::Kind::Fatal:
        return a.text == b.text;
    case Event::Kind::Codec:
        return a.codec == b.codec;
    case Event::Kind::Session:
        return a.size == b.size && a.clientResized == b.clientResized;
    case Event::Kind::Frame:
        return a.pts == b.pts && a.hasPts == b.hasPts && a.keyFrame == b.keyFrame
               && a.data == b.data;
    }
    return false;
}

void compareEvents(const QList<Event>& got, const QList<Event>& want, const char* label)
{
    if (got.size() != want.size())
    {
        ++g_failures;
        ++g_checks;
        qWarning("  FAIL  %s: 事件条数 %lld != 期望 %lld", label, qint64(got.size()),
                 qint64(want.size()));
        for (const Event& e : got)
        {
            qWarning("         实际: kind=%d pts=%llu hasPts=%d key=%d size=%dx%d bytes=%lld",
                     int(e.kind), e.pts, int(e.hasPts), int(e.keyFrame), e.size.width(),
                     e.size.height(), qint64(e.data.size()));
        }
        return;
    }
    for (int i = 0; i < got.size(); ++i)
    {
        ++g_checks;
        if (!sameEvent(got.at(i), want.at(i)))
        {
            ++g_failures;
            qWarning("  FAIL  %s: 第 %d 个事件不匹配（kind=%d/%d）", label, i, int(got.at(i).kind),
                     int(want.at(i).kind));
        }
    }
}

// ---------------------------------------------------------------------------
//  测试
// ---------------------------------------------------------------------------

/// 一次性喂入：最基本的路径。
void testWholeFeed()
{
    qInfo("--- 一次性喂入完整样本流 ---");
    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);

    parser.feed(sampleStream(false));
    compareEvents(rec.events, expectedSampleEvents(), "whole-feed");
}

/// 逐字节喂入：模拟最坏情况的分片。
/// 网络一次 recv 不保证拿全一个协议单元 —— header 被切开、设备名被切开都必须能拼回来。
void testByteByByteFeed()
{
    qInfo("--- 逐字节喂入同一样本流（分片无关性）---");
    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);

    const QByteArray stream = sampleStream(false);
    for (int i = 0; i < stream.size(); ++i)
    {
        parser.feed(stream.mid(i, 1));
    }
    compareEvents(rec.events, expectedSampleEvents(), "byte-by-byte");
}

/// 任意切点喂入：比逐字节更随机，能覆盖"一次拿半个 header"这类边界。
void testChunkedFeed()
{
    qInfo("--- 按不规则分片喂入（覆盖 header 跨界）---");
    const QByteArray stream = sampleStream(false);
    const QList<int> cuts{1, 3, 7, 16, 63, 64, 65, 66, 70, 71, 79, 80, 100, 512};

    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);

    int pos = 0;
    int ci = 0;
    while (pos < stream.size())
    {
        const int n = qMin(cuts.at(ci % cuts.size()), stream.size() - pos);
        parser.feed(stream.mid(pos, n));
        pos += n;
        ++ci;
    }
    compareEvents(rec.events, expectedSampleEvents(), "chunked");
}

/// forward 模式：流以 1 字节 dummy byte 开头。
void testDummyByte()
{
    qInfo("--- forward 模式的 dummy byte ---");
    ScrcpyStreamParser parser;
    parser.setExpectDummyByte(true);
    Recorder rec;
    rec.attach(&parser);

    parser.feed(sampleStream(true));
    compareEvents(rec.events, expectedSampleEvents(), "dummy-byte");
}

/// 设备名恰好 63 字节（服务端上限）以及超长被截断。
void testDeviceNameEdges()
{
    qInfo("--- 设备名长度边界 ---");

    // 63 字节：正好填满"留一个 NUL"的上限。
    const QByteArray full63(63, 'x');
    {
        QByteArray stream;
        stream.append(deviceNameField(full63));
        appendBE32(stream, kCodecH264);

        ScrcpyStreamParser parser;
        Recorder rec;
        rec.attach(&parser);
        parser.feed(stream);

        ++g_checks;
        if (rec.events.isEmpty() || rec.events.first().text.size() != 63)
        {
            ++g_failures;
            qWarning("  FAIL  63 字节设备名未被完整读出");
        }
    }

    // 超过 63：应截断到 63，且不把第 64 字节的 NUL 之外的垃圾读进来。
    {
        QByteArray stream;
        stream.append(deviceNameField(QByteArray(200, 'y')));
        appendBE32(stream, kCodecH264);

        ScrcpyStreamParser parser;
        Recorder rec;
        rec.attach(&parser);
        parser.feed(stream);

        ++g_checks;
        if (rec.events.isEmpty() || rec.events.first().text.size() != 63)
        {
            ++g_failures;
            qWarning("  FAIL  超长设备名未按 63 字节截断（实际 %lld）",
                     rec.events.isEmpty() ? qint64(-1) : qint64(rec.events.first().text.size()));
        }
    }
}

/// 头部（设备名 + codec）之后立即报错的致命情形。
void fatalAfterHeader(quint32 codecId, const char* label)
{
    QByteArray stream;
    stream.append(deviceNameField(kDeviceName));
    appendBE32(stream, codecId);

    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);
    parser.feed(stream);

    // 期望恰好 3 条：设备名 → codec → fatal。
    // codecParsed 特意排在 fatalError 之前发，这样日志里能看到设备端报的具体数值。
    const int wantCount = 3;
    bool ok = (rec.events.size() == wantCount)
              && rec.events.at(0).kind == Event::Kind::DeviceName
              && rec.events.at(1).kind == Event::Kind::Codec
              && rec.events.at(2).kind == Event::Kind::Fatal;

    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        qWarning("  FAIL  %s：期望 设备名+codec+fatal 共 %d 条事件，实际 %lld 条", label,
                 wantCount, qint64(rec.events.size()));
    }

    // 之后喂什么都不能再产出事件（终态）。
    const int before = rec.events.size();
    parser.feed(sampleStream(false));
    ++g_checks;
    if (rec.events.size() != before)
    {
        ++g_failures;
        qWarning("  FAIL  %s：进入终态后仍在产出事件", label);
    }
}

void testFatalCodec()
{
    qInfo("--- 致命 codec id ---");
    fatalAfterHeader(kCodecDisabled, "codec=0（显式禁用）");
    fatalAfterHeader(kCodecConfigError, "codec=1（配置失败）");
    fatalAfterHeader(0xdeadbeef, "未知 codec");
}

/// 长度为 0 的媒体包：demuxer.c:146-149 同样直接判错。
/// 这里必须堵住 —— 否则"等 0 字节"永远满足，解析器会死循环。
void testFatalZeroLengthPacket()
{
    qInfo("--- 长度为 0 的媒体包 ---");
    QByteArray stream;
    stream.append(deviceNameField(kDeviceName));
    appendBE32(stream, kCodecH264);
    stream.append(sessionHeader(1080, 2400, false));
    appendBE64(stream, 12345); // pts
    appendBE32(stream, 0);     // packet size = 0

    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);
    parser.feed(stream); // 不能挂住

    ++g_checks;
    if (rec.events.isEmpty() || rec.events.last().kind != Event::Kind::Fatal)
    {
        ++g_failures;
        qWarning("  FAIL  0 长度媒体包未触发 fatalError");
    }
}

/// 尺寸为 0 的 session 包：demuxer.c:247-251 判错。
void testFatalZeroSizeSession()
{
    qInfo("--- 尺寸为 0 的 session 包 ---");
    QByteArray stream;
    stream.append(deviceNameField(kDeviceName));
    appendBE32(stream, kCodecH264);
    stream.append(sessionHeader(0, 2400, false));

    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);
    parser.feed(stream);

    ++g_checks;
    if (rec.events.isEmpty() || rec.events.last().kind != Event::Kind::Fatal)
    {
        ++g_failures;
        qWarning("  FAIL  0 尺寸 session 包未触发 fatalError");
    }
}

/// 全量重置后应能重新完整解析一遍（复用解析器对象，例如重连场景）。
void testReset()
{
    qInfo("--- reset() 后可复用 ---");
    ScrcpyStreamParser parser;
    Recorder rec;
    rec.attach(&parser);

    parser.feed(sampleStream(false));
    const int first = rec.events.size();

    parser.reset();
    rec.events.clear();
    parser.feed(sampleStream(false));

    ++g_checks;
    if (rec.events.size() != first)
    {
        ++g_failures;
        qWarning("  FAIL  reset 后事件数 %lld != 首次 %d", qint64(rec.events.size()), first);
    }
}

/// codec id 的 ASCII 常量必须与 codecName() 对得上 —— 防止手抄十六进制抄错。
// ---------------------------------------------------------------------------
//  音频流（AudioStreamParser）
// ---------------------------------------------------------------------------

/// 12 字节包头：[8B pts|flags][4B size]，大端（Streamer.java:78-92）。
QByteArray audioPacket(const QByteArray& payload, quint64 pts = 12345)
{
    QByteArray header(12, '\0');
    for (int i = 0; i < 8; ++i)
    {
        header[i] = char((pts >> (56 - i * 8)) & 0xFF);
    }
    const quint32 size = quint32(payload.size());
    for (int i = 0; i < 4; ++i)
    {
        header[8 + i] = char((size >> (24 - i * 8)) & 0xFF);
    }
    return header + payload;
}

/// 4 字节 codec id，大端。
QByteArray audioCodecId(quint32 id)
{
    QByteArray bytes(4, '\0');
    for (int i = 0; i < 4; ++i)
    {
        bytes[i] = char((id >> (24 - i * 8)) & 0xFF);
    }
    return bytes;
}

QByteArray sampleAudioStream()
{
    QByteArray stream;
    stream += audioCodecId(kCodecRaw);
    stream += audioPacket(QByteArray("\x01\x02\x03\x04", 4));
    stream += audioPacket(QByteArray("abcdefgh", 8));
    return stream;
}

/// 收集 AudioStreamParser 的信号，方便逐条比对。
struct AudioRec
{
    QList<quint32> codecs;
    QList<QByteArray> pcm;
    QList<QString> errors;
    bool disabled = false;

    void attach(AudioStreamParser* parser)
    {
        QObject::connect(parser, &AudioStreamParser::codecParsed, [this](quint32 id) {
            codecs.append(id);
        });
        QObject::connect(parser, &AudioStreamParser::streamDisabled, [this]() {
            disabled = true;
        });
        QObject::connect(parser, &AudioStreamParser::pcmParsed, [this](const QByteArray& data) {
            pcm.append(data);
        });
        QObject::connect(parser, &AudioStreamParser::fatalError, [this](const QString& reason) {
            errors.append(reason);
        });
    }
};

void testAudioWholeFeed()
{
    qInfo("--- 音频流：一次性喂入 ---");
    AudioStreamParser parser;
    AudioRec rec;
    rec.attach(&parser);

    parser.feed(sampleAudioStream());

    CHECK(rec.codecs.size() == 1);
    CHECK(rec.codecs.value(0) == kCodecRaw);
    CHECK(rec.pcm.size() == 2);
    CHECK(rec.pcm.value(0) == QByteArray("\x01\x02\x03\x04", 4));
    CHECK(rec.pcm.value(1) == QByteArray("abcdefgh", 8));
    CHECK(!rec.disabled);
    CHECK(rec.errors.isEmpty());
}

void testAudioByteByByteFeed()
{
    qInfo("--- 音频流：逐字节喂入（分片无关性）---");
    AudioStreamParser parser;
    AudioRec rec;
    rec.attach(&parser);

    const QByteArray stream = sampleAudioStream();
    for (char byte : stream)
    {
        parser.feed(QByteArray(1, byte));
    }

    CHECK(rec.pcm.size() == 2);
    CHECK(rec.pcm.value(1) == QByteArray("abcdefgh", 8));
    CHECK(rec.codecs.value(0) == kCodecRaw);
}

void testAudioDisabled()
{
    qInfo("--- 音频流：设备端禁用（codec id = 0）---");
    AudioStreamParser parser;
    AudioRec rec;
    rec.attach(&parser);

    parser.feed(audioCodecId(kCodecDisabled));

    CHECK(rec.disabled);
    CHECK(rec.pcm.isEmpty());
    CHECK(rec.errors.isEmpty());
}

void testAudioConfigError()
{
    qInfo("--- 音频流：设备端配置错误（codec id = 1）---");
    AudioStreamParser parser;
    AudioRec rec;
    rec.attach(&parser);

    parser.feed(audioCodecId(kCodecConfigError));

    CHECK(!rec.disabled);
    CHECK(rec.errors.size() == 1);
}

void testAudioUnsupportedCodec()
{
    qInfo("--- 音频流：不支持的编码（我们只请求 raw）---");
    AudioStreamParser parser;
    AudioRec rec;
    rec.attach(&parser);

    parser.feed(audioCodecId(kCodecOpus) + audioPacket(QByteArray(4, 'x')));

    CHECK(rec.errors.size() == 1);
    CHECK(rec.pcm.isEmpty());
}

void testAudioEmptyPacket()
{
    qInfo("--- 音频流：空包跳过，后续照常 ---");
    AudioStreamParser parser;
    AudioRec rec;
    rec.attach(&parser);

    QByteArray stream = audioCodecId(kCodecRaw);
    stream += audioPacket(QByteArray());          // 0 长度
    stream += audioPacket(QByteArray("\xAA\xBB", 2));
    parser.feed(stream);

    CHECK(rec.pcm.size() == 1);
    CHECK(rec.pcm.value(0) == QByteArray("\xAA\xBB", 2));
}

void testCodecConstants()
{
    qInfo("--- codec id 常量自洽性 ---");

    struct Case
    {
        quint32 id;
        const char* ascii;
    };
    const Case cases[] = {
        {kCodecH264, "h264"}, {kCodecH265, "h265"}, {kCodecAv1, "av1"}, {kCodecVp8, "vp8"},
        {kCodecVp9, "vp9"},   {kCodecOpus, "opus"}, {kCodecAac, "aac"}, {kCodecFlac, "flac"},
        {kCodecRaw, "raw"},
    };

    for (const Case& c : cases)
    {
        // 服务端发的是 4 字节 ASCII，客户端用 sc_read32be() 大端读成 uint32
        //（demuxer.c:62-70）。所以数值 = b0<<24 | b1<<16 | b2<<8 | b3。
        // 短名字（av1 / vp8 / vp9 / aac / raw）左侧补 NUL。
        const QString ascii = QString::fromLatin1(c.ascii);
        quint32 expect = 0;
        for (int i = 0; i < 4; ++i)
        {
            const int src = i - (4 - ascii.size());
            const quint32 byte = (src >= 0) ? quint32(ascii.at(src).unicode()) : 0u;
            expect = (expect << 8) | byte;
        }

        ++g_checks;
        if (c.id != expect)
        {
            ++g_failures;
            qWarning("  FAIL  codec 常量 %s 抄错：0x%08x 应为 0x%08x", c.ascii, c.id, expect);
        }

        ++g_checks;
        if (codecName(c.id).isEmpty())
        {
            ++g_failures;
            qWarning("  FAIL  codecName(0x%08x) 返回空", c.id);
        }
    }
}

// ---------------------------------------------------------------------------
//  控制通道消息
// ---------------------------------------------------------------------------

/// SetDisplayPower 的线格式必须与服务端的分派编号一字不差。
///
/// 这类错误不会崩、不会报错，只会让功能静默失效（屏幕控制点了没反应），
/// 所以值得钉住：编号取自 control_msg.h:29-53 的枚举下标，而它与服务端
/// ControlMessageReader.java:27-69 的分派顺序是**必须同步**的两份东西，
/// 版本一升就可能错位。
void testControlMessages()
{
    qInfo("--- 控制通道消息：SetDisplayPower 线格式 ---");

    // 逐字节对照 app/src/control_msg.c:154-156 —— 那里就是 buf[0]=type、buf[1]=on，
    // 返回长度 2。0x0A 即枚举下标 10（0..9 已被注入类消息占满）。
    struct Case
    {
        bool on;
        const char* hex;
    };
    const Case cases[] = {{false, "0a 00"}, {true, "0a 01"}};

    for (const Case& c : cases)
    {
        const QByteArray msg = setDisplayPowerMessage(c.on);
        ++g_checks;
        if (msg.toHex(' ') != QByteArray(c.hex))
        {
            ++g_failures;
            qWarning("  FAIL  SetDisplayPower(%s) 应为 [%s]，实为 [%s]",
                     c.on ? "true" : "false", c.hex, msg.toHex(' ').constData());
        }
    }

    qInfo("--- 控制通道消息：InjectKeycode 线格式（亮屏 / 熄屏 键）---");

    // 逐字节对照 app/src/control_msg.c:107-112 —— 返回长度 14，keycode/repeat/metastate
    // 都是**大端 32 位**。大端这条最容易写错：写成小端的话 keycode 会变成 0xE0000000，
    // 按下去毫无反应，而且不会报任何错 —— 只能靠这里钉住。
    //
    // 用 WAKEUP(224=0xE0) / SLEEP(223=0xDF) 而不是 POWER(26)：界面上“亮屏”“熄屏”
    // 是两个确定方向，确定性键才对得上，也不需要客户端去猜当前屏态。
    struct KeyCase
    {
        quint8 action;
        qint32 keycode;
        const char* hex;
    };
    const KeyCase keyCases[] = {
        {kActionDown, kKeycodeWakeup, "00 00 00 00 00 e0 00 00 00 00 00 00 00 00"},
        {kActionUp, kKeycodeWakeup, "00 01 00 00 00 e0 00 00 00 00 00 00 00 00"},
        {kActionDown, kKeycodeSleep, "00 00 00 00 00 df 00 00 00 00 00 00 00 00"},
        {kActionUp, kKeycodeSleep, "00 01 00 00 00 df 00 00 00 00 00 00 00 00"},
    };

    for (const KeyCase& c : keyCases)
    {
        const QByteArray msg = injectKeycodeMessage(c.action, c.keycode);
        ++g_checks;
        if (msg.size() != 14)
        {
            ++g_failures;
            qWarning("  FAIL  InjectKeycode 长度应为 14，实为 %d", int(msg.size()));
            continue;
        }
        if (msg.toHex(' ') != QByteArray(c.hex))
        {
            ++g_failures;
            qWarning("  FAIL  InjectKeycode(action=%d, keycode=%d) 应为 [%s]，实为 [%s]",
                     int(c.action), int(c.keycode), c.hex, msg.toHex(' ').constData());
        }
    }

    qInfo("--- 控制通道消息：SetClipboard 线格式 ---");
    ++g_checks;
    {
        const QByteArray msg = setClipboardMessage(QStringLiteral("hello"));
        const QByteArray expectedPrefix =
            QByteArray::fromHex("09ffffffffffffffff00");
        if (msg.size() != 19
            || msg.left(10) != expectedPrefix
            || quint32((quint8(msg.at(10)) << 24)
                       | (quint8(msg.at(11)) << 16)
                       | (quint8(msg.at(12)) << 8)
                       | quint8(msg.at(13))) != 5
            || msg.mid(14) != QByteArray("hello"))
        {
            ++g_failures;
            qWarning("  FAIL  SetClipboard 线格式错误：%s", msg.toHex(' ').constData());
        }
        if (kControlMsgTypeSetClipboard != 9)
        {
            ++g_failures;
            qWarning("  FAIL  SetClipboard 编号应为 9");
        }
    }

    // 编号/键码本身就是契约：
    //   INJECT_KEYCODE 是枚举第一个（0），SET_DISPLAY_POWER 是第 11 个（10）；
    //   KEYCODE_SLEEP=223、KEYCODE_WAKEUP=224 是 Android 的固定常量，改错就是"按了没反应"。
    ++g_checks;
    if (kControlMsgTypeInjectKeycode != 0 || kControlMsgTypeSetDisplayPower != 10
        || kControlMsgTypeStartApp != 16 || kControlMsgTypeResetVideo != 17
        || kKeycodeSleep != 223 || kKeycodeWakeup != 224)
    {
        ++g_failures;
        qWarning("  FAIL  控制消息编号/键码常量被改动：inject=%d setPower=%d startApp=%d "
                 "reset=%d sleep=%d wakeup=%d",
                 int(kControlMsgTypeInjectKeycode), int(kControlMsgTypeSetDisplayPower),
                 int(kControlMsgTypeStartApp), int(kControlMsgTypeResetVideo),
                 int(kKeycodeSleep), int(kKeycodeWakeup));
    }

    qInfo("--- 控制通道消息：ResetVideo 线格式 ---");

    // 空载荷类型，**只有 1 个字节**（control_msg.c:197-206 与其它 createEmpty 类型共用）。
    // 中途挂到跑着的连接上时要靠它让服务端重吐 SPS/PPS + 关键帧，编号错一位就是
    // "按下去毫无反应，画面永远黑着"。
    ++g_checks;
    {
        const QByteArray msg = resetVideoMessage();
        if (msg.size() != 1 || msg.toHex() != QByteArray("11"))
        {
            ++g_failures;
            qWarning("  FAIL  ResetVideo 应为 1 字节 [11]，实为 [%s]（%d 字节）",
                     msg.toHex(' ').constData(), int(msg.size()));
        }
    }
    ++g_checks;
    if (kControlMsgTypeResetVideo != 17)
    {
        ++g_failures;
        qWarning("  FAIL  RESET_VIDEO 编号应为 17，实为 %d", int(kControlMsgTypeResetVideo));
    }

    qInfo("--- 控制通道消息：StartApp 线格式 ---");

    // 载荷用的是 **tiny string**（长度只有 1 字节，control_msg.c:182 write_string_tiny），
    // 不是 injectText 那种 4 字节大端长度。写成 4 字节的话服务端会按另一个长度解析，
    // 表现同样是"点了没反应"。
    ++g_checks;
    {
        const QByteArray msg = startAppMessage(QStringLiteral("com.example.app"));
        // 16 | 0x0f（"com.example.app" 共 15 字节）| UTF-8
        const QByteArray expect = QByteArray::fromHex("10") + QByteArray(1, char(0x0f))
                                  + QByteArray("com.example.app");
        if (msg != expect)
        {
            ++g_failures;
            qWarning("  FAIL  StartApp 线格式应为 [10 0f ...]，实为 [%s]（%d 字节）",
                     msg.toHex(' ').constData(), int(msg.size()));
        }
    }
    ++g_checks;
    if (kControlMsgTypeStartApp != 16)
    {
        ++g_failures;
        qWarning("  FAIL  START_APP 编号应为 16，实为 %d", int(kControlMsgTypeStartApp));
    }

    qInfo("--- 控制通道消息：LifecycleTarget 线格式 ---");
    ++g_checks;
    {
        const QByteArray msg = setLifecycleTargetMessage(QStringLiteral("com.example.app"));
        QByteArray expect;
        appendBE32(expect, 15);
        expect.prepend(char(kControlMsgTypeSetLifecycleTarget));
        expect.append("com.example.app");
        if (msg != expect)
        {
            ++g_failures;
            qWarning("  FAIL  LifecycleTarget 线格式错误，实为 [%s]（%d 字节）",
                     msg.toHex(' ').constData(), int(msg.size()));
        }
    }

    qInfo("--- 控制通道消息：ActivityEventDebug 线格式 ---");
    ++g_checks;
    {
        const QByteArray on = setActivityEventDebugMessage(true);
        const QByteArray expectOn = QByteArray::fromHex("18") + QByteArray(1, char(1));
        if (on != expectOn)
        {
            ++g_failures;
            qWarning("  FAIL  ActivityEventDebug(enabled) 线格式错误，实为 [%s]",
                     on.toHex(' ').constData());
        }
    }
    ++g_checks;
    {
        const QByteArray off = setActivityEventDebugMessage(false);
        const QByteArray expectOff = QByteArray::fromHex("18") + QByteArray(1, char(0));
        if (off != expectOff)
        {
            ++g_failures;
            qWarning("  FAIL  ActivityEventDebug(disabled) 线格式错误，实为 [%s]",
                     off.toHex(' ').constData());
        }
    }

    qInfo("--- 控制通道消息：ReportActivityState 线格式 ---");
    ++g_checks;
    {
        const QByteArray msg = reportActivityStateMessage();
        const QByteArray expect = QByteArray(1, char(kControlMsgTypeReportActivityState));
        if (msg != expect)
        {
            ++g_failures;
            qWarning("  FAIL  ReportActivityState 线格式错误，实为 [%s]",
                     msg.toHex(' ').constData());
        }
    }
}

// ---------------------------------------------------------------------------
//  虚拟屏 display id 解析
// ---------------------------------------------------------------------------

/// “应用设置”/“扫一扫”要靠 `am start --display <id>`，而 id 只能从服务端这行日志里抠
/// （NewDisplayCapture.java:238）。抠错了不会崩，只会把界面送到别的屏上 —— 静默的错，
/// 所以要在这里钉死。
void testParseVirtualDisplayId()
{
    qInfo("--- 虚拟屏 display id：从服务端日志里抠 (id=N) ---");

    // 实测原版 v4.1 打出来的就是这一行（见 build/_vdprobe.ps1 的设备实测）。
    CHECK(parseVirtualDisplayId(QStringLiteral("New display: 1080x2340/480 (id=8)")) == 8);

    // 日志行可能带着我们的转发前缀，也可能尺寸/密度不同 —— 都不该影响结果。
    CHECK(parseVirtualDisplayId(QStringLiteral("[server] INFO: New display: 720x1560/320 (id=12)")) == 12);
    CHECK(parseVirtualDisplayId(QStringLiteral("New display: 1280x960/160 (id=100)")) == 100);

    // 不是那一行 -> -1（调用方据此认为"还没拿到"）。
    CHECK(parseVirtualDisplayId(QStringLiteral("New display: 1080x2340/480")) == -1);
    CHECK(parseVirtualDisplayId(QStringLiteral("List of displays:")) == -1);
    CHECK(parseVirtualDisplayId(QStringLiteral("")) == -1);

    // id 0 是主屏，虚拟屏不可能是它；负数更不可能。当成"没解析到"比把界面送到主屏好。
    CHECK(parseVirtualDisplayId(QStringLiteral("New display: 1080x2340/480 (id=0)")) == -1);

    // 括号里没有数字（例如将来换成别的字段）也不能当成 0。
    CHECK(parseVirtualDisplayId(QStringLiteral("New display: 1080x2340/480 (id=)")) == -1);
}

// ---------------------------------------------------------------------------
//  H.26x config 包合并器
// ---------------------------------------------------------------------------

/// 只有 H.264 / H.265 需要把 config 前置（demuxer.c:283-290）。
void testMergerNeededFor()
{
    qInfo("--- config 合并：哪些 codec 需要 ---");
    CHECK(H26xConfigMerger::neededFor(kCodecH264));
    CHECK(H26xConfigMerger::neededFor(kCodecH265));
    CHECK(!H26xConfigMerger::neededFor(kCodecVp8));
    CHECK(!H26xConfigMerger::neededFor(kCodecVp9));
    CHECK(!H26xConfigMerger::neededFor(kCodecAv1));
}

/// config 包原样放行且被记下；下一条媒体包带上它；此后再不带
///（packet_merger.c:25-48 的完整语义）。
void testMergerPrependsOnce()
{
    qInfo("--- config 合并：前置一次后清空 ---");
    H26xConfigMerger merger;

    const QByteArray config = QByteArrayLiteral("SPSPPS");
    const QByteArray frameA = QByteArrayLiteral("IDR");
    const QByteArray frameB = QByteArrayLiteral("P");

    // config 包：自己照传（解码器那边会忽略），同时被记下
    const QByteArray out0 = merger.merge(true, config);
    CHECK(out0 == config);
    CHECK(merger.hasPendingConfig());
    CHECK(merger.pendingSize() == config.size());

    // 第一条媒体包：config 前置
    const QByteArray out1 = merger.merge(false, frameA);
    CHECK(out1 == config + frameA);
    CHECK(!merger.hasPendingConfig());

    // 第二条媒体包：不再前置
    const QByteArray out2 = merger.merge(false, frameB);
    CHECK(out2 == frameB);
}

/// 没有 config 时媒体包一字不改地穿过去。
void testMergerPassthrough()
{
    qInfo("--- config 合并：无 config 时原样通过 ---");
    H26xConfigMerger merger;
    const QByteArray frame = QByteArrayLiteral("P");
    CHECK(merger.merge(false, frame) == frame);
    CHECK(!merger.hasPendingConfig());
}

/// config 重发时**覆盖**而不是拼接 —— 两份 SPS/PPS 拼在一起不是合法码流。
void testMergerLastConfigWins()
{
    qInfo("--- config 合并：config 重发取最新 ---");
    H26xConfigMerger merger;
    const QByteArray c1 = QByteArrayLiteral("CONFIG-1");
    const QByteArray c2 = QByteArrayLiteral("CONFIG-2");
    const QByteArray frame = QByteArrayLiteral("FRAME");

    merger.merge(true, c1);
    merger.merge(true, c2);
    CHECK(merger.pendingSize() == c2.size());

    // 关键断言：结果里只有 c2，没有 c1（拼接实现会在这里露馅）
    const QByteArray out = merger.merge(false, frame);
    CHECK(out == c2 + frame);
    CHECK(!out.contains(c1));
}

/// 含 NUL 的二进制负载长度不能被截断（SPS/PPS 就是二进制）。
void testMergerBinarySafe()
{
    qInfo("--- config 合并：二进制负载含 NUL 也不截断 ---");
    H26xConfigMerger merger;
    // 典型的 H.264 起始码 + 伪造 SPS 字节，中间带 NUL
    const QByteArray config = QByteArrayLiteral("\x00\x00\x00\x01\x67\x00\x2a");
    const QByteArray frame = QByteArrayLiteral("\x00\x00\x00\x01\x65\x00");

    merger.merge(true, config);
    CHECK(merger.pendingSize() == 7);

    const QByteArray out = merger.merge(false, frame);
    CHECK(out.size() == config.size() + frame.size());
    CHECK(out.left(config.size()) == config);
    CHECK(out.mid(config.size()) == frame);
}

/// reset() 丢弃暂存的 config（会话重建时用）。
void testMergerReset()
{
    qInfo("--- config 合并：reset 丢弃暂存 ---");
    H26xConfigMerger merger;
    merger.merge(true, QByteArrayLiteral("CONFIG"));
    CHECK(merger.hasPendingConfig());

    merger.reset();
    CHECK(!merger.hasPendingConfig());
    CHECK(merger.pendingSize() == 0);

    // reset 之后媒体包不应再带上旧 config
    const QByteArray frame = QByteArrayLiteral("FRAME");
    CHECK(merger.merge(false, frame) == frame);
}

} // namespace

int main(int argc, char** argv)
{
    // 必须早于任何输出：见 messageHandler 的注释。
    qInstallMessageHandler(messageHandler);

    QCoreApplication app(argc, argv);

    qInfo("scrcpy 线格式解析器测试（协议版本 %s）", kServerVersion);

    testCodecConstants();
    testControlMessages();
    testParseVirtualDisplayId();    testWholeFeed();
    testByteByByteFeed();
    testChunkedFeed();
    testDummyByte();
    testDeviceNameEdges();
    testFatalCodec();
    testFatalZeroLengthPacket();
    testFatalZeroSizeSession();
    testReset();
    testAudioWholeFeed();
    testAudioByteByByteFeed();
    testAudioDisabled();
    testAudioConfigError();
    testAudioUnsupportedCodec();
    testAudioEmptyPacket();
    testMergerNeededFor();
    testMergerPrependsOnce();
    testMergerPassthrough();
    testMergerLastConfigWins();
    testMergerBinarySafe();
    testMergerReset();

    qInfo("\n断言 %d 条，失败 %d 条", g_checks, g_failures);
    if (g_failures == 0)
    {
        qInfo("RESULT=OK");
        return 0;
    }
    qInfo("RESULT=FAIL");
    return 1;
}
