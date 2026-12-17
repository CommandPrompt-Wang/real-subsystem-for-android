// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include "pcmmixer.h"
#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>

/// 音频输出与混音运行在独立线程，GUI 线程只投递数据和控制命令。
class AudioPlayer : public QObject {
    Q_OBJECT
public:
    static AudioPlayer* instance();
    void write(const QByteArray& pcm) { write(QStringLiteral("legacy"), pcm); }
    void write(const QString& source, const QByteArray& pcm);
    void setSourceGain(const QString& source, float gain);
    void configure(const QMap<QByteArray, QSet<QString>>& routes);
    bool isOutputReady(const QByteArray& device) const;
    QString lastError() const;
    void setMuted(bool muted);
    bool isMuted() const;
    void stop();
    void retryOutputs();
    void discardSource(const QString& source);
signals:
    void outputsChanged();
    void outputFailed();
    void outputStateChanged();
private:
    explicit AudioPlayer(QObject* parent = nullptr);
    ~AudioPlayer() override;
    struct Private;
    Private* d{nullptr};
};
