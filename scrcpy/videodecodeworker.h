// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef VIDEODECODEWORKER_H
#define VIDEODECODEWORKER_H

#include <QObject>
#include <QSize>
#include <atomic>
#include <QMutex>
#include <QElapsedTimer>

#include "scrcpy/h26xconfigmerger.h"
#include "scrcpy/videodecoder.h"
 
Q_DECLARE_METATYPE(Scrcpy::VideoFrame)

class VideoDecodeWorker : public QObject
{
    Q_OBJECT

public:
    explicit VideoDecodeWorker(QObject* parent = nullptr);

public slots:
    void configure(quint32 codecId, const QSize& videoSize, bool clientResized,
                   bool awaitingCodecConfig, bool gpuRendering);
    void submit(quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data);
    void submitTimed(quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data, qint64 queuedAt);
    void takeLatestFrame();
    void stop();

signals:
    void decoderReady(const QString& decoderName, const QSize& videoSize);
    void frameReady(const QImage& frame);
    void frameReadyYuv(const Scrcpy::VideoFrame& frame);
    void frameReadyAvailable();
    void streamFrameReady(quint64 generation, const QSize& size);
    void frameSizeChanged(const QSize& videoSize);
    void decodeFailed(const QString& reason);
    void submitGapMs(qint64 ms);
    void decodeSubmitMs(qint64 ms);
    void decodeTakeMs(qint64 ms);
    void pipelineTiming(qint64 packets, qint64 queueMaxMs, qint64 decodeMaxMs);

private:
    std::unique_ptr<Scrcpy::VideoDecoder> m_decoder;
    Scrcpy::H26xConfigMerger m_merger;
    quint32 m_codecId = 0;
    quint32 m_openedCodecId = 0;
    QSize m_sessionSize;
    quint64 m_streamGeneration = 0;
    quint64 m_latestGeneration = 0;
    bool m_decoderOpened = false;
    bool m_awaitingCodecConfig = false;
    bool m_stopping = false;
    bool m_gpuRendering = false;
    QMutex m_latestMutex;
    Scrcpy::VideoFrame m_latestFrame;
    bool m_latestFrameValid = false;
    std::atomic_bool m_framePending{false};
    QElapsedTimer m_submitTimer;
    QString m_reportedBackend;
    QElapsedTimer m_profileTimer;
    qint64 m_profilePackets = 0, m_queueMax = 0, m_decodeMax = 0;
};

#endif
#include <QImage>
