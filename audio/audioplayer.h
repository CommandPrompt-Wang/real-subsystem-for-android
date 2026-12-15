#include "pcmgain.h"
#pragma once
#include "pcmmixer.h"
#include <QObject>
#include <QElapsedTimer>
class QMediaDevices;
class QTimer;
class AudioPlayer : public QObject {
    Q_OBJECT
public:
    static AudioPlayer* instance();
    void write(const QByteArray& pcm) { write(QStringLiteral("legacy"), pcm); }
    void write(const QString& source, const QByteArray& pcm);
    void setSourceGain(const QString& source, float gain) { m_gains[source].setTarget(gain); }
    void configure(const QMap<QByteArray, QSet<QString>>& routes);
    bool isOutputReady(const QByteArray& device) const;
    QString lastError() const { return m_lastError; }
    void setMuted(bool muted);
    bool isMuted() const { return m_muted; }
    void stop();
    void retryOutputs();
    void discardSource(const QString& source) { m_mixer.discard(source); m_gains.remove(source); }
signals:
    void outputsChanged();
    void outputFailed();
    void outputStateChanged();
private:
    explicit AudioPlayer(QObject* parent = nullptr);
    ~AudioPlayer() override;
    struct Endpoint;
    void tick();
    void closeOutputs();
    QMap<QByteArray, Endpoint*> m_outputs;
    PcmMixer m_mixer;
    QMap<QString, PcmGain> m_gains;
    QMediaDevices* m_devices;
    QTimer* m_timer;
    bool m_muted = true;
    bool m_primed = false;
    QElapsedTimer m_clock;
    QElapsedTimer m_reportClock, m_pcmClock;
    qint64 m_received = 0, m_requested = 0, m_missing = 0, m_maxTick = 0, m_maxGap = 0;
    QString m_lastError;
};
