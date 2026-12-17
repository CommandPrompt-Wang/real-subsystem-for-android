// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYVIDEODECODER_H
#define SCRCPYVIDEODECODER_H

#include <QByteArray>
#include <QSize>
#include <QString>
#include <QtGlobal>

#include "sessioninfo.h"

namespace Scrcpy {

/**
 * 解码出的一帧画面，按紧密打包的 NV12 保存：
 *   Y 平面（w×h）后紧跟交错 UV 平面（(w+1)/2 × (h+1)/2，每像素 2 字节）。
 *
 * 不在解码层转 RGB，色度上采样与色彩矩阵留给渲染层或 CPU 转换。
 * 硬解（D3D11VA）回读本来也是 NV12；保持 NV12 可以省去 CPU 拆成
 * YUV420P 三平面的重打包，GPU 只需上传 Y 与 UV 两张纹理。
 *
 * ⚠️ 当前实现每帧仍把回读结果拷贝进新的 QByteArray（跨线程所有权），
 * 但硬件回读用的 AVFrame 缓冲会在解码器内复用，不再每帧重新分配。
 */
struct VideoFrame
{
    /// 本帧**实际**尺寸。可能与 session 声明的尺寸不同 ——
    /// 编码器不守规矩时 scrcpy 会告警但仍按实际尺寸渲染（decoder.c:81-96）。
    QSize size;

    /// 紧密打包的 NV12：前 strideY×height 字节是 Y，接着是 UV。
    QByteArray data;

    /// 每行字节数。对外保证紧密打包：strideY == width，
    /// strideUV == ((width + 1) / 2) * 2。
    int strideY = 0;
    int strideUV = 0;

    /// 显示时间戳，单位与设备端一致（微秒）。-1 表示本帧没有有效 pts。
    qint64 pts = -1;

    int chromaWidth() const { return (size.width() + 1) / 2; }
    int chromaHeight() const { return (size.height() + 1) / 2; }
    int yPlaneSize() const { return strideY * size.height(); }
    const uchar* yData() const { return reinterpret_cast<const uchar*>(data.constData()); }
    const uchar* uvData() const
    {
        return reinterpret_cast<const uchar*>(data.constData()) + yPlaneSize();
    }

    bool isValid() const
    {
        if (size.isEmpty() || strideY <= 0 || strideUV <= 0)
        {
            return false;
        }
        const int cw = chromaWidth();
        const int ch = chromaHeight();
        return strideY >= size.width() && strideUV >= cw * 2
            && data.size() >= yPlaneSize() + strideUV * ch;
    }
};

/**
 * 视频解码器接口。
 *
 * 只做“Annex-B 码流 → YUV 帧”这一件事：不碰网络、不碰渲染、不碰 Qt 事件循环，
 * 也不持有任何 UI 对象。这样它可以脱离真机、脱离窗口被单测和替换。
 *
 * 当前唯一计划的实现是 FFmpeg（libavcodec）。抽这层不是为了"将来可能换实现"，
 * 而是为了：FFmpeg 没装时主程序**照常能编、能跑**，只是提示"解码器未就绪"。
 *
 * ## config 包不从这里进
 *
 * H.264/H.265 的 SPS/PPS（config 包）必须先由 H26xConfigMerger 前置合并到
 * 下一条媒体包 —— 见该类的说明。所以 submit() 收到的 data 已经是可解码的完整包；
 * 实现不必、也不应该自己再处理 config 包。
 * （实测：把 SPS/PPS 单独成一包送 FFmpeg 会被拒，AVERROR_INVALIDDATA。）
 */
class VideoDecoder
{
public:
    virtual ~VideoDecoder() = default;

    /// 按会话信息初始化：分配 codec context、选解码器、打开。
    /// 重复调用表示会话重建，实现须自己收尾旧状态。失败返回 false。
    virtual bool open(const SessionInfo& info) = 0;

    /// 收尾：释放 codec context 与帧缓冲。可重复调用（未 open 时也应安全）。
    virtual void close() = 0;

    /// 画面尺寸变化（收到新的 session 包）。
    ///
    /// 与 open() 分开是有意的：尺寸在会话中途会因旋转 / resize 变化，
    /// 而重建整个解码器代价大且会丢参考帧。实现只需记下新尺寸，
    /// 让后续帧按新尺寸输出。
    virtual void updateSession(const QSize& size, bool clientResized) = 0;

    /// 送一个媒体包。pts 无效时传 -1。
    ///
    /// 返回 false 表示解码器已进入不可用状态（码流损坏、缺少解码器等），
    /// 调用方应停止再送。注意"这一包没解出帧"是**正常情况**，不是 false ——
    /// 解码器有内部缓冲，B 帧场景下要收几包才出一帧。
    virtual bool submit(qint64 pts, bool keyFrame, const QByteArray& data) = 0;

    /// 取出一帧。
    ///
    /// 契约是"取到无效帧为止"：一次 submit() 可能产出 0 帧或多帧
    /// （FFmpeg 的 avcodec_receive_frame 就是这个形状），所以调用方应循环调用
    /// 直到 isValid() 为假。没有待取帧时返回默认构造的 VideoFrame。
    virtual VideoFrame takeFrame() = 0;

    /// 最近一次失败的原因（人类可读）；没有失败时为空串。
    ///
    /// 之所以放到接口上：调用方拿到的是 VideoDecoder 指针，画面出不来时
    /// **必须能说清为什么**。"未找到解码器"、"这个编码不支持"、"码流坏了"
    /// 对用户是三件要做的事完全不同的事，不能都塌成一句"失败"。
    virtual QString lastError() const { return {}; }
    virtual QString backendName() const { return {}; }
};

} // namespace Scrcpy

#endif // SCRCPYVIDEODECODER_H
