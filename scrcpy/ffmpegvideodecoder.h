// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYFFMPEGVIDEODECODER_H
#define SCRCPYFFMPEGVIDEODECODER_H

#include <QQueue>
#include <QString>

#include "videodecoder.h"

// 只**前向声明** FFmpeg 的结构体，头文件不引 libav* 的任何东西。
// 理由不只是"编译快"：libavutil/libavcodec 的头文件宏污染很重（`True`/`False`、
// `None`、`Success`、`PixelFormat` 之类满地都是标识符宏），一旦顺着这个头文件
// 扩散进工程，会在毫不相干的文件里炸出莫名其妙的编译错误。
// 让 FFmpeg 只出现在 .cpp 里，是隔离成本最低的做法。
struct AVCodecContext;
struct AVFrame;
struct AVPacket;

namespace Scrcpy {

/**
 * 基于 libavcodec，支持 D3D11VA 硬件解码及 CPU 软件解码。
 *
 * ## 只做一件事：Annex-B 包 → NV12 帧
 *
 * 不碰网络、不碰渲染、不碰 Qt 事件循环，也不持有 QObject。
 * config 包（SPS/PPS）不在这里处理 —— 接口约定 submit() 收到的是已经由
 * H26xConfigMerger 前置合并好的完整包，见 videodecoder.h 的说明。
 *
 * ## 为什么要缓冲帧
 *
 * 接口契约是"takeFrame() 取到无效帧为止"，因为 avcodec_receive_frame() 的形状
 * 就是"一次 send 之后可能吐 0 帧或多帧"（有 B 帧时尤其明显）。既然 takeFrame()
 * 一次只交一帧，解出来的其余帧就得先排队。
 *
 * ## 线程
 *
 * 软件解码自动选择切片线程数，硬件解码使用一个提交线程。
 * 投屏场景要低延迟，所以打开 AV_CODEC_FLAG_LOW_DELAY —— 与 scrcpy 的
 * app/src/decoder.c 一致。
 *
 * ## 每帧拷贝与回读缓冲复用
 *
 * convertFrame() 把 NV12 紧密打包拷进 QByteArray（1080p 一帧约 3MB），
 * 保证跨线程传递不需要生命周期约定。硬件回读用的 AVFrame 在解码器内复用，
 * 只有尺寸或像素格式变化时才重新分配；要进一步优化时可换成引用计数的
 * 共享缓冲（甚至直接持有 AVFrame 引用）—— 见 videodecoder.h 的注记。
 */
class FfmpegVideoDecoder : public VideoDecoder
{
public:
    FfmpegVideoDecoder();
    ~FfmpegVideoDecoder() override;

    bool open(const SessionInfo& info) override;
    void close() override;
    void updateSession(const QSize& size, bool clientResized) override;
    bool submit(qint64 pts, bool keyFrame, const QByteArray& data) override;
    VideoFrame takeFrame() override;

    QString lastError() const override { return m_lastError; }
    QString backendName() const override;

private:
    /// 把 ctx 里当前已解出的帧全部收下来入队。
    /// 返回 false 表示解码器进入了不可用状态（调用方应停止再送）。
    bool drainFrames();

    /// 把 m_frame 按紧密 NV12 拷成 VideoFrame。
    /// 格式不支持等硬错误会置 m_lastError 并返回无效帧。
    VideoFrame convertFrame();

    /// 释放 ctx / frame / packet。可重复调用（对 nullptr 安全）。
    void releaseCodec();

    AVCodecContext* m_ctx = nullptr;
    AVFrame* m_frame = nullptr;
    AVFrame* m_download = nullptr;
    int m_hwPixelFormat = -1;
    bool m_hardwareUsed = false;
    AVPacket* m_packet = nullptr;

    /// 已解出、等着 takeFrame() 取走的帧。
    QQueue<VideoFrame> m_ready;

    /// 会话声明的尺寸。只用于对"编码器不守规矩"的情况告警（decoder.c:84-96），
    /// 解码本身不依赖它 —— 尺寸永远以码流实际解出的为准。
    QSize m_sessionSize;
    bool m_sizeWarned = false;

    QString m_lastError;
};

} // namespace Scrcpy

#endif // SCRCPYFFMPEGVIDEODECODER_H
