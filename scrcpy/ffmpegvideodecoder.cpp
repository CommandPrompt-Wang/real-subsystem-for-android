#include "ffmpegvideodecoder.h"

#include <QDebug>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

#include <cerrno>
#include <cstring>
#include <utility>

#include "scrcpyprotocol.h"

using namespace Scrcpy;

namespace {

/// scrcpy 的 codec id（4 个 ASCII 字符按大端读出的 uint32）→ FFmpeg 的 AVCodecID。
///
/// 只映射真正能解的。不认识的返回 AV_CODEC_ID_NONE（== 0），由调用方报错 ——
/// 比"默认当成 H.264 试试看"好：那样只会得到一段无法解释的花屏。
int toAvCodecId(quint32 codecId)
{
    switch (codecId)
    {
    case ScrcpyProtocol::kCodecH264:
        return AV_CODEC_ID_H264;
    case ScrcpyProtocol::kCodecH265:
        return AV_CODEC_ID_HEVC;
    case ScrcpyProtocol::kCodecAv1:
        return AV_CODEC_ID_AV1;
    case ScrcpyProtocol::kCodecVp8:
        return AV_CODEC_ID_VP8;
    case ScrcpyProtocol::kCodecVp9:
        return AV_CODEC_ID_VP9;
    default:
        return AV_CODEC_ID_NONE;
    }
}

/// FFmpeg 错误码 → 可读字符串。FFmpeg 的错误码没有稳定的对照表可查，
/// 只能用 av_strerror 反查。
QString avErrorString(int err)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    if (av_strerror(err, buf, sizeof(buf)) < 0)
    {
        return QStringLiteral("错误码 %1").arg(err);
    }
    return QString::fromLatin1(buf);
}

} // namespace

FfmpegVideoDecoder::FfmpegVideoDecoder() = default;

FfmpegVideoDecoder::~FfmpegVideoDecoder()
{
    close();
}

bool FfmpegVideoDecoder::open(const SessionInfo& info)
{
    // 重复 open 表示会话重建：先把旧状态收干净再重来，避免泄漏半个 ctx。
    close();
    m_lastError.clear();

    const int avCodecId = toAvCodecId(info.codecId);
    if (avCodecId == AV_CODEC_ID_NONE)
    {
        m_lastError = QStringLiteral("不支持的视频编码：%1")
                          .arg(ScrcpyProtocol::codecName(info.codecId));
        return false;
    }

    const AVCodec* codec = avcodec_find_decoder(static_cast<AVCodecID>(avCodecId));
    if (!codec)
    {
        // 找到了 codec id 但本机这个 FFmpeg 构建里没编进对应解码器。
        m_lastError = QStringLiteral("本机 FFmpeg 未提供 %1 解码器")
                          .arg(ScrcpyProtocol::codecName(info.codecId));
        return false;
    }

    m_ctx = avcodec_alloc_context3(codec);
    if (!m_ctx)
    {
        m_lastError = QStringLiteral("分配解码上下文失败");
        return false;
    }

    // 低延迟：默认解器会攒若干帧才输出（为 B 帧重排序），投屏要的是即时性。
    // FAST 允许跳过某些非必要的规范检查。两者都与 scrcpy 的 decoder 设置对齐。
    m_ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    m_ctx->flags2 |= AV_CODEC_FLAG2_FAST;

    // 我们的 pts 一律是**微秒**（scrcpy 流的时间基）。不告诉解码器的话，
    // 它按默认时间基理解，AVFrame::pts 换算出来就是错的。
    m_ctx->pkt_timebase = AVRational{1, 1000000};

    const int openRet = avcodec_open2(m_ctx, codec, nullptr);
    if (openRet < 0)
    {
        m_lastError = QStringLiteral("打开 %1 解码器失败：%2")
                          .arg(ScrcpyProtocol::codecName(info.codecId), avErrorString(openRet));
        releaseCodec();
        return false;
    }

    m_frame = av_frame_alloc();
    m_packet = av_packet_alloc();
    if (!m_frame || !m_packet)
    {
        m_lastError = QStringLiteral("分配解码缓冲失败");
        releaseCodec();
        return false;
    }

    m_sessionSize = info.videoSize;
    m_sizeWarned = false;
    return true;
}

