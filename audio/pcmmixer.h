// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QByteArray>
#include <QMap>
#include <QSet>
#include <QString>
#include <QtEndian>
#include <algorithm>

// 48 kHz stereo signed 16-bit LE; consume a source once, then fan out its block.
class PcmMixer {
public:
    void push(const QString& source, const QByteArray& pcm) {
        auto& queue = queues[source]; queue.append(pcm);
        constexpr int limit = 19200;
        if (queue.size() > limit) queue.remove(0, ((queue.size() - limit + 3) / 4) * 4);
    }
    void clear() { queues.clear(); }
    void discard(const QString& source) { queues.remove(source); }
    qsizetype queuedFrames(const QString& source) const {
        const auto it = queues.constFind(source);
        return it == queues.cend() ? 0 : it->size() / 4;
    }
    QMap<QString, QByteArray> take(const QSet<QString>& sources, int frames = 480) {
        QMap<QString, QByteArray> blocks;
        for (auto it = queues.begin(); it != queues.end();)
            if (!sources.contains(it.key())) it = queues.erase(it); else ++it;
        for (const auto& source : sources) {
            auto& queue = queues[source];
            const auto count = qMin(qsizetype(frames * 4), queue.size() / 4 * 4);
            blocks.insert(source, queue.left(count)); queue.remove(0, count);
        }
        return blocks;
    }
    static QByteArray mix(const QMap<QString, QByteArray>& blocks, const QSet<QString>& sources, int frames = 480) {
        QByteArray result(frames * 4, '\0');
        for (int sample = 0; sample < frames * 2; ++sample) {
            qint64 sum = 0;
            for (const auto& source : sources) {
                const auto it = blocks.constFind(source);
                if (it != blocks.cend() && sample * 2 + 2 <= it->size())
                    sum += qFromLittleEndian<qint16>(it->constData() + sample * 2);
            }
            qToLittleEndian<qint16>(qint16(std::clamp<qint64>(sum, -32768, 32767)), result.data() + sample * 2);
        }
        return result;
    }
private:
    QMap<QString, QByteArray> queues;
};
