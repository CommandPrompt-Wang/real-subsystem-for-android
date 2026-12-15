#include "audioplayer.h"
#include "logbus.h"
#include "appconfig.h"
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>
#include <QTimer>
#include <QPointer>
#include <cstring>

struct AudioPlayer::Endpoint {
    QAudioSink* sink = nullptr;
    QIODevice* io = nullptr;
    QSet<QString> sources;
    QAudioFormat format;
    QByteArray pending;
    qint64 credit = 0;
};
AudioPlayer* AudioPlayer::instance() { static auto* player = new AudioPlayer; return player; }
AudioPlayer::AudioPlayer(QObject* parent) : QObject(parent), m_devices(new QMediaDevices(this)), m_timer(new QTimer(this)) {
    m_timer->setInterval(10); m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &AudioPlayer::tick);
    connect(m_devices, &QMediaDevices::audioOutputsChanged, this, [this] {
        closeOutputs(); m_mixer.clear(); m_gains.clear(); emit outputsChanged();
    });
}
AudioPlayer::~AudioPlayer() { closeOutputs(); }
void AudioPlayer::closeOutputs() {
    m_primed = false;
    const auto outputs = m_outputs; m_outputs.clear();
    for (auto* endpoint : outputs) {
        endpoint->sink->disconnect(this); endpoint->sink->stop(); endpoint->sink->deleteLater(); delete endpoint;
    }
}
void AudioPlayer::stop() { m_timer->stop(); closeOutputs(); m_mixer.clear(); m_gains.clear(); m_muted = true; }
void AudioPlayer::setMuted(bool muted) {
    m_muted = muted;
    if (muted) { closeOutputs(); m_mixer.clear(); m_gains.clear(); m_timer->stop(); }
    else if (!m_outputs.isEmpty()) m_timer->start();
}
void AudioPlayer::retryOutputs() { closeOutputs(); m_mixer.clear(); m_gains.clear(); emit outputsChanged(); }
bool AudioPlayer::isOutputReady(const QByteArray& id) const {
    const auto* out = m_outputs.value(id);
    return out && out->sink && out->io && out->sink->error() == QAudio::NoError;
}
void AudioPlayer::configure(const QMap<QByteArray, QSet<QString>>& routes) {
    for (auto it = m_outputs.begin(); it != m_outputs.end();) {
        if (!routes.contains(it.key())) {
            auto* endpoint = it.value(); endpoint->sink->disconnect(this);
            endpoint->sink->stop(); endpoint->sink->deleteLater(); delete endpoint;
            it = m_outputs.erase(it);
        } else ++it;
    }
    for (auto it = routes.cbegin(); it != routes.cend(); ++it) {
        if (auto* endpoint = m_outputs.value(it.key())) {
            if (endpoint->sources != it.value()) endpoint->pending.clear();
            endpoint->sources = it.value(); continue;
        }
        QAudioDevice device;
        for (const auto& item : QMediaDevices::audioOutputs()) if (item.id() == it.key()) device = item;
        if (device.isNull()) continue;
        QAudioFormat format;
        format.setSampleRate(48000); format.setChannelCount(2); format.setSampleFormat(QAudioFormat::Int16);
        if (!device.isFormatSupported(format)) format = device.preferredFormat();
        if (!format.isValid() || !device.isFormatSupported(format)) continue;
        auto* endpoint = new Endpoint;
        endpoint->format = format; endpoint->sources = it.value();
        endpoint->sink = new QAudioSink(device, format, this);
        endpoint->sink->setBufferSize(format.bytesForDuration(100000));
        connect(endpoint->sink, &QAudioSink::stateChanged, this, [this, sink = QPointer<QAudioSink>(endpoint->sink), name = device.description()] {
            if (!sink) return;
            if (sink->error() == QAudio::NoError) {
                emit outputStateChanged(); return;
            }
            const auto error = QStringLiteral("音频输出失败：%1（%2）").arg(name).arg(int(sink->error()));
            if (m_lastError == error) return;
            m_lastError = error;
            LogBus::instance()->append(LogLevel::Warn, m_lastError); emit outputFailed();
        }, Qt::QueuedConnection);
        endpoint->io = endpoint->sink->start(); m_outputs.insert(it.key(), endpoint);
        if (!endpoint->io) {
            m_lastError = QStringLiteral("无法启动输出：%1").arg(device.description());
            LogBus::instance()->append(LogLevel::Warn, m_lastError);
        }
    }
    m_muted = routes.isEmpty();
    if (!m_muted) {
        if (!m_timer->isActive()) { m_clock.start(); m_timer->start(); }
    } else { m_timer->stop(); m_mixer.clear(); m_gains.clear(); }
}
void AudioPlayer::write(const QString& source, const QByteArray& pcm) {
    if (m_muted || pcm.isEmpty()) return;
    bool needed = false;
    for (auto* out : m_outputs) needed |= out->sources.contains(source);
    if (needed) {
        m_received += pcm.size();
        if (m_pcmClock.isValid()) m_maxGap = qMax(m_maxGap, m_pcmClock.restart());
        else m_pcmClock.start();
        m_mixer.push(source, m_gains[source].apply(pcm));
    }
}
void AudioPlayer::tick() {
    const auto elapsed = m_clock.restart();
    m_maxTick = qMax(m_maxTick, elapsed);
    QSet<QString> sources;
    for (auto* out : m_outputs) sources.unite(out->sources);
    qsizetype available = 0;
    for (const auto& source : sources) available = qMax(available, m_mixer.queuedFrames(source));
    if (!m_primed) {
        if (available < 2880) return; // 60 ms pre-roll absorbs burst delivery.
        m_primed = true;
    }
    qint64 demand = 0;
    bool idle = true;
    for (auto* out : m_outputs) {
        if (!out->io || out->sink->error() != QAudio::NoError) continue;
        if (!out->pending.isEmpty()) {
            const auto count = qMin(qint64(out->pending.size()), out->sink->bytesFree());
            const auto written = out->io->write(out->pending.constData(), count);
            if (written > 0) out->pending.remove(0, written);
        }
        idle &= out->sink->state() == QAudio::IdleState;
        const auto freeBytes = qMax(qint64(0), out->sink->bytesFree() - out->pending.size());
        demand = qMax(demand, freeBytes / out->format.bytesPerFrame() * 48000 / out->format.sampleRate());
    }
    if (!available && idle) m_primed = false;
    const int sourceFrames = int(qMin(qMin(qint64(available), demand), qint64(2400)));
    if (sourceFrames <= 0) return;
    for (const auto& source : sources) {
        m_requested += sourceFrames;
        m_missing += qMax(qint64(0), sourceFrames - qint64(m_mixer.queuedFrames(source)));
    }
    const auto blocks = m_mixer.take(sources, sourceFrames);
    for (auto* out : m_outputs) {
        // An empty buffer is recoverable: writing again resumes an idle sink.
        if (!out->io || out->sink->error() != QAudio::NoError) continue;
        const auto pcm = PcmMixer::mix(blocks, out->sources, sourceFrames);
        const auto format = out->format;
        out->credit += sourceFrames * qint64(format.sampleRate());
        const int frames = int(out->credit / 48000); out->credit %= 48000;
        QByteArray converted(frames * format.bytesPerFrame(), '\0');
        for (int frame = 0; frame < frames; ++frame) {
            const double position = frame * double(sourceFrames) / qMax(1, frames);
            const int a = qMin(sourceFrames - 1, int(position)), b = qMin(sourceFrames - 1, a + 1);
            const float fraction = float(position - a);
            float stereo[2];
            for (int c = 0; c < 2; ++c) {
                const float x = qFromLittleEndian<qint16>(pcm.constData() + (a * 2 + c) * 2) / 32768.f;
                const float y = qFromLittleEndian<qint16>(pcm.constData() + (b * 2 + c) * 2) / 32768.f;
                stereo[c] = x + (y - x) * fraction;
            }
            for (int c = 0; c < format.channelCount(); ++c) {
                const float sample = format.channelCount() == 1 ? (stereo[0] + stereo[1]) * .5f : c < 2 ? stereo[c] : 0;
                char* dest = converted.data() + frame * format.bytesPerFrame() + c * format.bytesPerSample();
                switch (format.sampleFormat()) {
                case QAudioFormat::Int16: qToLittleEndian<qint16>(qint16(qBound(-32768, qRound(sample * 32768), 32767)), dest); break;
                case QAudioFormat::Int32: qToLittleEndian<qint32>(qint32(qBound(-2147483648.0, double(sample) * 2147483648.0, 2147483647.0)), dest); break;
                case QAudioFormat::Float: std::memcpy(dest, &sample, sizeof(sample)); break;
                case QAudioFormat::UInt8: *dest = char(qBound(0, qRound(sample * 128 + 128), 255)); break;
                default: break;
                }
            }
        }
        out->pending.append(converted);
        const int limit = int(format.bytesForDuration(100000)), alignment = format.bytesPerFrame();
        if (out->pending.size() > limit) out->pending.remove(0, ((out->pending.size() - limit + alignment - 1) / alignment) * alignment);
        const auto writable = qMin(qint64(out->pending.size()), out->sink->bytesFree());
        const auto written = out->io->write(out->pending.constData(), writable);
        if (written > 0) out->pending.remove(0, written);
    }
    if (!m_reportClock.isValid()) m_reportClock.start();
    if (m_reportClock.elapsed() >= 2000) {
        if (AppConfig::audioDebugLog) {
            QStringList states;
            for (auto* out : m_outputs) states << QStringLiteral("state=%1 free=%2 pending=%3").arg(int(out->sink->state())).arg(out->sink->bytesFree()).arg(out->pending.size());
            LogBus::instance()->append(QStringLiteral("D_AUDIO playback received=%1B requested=%2frames missing=%3frames maxTick=%4ms maxPacketGap=%5ms %6")
                .arg(m_received).arg(m_requested).arg(m_missing).arg(m_maxTick).arg(m_maxGap).arg(states.join(QStringLiteral("; "))));
        }
        m_received = m_requested = m_missing = m_maxTick = m_maxGap = 0;
        m_reportClock.restart();
    }
}
