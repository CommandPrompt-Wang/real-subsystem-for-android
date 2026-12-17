// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYH26XCONFIGMERGER_H
#define SCRCPYH26XCONFIGMERGER_H

#include <QByteArray>
#include <QtGlobal>

namespace Scrcpy {

/**
 * H.264 / H.265 的 config 包（SPS/PPS）前置合并器。
 *
 * ## 为什么必须有它
 *
 * 编码器配置（SPS/PPS）不是随每一帧走的，而是**单独一个 config 包**先发一次。
 * 解码器要解任何一帧都得先拿到它。scrcpy 的做法是把 config 包**前置拼到下一条
 * 媒体包**上，而不是塞进 AVCodecContext::extradata：
 *
 *   app/src/packet_merger.c        合并本身
 *   app/src/demuxer.c:283-290      只有 H.264 / H.265 才启用（VP8/VP9/AV1 不需要）
 *   app/src/demuxer.c:322-330      每条媒体包都先过 merge 再送 sink
 *   app/src/decoder.c:45-51        config 包**直接被丢弃**：连 avcodec_send_packet 都不调
 *
 * 我们照抄这条路径，而不是改用 extradata —— 它是 scrcpy 在真机与各种解码器上
 * 跑出来的选择，跟着它走能少一类"某些设备上首帧花屏/黑屏"的兼容问题。
 *
 * ## 为什么这件事没得商量（实测）
 *
 * SPS/PPS **单独成一包**送给 FFmpeg 的解码器会被拒：avcodec_send_packet 返回
 * AVERROR_INVALIDDATA。scrcpy 那边干脆连送都不送、直接 return，正是在绕开这一点。
 * 也就是说"前置合并"不是可选优化，而是**必要条件** —— 这一点由
 * tests/scrcpy_decoder 的 testConfigMustBeMerged 钉住，将来若换实现它会报出来。
 *
 * ## 语义（与 packet_merger.c 逐条对齐）
 *
 * - config 包：记下负载当作**待前置**内容；自己**原样继续往下传**
 *   （scrcpy 也照传，解码器那边会忽略它）。
 * - 媒体包：若暂存着 config，则返回 `config + 包` 并清空暂存；否则原样返回。
 *
 * 纯逻辑、无 Qt 对象、无 IO —— 可以直接单测（tests/scrcpy_parser）。
 */
class H26xConfigMerger
{
public:
    /// 这个 codec 是否需要合并。只有 h264 / h265 需要（demuxer.c:283-290）。
    static bool neededFor(quint32 codecId);

    /// 送一个包，返回应当继续送往解码器的那一份。
    ///
    /// 入参按值传入以便内部 move 返回，避免无 config 时多一次拷贝 ——
    /// 这条路径在 60fps 热路上，能省则省。
    QByteArray merge(bool isConfig, QByteArray in);

    /// 丢弃暂存的 config（会话重建时用）。
    void reset() { m_config.clear(); }

    bool hasPendingConfig() const { return !m_config.isEmpty(); }

    /// 暂存的 config 字节数，仅用于日志 / 诊断。
    int pendingSize() const { return m_config.size(); }

private:
    QByteArray m_config;
};

} // namespace Scrcpy

#endif // SCRCPYH26XCONFIGMERGER_H
