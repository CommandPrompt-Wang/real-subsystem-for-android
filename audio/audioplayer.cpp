#include "audioplayer.h"

#include "logbus.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>

namespace {

/// 与 scrcpy AudioConfig.java / sndcpy RecordService 完全一致。
constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;

/// sink 的缓冲时长。50ms：足够吸收 adb/socket 的抖动，又不至于让人明显感到声画不同步。
constexpr int kBufferMs = 50;

} // namespace

AudioPlayer* AudioPlayer::instance()
{
    static auto* player = new AudioPlayer();
    return player;
}

AudioPlayer::AudioPlayer(QObject* parent)
    : QObject(parent)
{
}

AudioPlayer::~AudioPlayer()
{
    teardown();
}

void AudioPlayer::setMuted(bool muted)
{
    m_muted = muted;

    if (muted)
    {
        // 静音时立刻停下，别让缓冲里的声音再漏出来一段。
        teardown();
    }
}

void AudioPlayer::stop()
{
    teardown();
}

bool AudioPlayer::ensureStarted()
{
    if (m_sink && m_io)
    {
        return true;
    }

    QAudioFormat format;
    format.setSampleRate(kSampleRate);
    format.setChannelCount(kChannels);
    format.setSampleFormat(QAudioFormat::Int16);

    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull())
    {
        if (!m_warnedNoDevice)
        {
            m_warnedNoDevice = true;
            m_lastError = QStringLiteral("没有可用的音频输出设备");
            LogBus::instance()->append(LogLevel::Warn,
                                       QStringLiteral("声音共享不可用：%1").arg(m_lastError));
        }
        return false;
    }

    if (!device.isFormatSupported(format))
    {
        m_lastError = QStringLiteral("默认音频输出不支持 48000Hz/立体声/16bit");
        LogBus::instance()->append(LogLevel::Warn,
                                   QStringLiteral("声音共享不可用：%1").arg(m_lastError));
        return false;
    }

    teardown();
    m_sink = new QAudioSink(device, format, this);
    m_sink->setBufferSize(kSampleRate * kChannels * int(sizeof(qint16)) * kBufferMs / 1000);
    m_io = m_sink->start();
    if (!m_io)
    {
        m_lastError = QStringLiteral("音频输出启动失败（%1）").arg(int(m_sink->error()));
        LogBus::instance()->append(LogLevel::Warn,
                                   QStringLiteral("声音共享不可用：%1").arg(m_lastError));
        teardown();
        return false;
    }

    LogBus::instance()->append(
        QStringLiteral("声音共享已开始播放（%1Hz / %2ch / 16bit）").arg(kSampleRate).arg(kChannels));
    m_lastError.clear();
    m_warnedNoDevice = false;
    return true;
}

void AudioPlayer::write(const QByteArray& pcm)
{
    if (pcm.isEmpty() || m_muted)
    {
        return;
    }

    if (!ensureStarted())
    {
        return;
    }

    // sink 出错/被系统停掉（切默认设备等）时，丢掉这一次，下次写重建。
    if (m_sink->state() == QAudio::StoppedState)
    {
        teardown();
        return;
    }

    // write() 进 Qt 的环形缓冲；写不下就丢尾部，绝不阻塞 socket 读取。
    m_io->write(pcm);
}

void AudioPlayer::teardown()
{
    if (m_sink)
    {
        m_sink->stop();
        m_sink->deleteLater();
        m_sink = nullptr;
    }
    m_io = nullptr;
}