void FfmpegVideoDecoder::close()
{
    releaseCodec();
    m_ready.clear();
    m_sessionSize = QSize();
    m_sizeWarned = false;
    // m_lastError 刻意**不清**：close() 之后调用方往往紧接着读 lastError()
    // 来解释刚才为什么失败，清掉就把线索抹了。下一次 open() 会清。
}

void FfmpegVideoDecoder::releaseCodec()
{
    // av*_free 接受二级指针并把原指针置空，且对 nullptr 安全 —— 因此本函数可重复调用。
    if (m_packet)
    {
        av_packet_free(&m_packet);
    }
    if (m_frame)
    {
        av_frame_free(&m_frame);
    }
    if (m_ctx)
    {
        avcodec_free_context(&m_ctx);
    }
}

void FfmpegVideoDecoder::updateSession(const QSize& size, bool clientResized)
{
    // 尺寸变化不需要重建解码器：H.264/H.265 的尺寸在码流里（SPS）自带，
    // 解码器自己会跟着切。这里只记下来给"尺寸不符"的告警用。
    //
    // clientResized（设备转屏 vs 我们请求的 resize）只影响日志措辞，
    // 对解码没有区别 —— 所以刻意不存，省一个没人读的字段。
    Q_UNUSED(clientResized);

    if (m_sessionSize != size)
    {
        m_sessionSize = size;
        m_sizeWarned = false; // 新尺寸，允许再告警一次
    }
}

bool FfmpegVideoDecoder::submit(qint64 pts, bool keyFrame, const QByteArray& data)
{
    if (!m_ctx)
    {
        m_lastError = QStringLiteral("解码器未打开");
        return false;
    }
    if (data.isEmpty())
    {
        return true; // 空包无害，忽略
    }

    av_packet_unref(m_packet);

    // 必须走 av_new_packet + memcpy，不能把 QByteArray 的裸指针直接挂到
    // AVPacket::data 上：av_new_packet 会一并分配 AV_INPUT_BUFFER_PADDING_SIZE
    // 的尾部填充，而解码器会按 SIMD 一次读 32/64 字节 —— 少了这块填充就是越界读，
    // 是那种"平时没事、特定码流上偶发崩溃"的经典坑。
    const int allocRet = av_new_packet(m_packet, int(data.size()));
    if (allocRet < 0)
    {
        m_lastError = QStringLiteral("分配解码包失败：%1").arg(avErrorString(allocRet));
        return false;
    }
    std::memcpy(m_packet->data, data.constData(), size_t(data.size()));

    m_packet->pts = (pts < 0) ? AV_NOPTS_VALUE : pts;
    m_packet->dts = m_packet->pts;
    if (keyFrame)
    {
        m_packet->flags |= AV_PKT_FLAG_KEY;
    }

    const int sendRet = avcodec_send_packet(m_ctx, m_packet);
    if (sendRet < 0 && sendRet != AVERROR(EAGAIN))
    {
        m_lastError = QStringLiteral("送包给解码器失败：%1").arg(avErrorString(sendRet));
        return false;
    }

    // sendRet == AVERROR(EAGAIN) 表示解码器还没吐完上一批帧、拒收了这一包。
    // 这是可恢复的：先把已有的帧收完再说（真实码流下极少走到）。
    return drainFrames();
}

bool FfmpegVideoDecoder::drainFrames()
{
    for (;;)
    {
        const int ret = avcodec_receive_frame(m_ctx, m_frame);

        // EAGAIN = 还需要更多输入才有输出；EOF = 解码器已被 flush。
        // 两者都是**正常收尾**，不是错误 —— 这也是"这一包没解出帧"的正常情况。
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            return true;
        }
        if (ret < 0)
        {
            m_lastError = QStringLiteral("取解码帧失败：%1").arg(avErrorString(ret));
            return false;
        }

        VideoFrame frame = convertFrame();
        if (frame.isValid())
        {
            m_ready.enqueue(std::move(frame));
        }
        else if (!m_lastError.isEmpty())
        {
            // convertFrame 置了错误 = 硬错误（如像素格式不支持），停止再送。
            av_frame_unref(m_frame);
            return false;
        }

        av_frame_unref(m_frame);
    }
}

