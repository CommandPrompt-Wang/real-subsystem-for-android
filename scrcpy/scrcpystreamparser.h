// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYSTREAMPARSER_H
#define SCRCPYSTREAMPARSER_H

#include <QByteArray>
#include <QObject>
#include <QSize>
#include <QString>

/**
 * scrcpy 视频流的**纯字节级**解析器。
 *
 * 刻意不含任何 socket / 线程 / QProcess 代码：调用方只管把从 socket 读到的字节喂进
 * feed()，本类负责按协议切分并发出信号。这样线格式可以被独立测试 ——
 * 手搓一段字节流就能验证，不需要真机（见 tests/scrcpy_parser）。
 *
 * 输入必须是**已剥掉 dummy byte** 的字节流。reverse 模式下服务端不写 dummy byte
 * （DesktopConnection.java:92-101 的 else 分支完全没用到 sendDummyByte），
 * 所以只有 forward 模式才需要 setExpectDummyByte(true)。
 *
 * 协议（demuxer.c:62-173）：
 *
 *   [64B 设备名] [4B codec id] 然后反复出现 12 字节 header：
 *     - 最高位为 1 → session 包：header 自身即全部内容，含 width / height
 *     - 最高位为 0 → 媒体包：header 后跟 packet size 字节负载
 *
 * 分片无关性：feed() 的入参可以任意切分，切在 header 中间、甚至切在设备名中间都没问题
 * —— 这与“网络一次 recv 不保证拿全一个协议单元”的现实一致。
 *
 * 线程约定：本类不是线程安全的，且**信号处理器里不要回调 feed() / reset()**。
 * 信号处理器内再次 feed() 会被缓冲起来交给外层的 drain() 循环消化（不丢数据），
 * 但 reset() 会打断正在进行的解析，不要这么用。
 */
class ScrcpyStreamParser : public QObject
{
    Q_OBJECT

public:
    explicit ScrcpyStreamParser(QObject* parent = nullptr);

    /// 是否期望流以 1 字节 dummy byte 开头（仅 forward 模式为 true）。会重置状态。
    void setExpectDummyByte(bool expect);

    /// 丢弃全部缓冲与半成品状态，回到初始。
    void reset();

    /// 喂入原始字节。分片边界与协议边界无关。
    void feed(const QByteArray& data);

signals:
    /// 握手第 1 步：64 字节设备名（UTF-8，NUL 补齐）。
    void deviceNameParsed(const QString& deviceName);

    /// 握手第 2 步：4 字节 codec id（大端）。
    /// 会被禁用哨兵值（0 / 1）与未知 codec 也会先发出本信号，紧接着才发 fatalError，
    /// 以便调用方在日志里看到"设备端到底报了什么"。
    void codecParsed(quint32 codecId);

    /// session 头：画面尺寸，以及本次尺寸变更是否由客户端 resize 触发。
    /// 首个 session 包之后即进入媒体包流；画面旋转 / resize 时会再次出现。
    void sessionParsed(const QSize& videoSize, bool clientResized);

    /// 一个媒体包。config 包（编解码器配置，非图像数据）上 pts 无意义，
    /// 由 hasPts 标记 —— 此时应把负载当作 extradata 而不是一帧画面。
    void frameParsed(quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data);

    /// 协议级致命错误，此后不再产出任何数据（需要 reset() 才能复用）。
    void fatalError(const QString& reason);

private:
    /// 解析阶段。Dead 是终态，只能靠 reset() 离开。
    enum class Phase
    {
        DummyByte,
        DeviceName,
        CodecId,
        PacketHeader,
        PacketBody,
        Dead,
    };

    void drain();
    bool consumeDummyByte();
    bool consumeDeviceName();
    bool consumeCodecId();
    bool consumePacketHeader();
    bool consumePacketBody();
    void die(const QString& reason);

    /// 缓冲区游标处是否已有 n 字节可读；有则通过 at 交出指针，游标不前进。
    bool peek(int n, const char** at) const;

    void skip(int n);

    /// 丢弃已消费的前缀。
    ///
    /// **只在等新数据时调用** —— 每次 feed() 最多搬移一次残留，而不是每个包都
    /// memmove 整个缓冲区，避免 O(n²) 的数据搬运。
    void compact();

    QByteArray m_buf;
    int m_pos = 0;
    Phase m_phase = Phase::DeviceName;
    bool m_draining = false;

    // 正在拼装的媒体包
    quint64 m_framePts = 0;
    bool m_frameHasPts = false;
    bool m_frameKeyFrame = false;
    int m_frameLen = 0;
};

#endif // SCRCPYSTREAMPARSER_H
