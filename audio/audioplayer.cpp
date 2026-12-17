// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "audioplayer.h"
#include <QCoreApplication>
#include "pcmgain.h"
#include "logbus.h"
#include "appconfig.h"
#include <QAudioDevice>
#include <QElapsedTimer>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <cstring>

namespace {

void postLog(LogLevel level, const QString& text)
{
    auto* bus = LogBus::instance();
    QMetaObject::invokeMethod(bus, [level, text] { LogBus::instance()->append(level, text); }, Qt::QueuedConnection);
}

} // namespace

struct AudioPlayer::Private final : public QObject {
    struct Endpoint {
        QAudioSink* sink = nullptr;
        QIODevice* io = nullptr;
        QSet<QString> sources;
        QAudioFormat format;
        QByteArray pending;
        qint64 credit = 0;
        bool failed = false;
    };

    explicit Private(AudioPlayer* player) : owner(player) {}

    void initialize() {
        devices = new QMediaDevices(this);
        timer = new QTimer(this);
        timer->setInterval(10);
        timer->setTimerType(Qt::PreciseTimer);
        connect(timer, &QTimer::timeout, this, [this] { tick(); });
        connect(devices, &QMediaDevices::audioOutputsChanged, this, [this] {
            closeOutputs();
            mixer.clear();
            gains.clear();
            updateSnapshot();
            emit owner->outputsChanged();
        });
    }

    void shutdown() {
        if (timer) {
            timer->stop();
            delete timer;
            timer = nullptr;
        }
        closeOutputs();
        mixer.clear();
        gains.clear();
        if (devices) {
            devices->disconnect(this);
            delete devices;
            devices = nullptr;
        }
    }

    void updateSnapshot() {
        QSet<QByteArray> ready;
        for (auto it = outputs.cbegin(); it != outputs.cend(); ++it) {
            const Endpoint* out = it.value();
            if (out && out->sink && out->io && !out->failed)
                ready.insert(it.key());
        }
        bool changed = false;
        {
            QMutexLocker lock(&mutex);
            changed = (readyOutputs != ready) || (lastError != workerLastError);
            readyOutputs = std::move(ready);
            lastError = workerLastError;
        }
        if (changed) emit owner->outputStateChanged();
    }

    void closeOutputs() {
        primed = false;
        const auto previous = outputs;
        outputs.clear();
        for (auto* endpoint : previous) {
            endpoint->sink->disconnect(this);
            endpoint->sink->stop();
            delete endpoint->sink;
            delete endpoint;
        }
    }

    void stopWorker() {
        if (timer) timer->stop();
        closeOutputs();
        mixer.clear();
        gains.clear();
        muted.store(true);
        workerLastError.clear();
        updateSnapshot();
    }

    void setMutedWorker(bool value) {
        muted.store(value);
        if (value) {
            closeOutputs();
            mixer.clear();
            gains.clear();
            if (timer) timer->stop();
        } else if (timer && !outputs.isEmpty()) {
            timer->start();
        }
        updateSnapshot();
    }

    void retryOutputsWorker() {
        closeOutputs();
        mixer.clear();
        gains.clear();
        workerLastError.clear();
        updateSnapshot();
        emit owner->outputsChanged();
    }

