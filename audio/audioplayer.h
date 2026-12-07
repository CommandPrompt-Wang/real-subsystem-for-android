#ifndef AUDIOPLAYER_H
#define AUDIOPLAYER_H

#include <QByteArray>
#include <QObject>
#include <QString>

class QAudioSink;
class QIODevice;

/**
 * 设备声音在**电脑端**的播放器（QAudioSink / Windows 上是 WASAPI）。
 *
 * ## 为什么是裸 PCM
 *
 * 两条来源给的都是 48000Hz / 立体声 / 16-bit 小端裸 PCM：
 *   · scrcpy 原生音频：我们请求 `audio_codec=raw`（AudioConfig.java 写死了这套参数），
 *     避免引入 OPUS/AAC 解码 —— 本机的 ffmpeg-min 连 swresample 都没有；
 *   · sndcpy（Android 10）：RecordService 里也是同一套参数。
 *
 * 所以这里只做一件事：把字节写进 QAudioSink，不做任何解码/重采样。
 *
 * ## 静音策略
 *
 * 默认**静音**：桌面投屏窗口起来时解除静音、窗口关掉时重新静音。这样
 * "连着但没开投屏窗口"时不会凭空出声，也不会因为关窗口后连接还活着而继续响。
 *
 * ## 线程
 *
 * 只在 GUI 线程用（socket 的 readyRead 就在 GUI 线程）。48k×2ch×2B ≈ 192KB/s，
 * 写 QAudioSink 不阻塞。
 */
class AudioPlayer : public QObject
{
    Q_OBJECT

public:
    static AudioPlayer* instance();

    /// 写入一段裸 PCM。静音 / 没有输出设备 / sink 起不来都只是**丢弃**，
    /// 记一条日志后继续（音频永远不该影响投屏）。
    void write(const QByteArray& pcm);

    /// 桌面窗口是否在放声音（true = 不出声）。
    void setMuted(bool muted);
    bool isMuted() const { return m_muted; }

    /// 会话结束 / 断开：停掉 sink，释放缓冲区。
    void stop();

    /// 最近一次失败原因（给日志/UI 看，空 = 没出过错）。
    QString lastError() const { return m_lastError; }

private:
    explicit AudioPlayer(QObject* parent = nullptr);
    ~AudioPlayer() override;

    /// 按需创建并启动 sink；失败返回 false 并记录原因。
    bool ensureStarted();
    void teardown();

    QAudioSink* m_sink{nullptr};
    QIODevice* m_io{nullptr};
    bool m_muted{true};
    bool m_warnedNoDevice{false};
    QString m_lastError;
};

#endif // AUDIOPLAYER_H
