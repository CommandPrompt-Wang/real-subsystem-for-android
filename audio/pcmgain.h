// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QByteArray>
#include <QtEndian>
#include <algorithm>
#include <cmath>

// A 5 ms ramp at 48 kHz, shared by both channels; no gain recovery/amplification.
class PcmGain {
public:
    void setTarget(float gain) {
        const float next = std::isfinite(gain) ? std::clamp(gain, 0.f, 1.f) : 1.f;
        if (!started) { current = target = next; remaining = 0; return; }
        if (next == target) return;
        target = next;
        remaining = 240;
    }
    QByteArray apply(QByteArray pcm) {
        if (pcm.size() >= 4) started = true;
        for (qsizetype offset = 0; offset + 4 <= pcm.size(); offset += 4) {
            if (remaining) { current += (target - current) / remaining; --remaining; }
            else current = target;
            for (int channel = 0; channel < 2; ++channel) {
                char* sample = pcm.data() + offset + channel * 2;
                const auto value = qFromLittleEndian<qint16>(sample);
                qToLittleEndian<qint16>(qint16(std::lround(value * current)), sample);
            }
        }
        return pcm;
    }
private:
    float current = 1.f, target = 1.f;
    int remaining = 0;
    bool started = false;
};