    void configure(const QMap<QByteArray, QSet<QString>>& routes) {
        QString configureError;
        for (auto it = outputs.begin(); it != outputs.end();) {
            if (!routes.contains(it.key())) {
                auto* endpoint = it.value();
                endpoint->sink->disconnect(this);
                endpoint->sink->stop();
                delete endpoint->sink;
                delete endpoint;
                it = outputs.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = routes.cbegin(); it != routes.cend(); ++it) {
            if (auto* endpoint = outputs.value(it.key())) {
                if (endpoint->sources != it.value()) endpoint->pending.clear();
                endpoint->sources = it.value();
                continue;
            }
            QAudioDevice device;
            for (const auto& item : devices->audioOutputs()) if (item.id() == it.key()) device = item;
            if (device.isNull()) {
                configureError = QCoreApplication::translate("rs4a", "找不到可用的输出设备");
                continue;
            }
            QAudioFormat format;
            format.setSampleRate(48000);
            format.setChannelCount(2);
            format.setSampleFormat(QAudioFormat::Int16);
            if (!device.isFormatSupported(format)) format = device.preferredFormat();
            if (!format.isValid() || !device.isFormatSupported(format)) {
                configureError = QCoreApplication::translate("rs4a", "输出设备不支持该音频格式");
                continue;
            }
            auto* endpoint = new Endpoint;
            endpoint->format = format;
            endpoint->sources = it.value();
            endpoint->sink = new QAudioSink(device, format, this);
            endpoint->sink->setBufferSize(format.bytesForDuration(100000));
            const QByteArray deviceId = it.key();
            connect(endpoint->sink, &QAudioSink::stateChanged, this,
                    [this, guarded = QPointer<QAudioSink>(endpoint->sink), deviceId, name = device.description()](QAudio::State) {
                if (!guarded) return;
                const QAudio::Error errorCode = guarded->error();
                // 3 = 旧版 QAudio::UnderrunError；Qt 6.11 已弃用且不再发出，但仍按可恢复错误兼容。
                if (errorCode == QAudio::NoError || int(errorCode) == 3) {
                    updateSnapshot();
                    return;
                }
                if (Endpoint* ep = outputs.value(deviceId); ep && ep->sink == guarded.data())
                    ep->failed = true;
                const auto error = QCoreApplication::translate("rs4a", "音频输出失败：%1（%2）").arg(name).arg(int(errorCode));
                if (workerLastError != error) {
                    workerLastError = error;
                    postLog(LogLevel::Warn, error);
                    emit owner->outputFailed();
                }
                updateSnapshot();
            }, Qt::QueuedConnection);
            endpoint->io = endpoint->sink->start();
            outputs.insert(it.key(), endpoint);
            if (!endpoint->io) {
                endpoint->failed = true;
                workerLastError = QCoreApplication::translate("rs4a", "无法启动输出：%1").arg(device.description());
                postLog(LogLevel::Warn, workerLastError);
            }
        }
        muted.store(routes.isEmpty());
        if (!muted.load()) {
            if (timer && !timer->isActive()) {
                clock.start();
                timer->start();
            }
        } else {
            if (timer) timer->stop();
            mixer.clear();
            gains.clear();
        }
        bool allReady = true;
        for (auto it = routes.cbegin(); it != routes.cend(); ++it) {
            const Endpoint* endpoint = outputs.value(it.key());
            if (!endpoint || !endpoint->sink || !endpoint->io || endpoint->failed) {
                allReady = false;
                break;
            }
        }
        if (routes.isEmpty() || allReady) {
            workerLastError.clear();
        } else if (workerLastError.isEmpty()) {
            workerLastError = configureError.isEmpty() ? QCoreApplication::translate("rs4a", "本机输出不可用") : configureError;
        }
        updateSnapshot();
    }

    void writeAudio(const QString& source, const QByteArray& pcm) {
        if (muted.load() || pcm.isEmpty()) return;
        bool needed = false;
        for (auto* out : outputs) needed |= out->sources.contains(source);
        if (needed) {
            received += pcm.size();
            if (pcmClock.isValid()) maxGap = qMax(maxGap, pcmClock.restart());
            else pcmClock.start();
            mixer.push(source, gains[source].apply(pcm));
        }
    }

    void setSourceGain(const QString& source, float gain) { gains[source].setTarget(gain); }
    void discardSource(const QString& source) { mixer.discard(source); gains.remove(source); }

    void tick() {
        const auto elapsed = clock.restart();
        maxTick = qMax(maxTick, elapsed);
        QSet<QString> sources;
        for (auto* out : outputs) sources.unite(out->sources);
        qsizetype available = 0;
        for (const auto& source : sources) available = qMax(available, mixer.queuedFrames(source));
        if (!primed) {
            if (available < 2880) return; // 60 ms pre-roll absorbs burst delivery.
            primed = true;
        }
        qint64 demand = 0;
        bool idle = true;
        for (auto* out : outputs) {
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
        if (!available && idle) primed = false;
        const int sourceFrames = int(qMin(qMin(qint64(available), demand), qint64(2400)));
        if (sourceFrames <= 0) return;
        for (const auto& source : sources) {
            requested += sourceFrames;
            missing += qMax(qint64(0), sourceFrames - qint64(mixer.queuedFrames(source)));
        }
        const auto blocks = mixer.take(sources, sourceFrames);
        for (auto* out : outputs) {
            // An empty buffer is recoverable: writing again resumes an idle sink.
            if (!out->io || out->sink->error() != QAudio::NoError) continue;
            const auto pcm = PcmMixer::mix(blocks, out->sources, sourceFrames);
            const auto format = out->format;
            out->credit += sourceFrames * qint64(format.sampleRate());
            const int frames = int(out->credit / 48000);
            out->credit %= 48000;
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
        if (!reportClock.isValid()) reportClock.start();
        if (reportClock.elapsed() >= 2000) {
            if (AppConfig::audioDebugLog) {
                QStringList states;
                for (auto* out : outputs) states << QStringLiteral("state=%1 free=%2 pending=%3").arg(int(out->sink->state())).arg(out->sink->bytesFree()).arg(out->pending.size());
                postLog(LogLevel::Info,
                        QStringLiteral("D_AUDIO playback received=%1B requested=%2frames missing=%3frames maxTick=%4ms maxPacketGap=%5ms %6")
                            .arg(received).arg(requested).arg(missing).arg(maxTick).arg(maxGap).arg(states.join(QStringLiteral("; "))));
            }
            received = requested = missing = maxTick = maxGap = 0;
            reportClock.restart();
        }
    }

    AudioPlayer* owner;
    QThread* thread{nullptr};
    QMutex mutex;
    QSet<QByteArray> readyOutputs;
    QString lastError;
    std::atomic<bool> muted{true};
    QMap<QByteArray, Endpoint*> outputs;
    PcmMixer mixer;
    QMap<QString, PcmGain> gains;
    QMediaDevices* devices{nullptr};
    QTimer* timer{nullptr};
    bool primed{false};
    QElapsedTimer clock;
    QElapsedTimer reportClock, pcmClock;
    qint64 received = 0, requested = 0, missing = 0, maxTick = 0, maxGap = 0;
    QString workerLastError;
};

AudioPlayer* AudioPlayer::instance() { static auto* player = new AudioPlayer; return player; }

AudioPlayer::AudioPlayer(QObject* parent) : QObject(parent), d(new Private(this)) {
    LogBus::instance(); // LogBus 必须在主线程创建；工作线程只通过队列写日志。
    d->thread = new QThread;
    d->moveToThread(d->thread);
    QObject::connect(d->thread, &QThread::started, d, [p = d] { p->initialize(); }, Qt::DirectConnection);
    d->thread->start();
}

AudioPlayer::~AudioPlayer() {
    if (!d) return;
    if (d->thread) {
        if (d->thread->isRunning()) {
            QThread* mainThread = QThread::currentThread();
            QMetaObject::invokeMethod(d, [p = d, mainThread] {
                p->shutdown();
                p->moveToThread(mainThread);
            }, Qt::BlockingQueuedConnection);
            d->thread->quit();
            d->thread->wait();
        }
        delete d->thread;
        d->thread = nullptr;
    }
    delete d;
    d = nullptr;
}

void AudioPlayer::write(const QString& source, const QByteArray& pcm) {
    if (!d || pcm.isEmpty()) return;
    Private* p = d;
    QMetaObject::invokeMethod(p, [p, source, pcm] { p->writeAudio(source, pcm); }, Qt::QueuedConnection);
}

void AudioPlayer::setSourceGain(const QString& source, float gain) {
    if (!d) return;
    Private* p = d;
    QMetaObject::invokeMethod(p, [p, source, gain] { p->setSourceGain(source, gain); }, Qt::QueuedConnection);
}

void AudioPlayer::discardSource(const QString& source) {
    if (!d) return;
    Private* p = d;
    QMetaObject::invokeMethod(p, [p, source] { p->discardSource(source); }, Qt::QueuedConnection);
}

void AudioPlayer::configure(const QMap<QByteArray, QSet<QString>>& routes) {
    if (!d) return;
    Private* p = d;
    QMetaObject::invokeMethod(p, [p, routes] { p->configure(routes); }, Qt::QueuedConnection);
}

bool AudioPlayer::isOutputReady(const QByteArray& device) const {
    if (!d) return false;
    QMutexLocker lock(&d->mutex);
    return d->readyOutputs.contains(device);
}

QString AudioPlayer::lastError() const {
    if (!d) return {};
    QMutexLocker lock(&d->mutex);
    return d->lastError;
}

void AudioPlayer::setMuted(bool muted) {
    if (!d) return;
    d->muted.store(muted);
    Private* p = d;
    QMetaObject::invokeMethod(p, [p, muted] { p->setMutedWorker(muted); }, Qt::QueuedConnection);
}

bool AudioPlayer::isMuted() const { return !d || d->muted.load(); }

void AudioPlayer::stop() {
    if (!d) return;
    d->muted.store(true);
    Private* p = d;
    QMetaObject::invokeMethod(p, [p] { p->stopWorker(); }, Qt::QueuedConnection);
}

void AudioPlayer::retryOutputs() {
    if (!d) return;
    Private* p = d;
    QMetaObject::invokeMethod(p, [p] { p->retryOutputsWorker(); }, Qt::QueuedConnection);
}