VideoFrame FfmpegVideoDecoder::convertFrame()
{
    VideoFrame out;

    const int format = m_frame->format;
    if (format != AV_PIX_FMT_YUV420P && format != AV_PIX_FMT_YUVJ420P)
    {
        // 接口只承诺 YUV420P。软解 H.264/H.265 出来的就是这个格式；
        // 真遇到别的（10bit、NV12…），说明这条路径要扩展 —— 明确报错，
        // 比悄悄按错误的格式去解释内存、渲染出一片错色好。
        m_lastError = QStringLiteral("解码输出不是 YUV420P（FFmpeg 格式号 %1）").arg(format);
        return out;
    }

    const int w = m_frame->width;
    const int h = m_frame->height;
    if (w <= 0 || h <= 0)
    {
        return out; // 尺寸无效，静默跳过（不是"失败"，等下一帧）
    }

    out.strideY = m_frame->linesize[0];
    out.strideU = m_frame->linesize[1];
    out.strideV = m_frame->linesize[2];

    // 负 stride = 画面上下翻转的布局（某些硬解路径会这样）。YUV420P 软解不会，
    // 真遇到了要按行倒着拷 —— 先明确拒绝，免得渲染出镜像画面还以为是编码问题。
    if (out.strideY < 0 || out.strideU < 0 || out.strideV < 0)
    {
        m_lastError = QStringLiteral("解码帧 stride 为负（翻转布局），暂不支持");
        return VideoFrame{};
    }

    const int chromaHeight = (h + 1) / 2;
    const int chromaWidth = (w + 1) / 2;

    // FFmpeg 可能为 SIMD 对齐给 YUV 三平面设置比可见宽度更大的 stride。
    // 对外统一紧密打包成 w x h / chroma；这样 GPU 和 CPU 两条渲染路径都不会
    // 因一行数据后面的 padding 把后续行错位。
    out.size = QSize(w, h);
    out.strideY = w;
    out.strideU = chromaWidth;
    out.strideV = chromaWidth;
    out.y.resize(w * h);
    out.u.resize(chromaWidth * chromaHeight);
    out.v.resize(chromaWidth * chromaHeight);

    const auto* srcY = m_frame->data[0];
    const auto* srcU = m_frame->data[1];
    const auto* srcV = m_frame->data[2];
    char* dstY = out.y.data();
    char* dstU = out.u.data();
    char* dstV = out.v.data();

    for (int y = 0; y < h; ++y)
    {
        std::memcpy(dstY + y * w, srcY + y * m_frame->linesize[0],
                    static_cast<size_t>(w));
    }
    for (int y = 0; y < chromaHeight; ++y)
    {
        std::memcpy(dstU + y * chromaWidth, srcU + y * m_frame->linesize[1],
                    static_cast<size_t>(chromaWidth));
        std::memcpy(dstV + y * chromaWidth, srcV + y * m_frame->linesize[2],
                    static_cast<size_t>(chromaWidth));
    }

    out.pts = (m_frame->pts == AV_NOPTS_VALUE) ? -1 : m_frame->pts;

    // 编码器不守规矩（解出来的尺寸和 session 声明的不一致）时告警一次。
    // 若解码尺寸与会话声明尺寸不一致则发出警告，仍按实际尺寸渲染
    if (!m_sessionSize.isEmpty() && m_sessionSize != out.size && !m_sizeWarned)
    {
        m_sizeWarned = true;
        qWarning("scrcpy: decoded size %dx%d differs from session size %dx%d (encoder did not respect requested size)",
                 out.size.width(), out.size.height(), m_sessionSize.width(), m_sessionSize.height());
    }

    return out;
}

VideoFrame FfmpegVideoDecoder::takeFrame()
{
    if (m_ready.isEmpty())
    {
        return VideoFrame{};
    }
    // VideoFrame 里是 QByteArray（隐式共享），出队是移动而非深拷贝。
    return m_ready.dequeue();
}
