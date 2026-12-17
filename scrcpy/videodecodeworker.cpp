// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "videodecodeworker.h"
#include <QCoreApplication>

#include "scrcpy/videodecoderfactory.h"
#include "yuvconvert.h"
#include <utility>
#include <QElapsedTimer>

using namespace Scrcpy;

VideoDecodeWorker::VideoDecodeWorker(QObject* parent)
    : QObject(parent)
{
}

void VideoDecodeWorker::configure(quint32 codecId, const QSize& videoSize,
                                  bool clientResized, bool awaitingCodecConfig,
                                  bool gpuRendering)
{
    if (m_stopping)
    {
        return;
    }

    m_codecId = codecId;
    ++m_streamGeneration;
    {
        QMutexLocker locker(&m_latestMutex);
        m_latestFrameValid = false;
    }
    m_awaitingCodecConfig = awaitingCodecConfig;
    const bool backendChanged = m_gpuRendering != gpuRendering;
    m_gpuRendering = gpuRendering;

    if (!m_decoder)
    {
        m_decoder = createVideoDecoder();
        if (!m_decoder)
        {
            emit decodeFailed(QCoreApplication::translate("rs4a", "未找到 FFmpeg 解码库，无法解码画面"));
            return;
        }
    }

    SessionInfo info;
    info.codecId = codecId;
    info.videoSize = videoSize;
    info.clientResized = clientResized;
    info.preferHardware = gpuRendering;

    if (!m_decoderOpened || m_openedCodecId != codecId || backendChanged)
    {
        if (!m_decoder->open(info))
        {
            emit decodeFailed(m_decoder->lastError());
            return;
        }
        m_decoderOpened = true;
        m_openedCodecId = codecId;
        m_merger.reset();
        m_sessionSize = videoSize;
        m_reportedBackend.clear();
        emit decoderReady(QString::fromLatin1(videoDecoderName()), videoSize);
    }
    else if (m_sessionSize != videoSize)
    {
        m_sessionSize = videoSize;
        m_decoder->updateSession(videoSize, clientResized);
        emit frameSizeChanged(videoSize);
    }
}

void VideoDecodeWorker::submitTimed(quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data, qint64 queuedAt)
{
    QElapsedTimer timer;
    timer.start();
    m_queueMax = qMax(m_queueMax, timer.msecsSinceReference() - queuedAt);
    submit(pts, hasPts, keyFrame, data);
    m_decodeMax = qMax(m_decodeMax, timer.elapsed());
    ++m_profilePackets;
    if (!m_profileTimer.isValid()) m_profileTimer.start();
    if (m_profileTimer.elapsed() >= 2000) {
        emit pipelineTiming(m_profilePackets, m_queueMax, m_decodeMax);
        m_profilePackets = m_queueMax = m_decodeMax = 0;
        m_profileTimer.restart();
    }
}

void VideoDecodeWorker::submit(quint64 pts, bool hasPts, bool keyFrame,
                               const QByteArray& data)
{
    if (m_stopping || !m_decoder || !m_decoderOpened || data.isEmpty())
    {
        return;
    }

    if (m_submitTimer.isValid())
    {
        const qint64 gap = m_submitTimer.restart();
        if (gap >= 50)
        {
            emit submitGapMs(gap);
        }
    }
    else
    {
        m_submitTimer.start();
    }

    if (m_awaitingCodecConfig)
    {
        if (hasPts)
        {
            return;
        }
        m_awaitingCodecConfig = false;
    }

    QByteArray packet;
    if (!hasPts)
    {
        if (H26xConfigMerger::neededFor(m_codecId))
        {
            m_merger.merge(true, data);
        }
        return;
    }

    packet = H26xConfigMerger::neededFor(m_codecId)
                 ? m_merger.merge(false, data)
                 : data;

    const qint64 ptsUs = pts > quint64(INT64_MAX) ? -1 : qint64(pts);
    QElapsedTimer decoderTimer;
    decoderTimer.start();
    if (!m_decoder->submit(ptsUs, keyFrame, packet))
    {
        emit decodeFailed(m_decoder->lastError());
        return;
    }
    const qint64 submitElapsed = decoderTimer.elapsed();
    if (submitElapsed >= 50)
    {
        emit decodeSubmitMs(submitElapsed);
    }

    QElapsedTimer takeTimer;
    takeTimer.start();
    for (;;)
    {
        VideoFrame frame = m_decoder->takeFrame();
        if (!frame.isValid())
        {
            break;
        }

        const auto backend = m_decoder->backendName();
        if (backend != m_reportedBackend) {
            m_reportedBackend = backend;
            emit decoderReady(backend, frame.size);
        }

        {
            QMutexLocker locker(&m_latestMutex);
            m_latestFrame = std::move(frame);
            m_latestGeneration = m_streamGeneration;
            m_latestFrameValid = true;
        }
        bool expected = false;
        if (m_framePending.compare_exchange_strong(expected, true))
        {
            emit frameReadyAvailable();
        }
    }
    const qint64 takeElapsed = takeTimer.elapsed();
    if (takeElapsed >= 50)
    {
        emit decodeTakeMs(takeElapsed);
    }
}

void VideoDecodeWorker::takeLatestFrame()
{
    Scrcpy::VideoFrame frame;
    quint64 generation;
    {
        QMutexLocker locker(&m_latestMutex);
        if (!m_latestFrameValid)
        {
            m_framePending.store(false);
            return;
        }
        frame = std::move(m_latestFrame);
        generation = m_latestGeneration;
        m_latestFrameValid = false;
    }

    if (m_gpuRendering)
    {
        m_framePending.store(false);
        emit frameReadyYuv(frame);
        emit streamFrameReady(generation, frame.size);
        return;
    }

    QImage rgb(frame.size, QImage::Format_RGB32);
    if (Yuv::nv12ToRgb32(frame, rgb))
    {
        m_framePending.store(false);
        emit frameReady(rgb);
        emit streamFrameReady(generation, frame.size);
    }
    else
    {
        m_framePending.store(false);
    }
}

void VideoDecodeWorker::stop()
{
    m_stopping = true;
    m_merger.reset();
    if (m_decoder)
    {
        m_decoder->close();
    }
    m_decoder.reset();
    m_decoderOpened = false;
    m_openedCodecId = 0;
}
