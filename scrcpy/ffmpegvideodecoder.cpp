// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "ffmpegvideodecoder.h"
#include <QCoreApplication>

#include <QDebug>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
#include <libavutil/pixdesc.h>
#include <libavutil/hwcontext.h>
}

#include <cerrno>
#include <cstring>
#include <utility>

#include "scrcpyprotocol.h"

using namespace Scrcpy;

namespace {
AVPixelFormat chooseHardwareFormat(AVCodecContext* ctx, const AVPixelFormat* formats)
{
    auto* requested = static_cast<int*>(ctx->opaque);
    for (auto* format = formats; *format != AV_PIX_FMT_NONE; ++format)
        if (int(*format) == *requested) return *format;
    *requested = AV_PIX_FMT_NONE;
    for (auto* format = formats; *format != AV_PIX_FMT_NONE; ++format) {
        const auto* desc = av_pix_fmt_desc_get(*format);
        if (desc && !(desc->flags & AV_PIX_FMT_FLAG_HWACCEL)) return *format;
    }
    return AV_PIX_FMT_NONE;
}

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
        return QCoreApplication::translate("rs4a", "错误码 %1").arg(err);
    }
    return QString::fromLatin1(buf);
}

bool isSupportedDecodedFormat(int format)
{
    return format == AV_PIX_FMT_YUV420P || format == AV_PIX_FMT_YUVJ420P
        || format == AV_PIX_FMT_NV12;
}

void resizeForCopy(QByteArray& buffer, qsizetype size)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    buffer.resizeForOverwrite(size);
#else
    buffer.resize(size);
