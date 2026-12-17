// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef AUDIOSTREAMPARSER_H
#define AUDIOSTREAMPARSER_H

#include <QByteArray>
#include <QObject>
#include <QString>

/**
 * scrcpy **音频流**的纯字节级解析器（reverse 模式，不含 dummy byte）。
 *
 * 与 ScrcpyStreamParser 的关系：同样是"喂字节、发信号"的无状态依赖解析器，
 * 但音频流短得多，没有设备名、没有 session 包：
 *
 *     [4B codec id] 然后反复 [12B 包头][N 字节负载]
 *
 * 其中：
 *   · codec id 是 `raw`（PCM 16-bit LE，48000Hz 2ch，见 AudioConfig.java）时正常；
 *   · 0 = 设备端**显式禁用**了音频（Android 10 及以下、或采集失败）——
 *     客户端应继续投视频，不当错误；
 *   · 1 = 设备端配置错误，必须停（与视频流的哨兵语义一致）；
 *   · 其他 codec（opus/aac/flac）本项目**不解码** —— 我们只请求 raw。
 *
 * 包头 12 字节与视频包完全同构（Streamer.java:78-92）：[8B pts|flags][4B size]，
 * 大端。音频包不会出现 session 标记；flags 里的 config 位也不用管（raw 没有 config）。
 *
 * 分片无关性：feed() 可以任意切分（切在 4 字节 codec id 中间、切在包头中间都行）。
 *
 * 线程约定：与视频解析器相同 —— 非线程安全，信号处理器里不要回调 feed()/reset()。
 */
class AudioStreamParser : public QObject
{
    Q_OBJECT

public:
    explicit AudioStreamParser(QObject* parent = nullptr);

    /// 丢弃缓冲与半成品状态。
    void reset();

    /// 喂入原始字节。分片边界与协议边界无关。
    void feed(const QByteArray& data);

signals:
    /// 流开头的 codec id（大端）。哨兵值（0/1）也会先发出本信号，
    /// 紧接着才发 streamDisabled() / fatalError()，便于日志里看到设备端报了什么。
    void codecParsed(quint32 codecId);

    /// 设备端显式禁用了音频（codec id = 0）：继续投视频，不要当成失败。
    void streamDisabled();

    /// 收到一个 PCM 包（负载即裸 PCM，可直接写进 QAudioSink）。
    void pcmParsed(const QByteArray& pcm);

    /// 协议级致命错误（codec id = 1，或请求了本项目不支持的编码）。
    void fatalError(const QString& reason);

private:
    enum class Phase
    {
        CodecId,
        PacketHeader,
        PacketBody,
        Dead,
    };

    void drain();
    bool consumeCodecId();
    bool consumePacketHeader();
    bool consumePacketBody();
    void die(const QString& reason);

    bool peek(int n, const char** at) const;
    void skip(int n);
    void compact();

    QByteArray m_buf;
    int m_pos = 0;
    Phase m_phase = Phase::CodecId;
    bool m_draining = false;

    int m_packetLen = 0;
};

#endif // AUDIOSTREAMPARSER_H