#endif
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
        m_lastError = QCoreApplication::translate("rs4a", "不支持的视频编码：%1")
                          .arg(ScrcpyProtocol::codecName(info.codecId));
        return false;
    }

    const AVCodec* codec = avcodec_find_decoder(static_cast<AVCodecID>(avCodecId));
    if (!codec)
    {
        // 找到了 codec id 但本机这个 FFmpeg 构建里没编进对应解码器。
        m_lastError = QCoreApplication::translate("rs4a", "本机 FFmpeg 未提供 %1 解码器")
                          .arg(ScrcpyProtocol::codecName(info.codecId));
        return false;
    }

    m_ctx = avcodec_alloc_context3(codec);
    if (!m_ctx)
    {
        m_lastError = QCoreApplication::translate("rs4a", "分配解码上下文失败");
        return false;
    }

    // 低延迟：默认解器会攒若干帧才输出（为 B 帧重排序），投屏要的是即时性。
    // FAST 允许跳过某些非必要的规范检查。两者都与 scrcpy 的 decoder 设置对齐。
    m_ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    m_ctx->flags2 |= AV_CODEC_FLAG2_FAST;
    m_ctx->thread_count = 0;
    m_ctx->thread_type = FF_THREAD_SLICE;
    m_hwPixelFormat = AV_PIX_FMT_NONE;
    m_hardwareUsed = false;
    if (info.preferHardware) {
        for (int index = 0; const auto* config = avcodec_get_hw_config(codec, index); ++index) {
            if (config->device_type != AV_HWDEVICE_TYPE_D3D11VA
                || !(config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) continue;
            AVBufferRef* device = nullptr;
            if (av_hwdevice_ctx_create(&device, config->device_type, nullptr, nullptr, 0) >= 0) {
                m_ctx->hw_device_ctx = device;
                m_hwPixelFormat = config->pix_fmt;
                m_ctx->opaque = &m_hwPixelFormat;
                m_ctx->get_format = chooseHardwareFormat;
                m_ctx->thread_count = 1;
            }
            break;
        }
    }

    // 我们的 pts 一律是**微秒**（scrcpy 流的时间基）。不告诉解码器的话，
    // 它按默认时间基理解，AVFrame::pts 换算出来就是错的。
    m_ctx->pkt_timebase = AVRational{1, 1000000};

    int openRet = avcodec_open2(m_ctx, codec, nullptr);
    if (openRet < 0 && m_ctx->hw_device_ctx) {
        avcodec_free_context(&m_ctx);
        m_ctx = avcodec_alloc_context3(codec);
        if (!m_ctx) { m_lastError = QCoreApplication::translate("rs4a", "分配软件解码上下文失败"); return false; }
        m_ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
        m_ctx->flags2 |= AV_CODEC_FLAG2_FAST;
        m_ctx->thread_count = 0;
        m_ctx->thread_type = FF_THREAD_SLICE;
        m_ctx->pkt_timebase = AVRational{1, 1000000};
        m_hwPixelFormat = AV_PIX_FMT_NONE;
        openRet = avcodec_open2(m_ctx, codec, nullptr);
    }
    if (openRet < 0)
    {
        m_lastError = QCoreApplication::translate("rs4a", "打开 %1 解码器失败：%2")
                          .arg(ScrcpyProtocol::codecName(info.codecId), avErrorString(openRet));
        releaseCodec();
        return false;
    }

    m_frame = av_frame_alloc();
    m_download = av_frame_alloc();
    m_packet = av_packet_alloc();
    if (!m_frame || !m_download || !m_packet)
    {
        m_lastError = QCoreApplication::translate("rs4a", "分配解码缓冲失败");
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
    av_frame_free(&m_download);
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
        m_lastError = QCoreApplication::translate("rs4a", "解码器未打开");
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
        m_lastError = QCoreApplication::translate("rs4a", "分配解码包失败：%1").arg(avErrorString(allocRet));
        return false;
    }
    std::memcpy(m_packet->data, data.constData(), size_t(data.size()));

    m_packet->pts = (pts < 0) ? AV_NOPTS_VALUE : pts;
    m_packet->dts = m_packet->pts;
    if (keyFrame)
    {
        m_packet->flags |= AV_PKT_FLAG_KEY;
    }

    int sendRet = avcodec_send_packet(m_ctx, m_packet);
    if (sendRet == AVERROR(EAGAIN)) {
        if (!drainFrames()) return false;
        sendRet = avcodec_send_packet(m_ctx, m_packet);
    }
    if (sendRet < 0)
    {
        m_lastError = QCoreApplication::translate("rs4a", "送包给解码器失败：%1").arg(avErrorString(sendRet));
        return false;
    }

    // EAGAIN 已在上面先排空输出并重送，不能丢弃被拒收的输入包。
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
            m_lastError = QCoreApplication::translate("rs4a", "取解码帧失败：%1").arg(avErrorString(ret));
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
    AVFrame* source = m_frame;
    m_hardwareUsed = m_frame->hw_frames_ctx != nullptr;
    if (m_frame->hw_frames_ctx) {
        const auto* hwFrames = reinterpret_cast<const AVHWFramesContext*>(m_frame->hw_frames_ctx->data);
        const int swFormat = hwFrames ? hwFrames->sw_format : AV_PIX_FMT_NONE;
        if (!isSupportedDecodedFormat(swFormat)) {
            m_lastError = QCoreApplication::translate("rs4a", "不支持的解码像素格式：%1（支持 8 位 YUV420P / NV12）").arg(swFormat);
            return out;
        }
        const int w = m_frame->width;
        const int h = m_frame->height;
        if (w <= 0 || h <= 0) {
            return out;
        }
        // 复用同一个下载 AVFrame：只有尺寸或像素格式变化时才重新分配，
        // 避免每帧都 unref + 重新 malloc 一整帧 NV12 缓冲。
        if (!m_download->buf[0] || m_download->format != swFormat
            || m_download->width != w || m_download->height != h) {
            av_frame_unref(m_download);
            m_download->format = swFormat;
            m_download->width = w;
            m_download->height = h;
            const int allocRet = av_frame_get_buffer(m_download, 0);
            if (allocRet < 0) {
                m_lastError = QCoreApplication::translate("rs4a", "分配硬件回读缓冲失败：%1").arg(avErrorString(allocRet));
                return out;
            }
        }
        const int result = av_hwframe_transfer_data(m_download, m_frame, 0);
        if (result < 0) {
            m_lastError = QCoreApplication::translate("rs4a", "硬件解码帧传输失败：%1").arg(avErrorString(result));
            return out;
        }
        m_download->pts = m_frame->pts;
        source = m_download;
    }
    const int format = source->format;
    if (!isSupportedDecodedFormat(format))
    {
        m_lastError = QCoreApplication::translate("rs4a", "不支持的解码像素格式：%1（支持 8 位 YUV420P / NV12）").arg(format);
        return out;
    }

    const int w = source->width;
    const int h = source->height;
    if (w <= 0 || h <= 0)
    {
        return out; // 尺寸无效，静默跳过（不是"失败"，等下一帧）
    }

    // 负 stride = 画面上下翻转的布局（某些硬解路径会这样）。YUV420P 软解不会，
    // 真遇到了要按行倒着拷 —— 先明确拒绝，免得渲染出镜像画面还以为是编码问题。
    if (source->linesize[0] < 0 || source->linesize[1] < 0
        || (format != AV_PIX_FMT_NV12 && source->linesize[2] < 0))
    {
        m_lastError = QCoreApplication::translate("rs4a", "解码帧 stride 为负（翻转布局），暂不支持");
        return VideoFrame{};
    }

    const int chromaHeight = (h + 1) / 2;
    const int chromaWidth = (w + 1) / 2;
    const int uvRowBytes = chromaWidth * 2;

    // FFmpeg 可能为 SIMD 对齐给平面设置比可见宽度更大的 stride。
    // 对外统一紧密打包成 Y 平面 + 交错 UV 平面（NV12）；这样 GPU 只需上传
    // Y 和 UV 两张纹理，CPU 转换也直接按交错 UV 读取，不再做平面拆分。
    out.size = QSize(w, h);
    out.strideY = w;
    out.strideUV = uvRowBytes;
    const qsizetype ySize = qsizetype(w) * h;
    const qsizetype uvSize = qsizetype(uvRowBytes) * chromaHeight;
    resizeForCopy(out.data, ySize + uvSize);

    const auto* srcY = source->data[0];
    char* dstY = out.data.data();
    char* dstUV = dstY + ySize;

    for (int y = 0; y < h; ++y)
    {
        std::memcpy(dstY + y * w, srcY + y * source->linesize[0],
                    static_cast<size_t>(w));
    }
    if (format == AV_PIX_FMT_NV12)
    {
        const auto* srcUV = source->data[1];
        for (int y = 0; y < chromaHeight; ++y)
        {
            std::memcpy(dstUV + y * uvRowBytes, srcUV + y * source->linesize[1],
                        static_cast<size_t>(uvRowBytes));
        }
    }
    else
    {
        const auto* srcU = source->data[1];
        const auto* srcV = source->data[2];
        for (int y = 0; y < chromaHeight; ++y)
        {
            const auto* uRow = srcU + y * source->linesize[1];
            const auto* vRow = srcV + y * source->linesize[2];
            char* dstRow = dstUV + y * uvRowBytes;
            for (int x = 0; x < chromaWidth; ++x)
            {
                dstRow[x * 2] = static_cast<char>(uRow[x]);
                dstRow[x * 2 + 1] = static_cast<char>(vRow[x]);
            }
        }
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

QString FfmpegVideoDecoder::backendName() const
{
    return m_hardwareUsed ? QCoreApplication::translate("rs4a", "FFmpeg / D3D11VA 硬件解码") : QCoreApplication::translate("rs4a", "FFmpeg / CPU 软件解码");
}
