// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "audio/pcmgain.h"
#include "audio/pcmmixer.h"
#include "audio/audiorouting.h"
#include <QCoreApplication>
#include <QDebug>
#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x; return 1; } } while (false)
static QByteArray samples(qint16 left, qint16 right, int frames) {
    QByteArray result(frames * 4, '\0');
    for (int i = 0; i < frames; ++i) {
        qToLittleEndian<qint16>(left, result.data() + i * 4);
        qToLittleEndian<qint16>(right, result.data() + i * 4 + 2);
    }
    return result;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Main -> Android, headphones -> PC: headphone playback must be redirected,
    // not merged with the main row's Android destination.
    CHECK(AudioRouting::mainRoute({1, 2, 2}, true) == 2);
    CHECK(AudioRouting::mainRoute({1, 2, 2}, false) == 1);
    CHECK(AudioRouting::mainRoute({2, 2, 1}, true) == 1);
    CHECK(AudioRouting::mainRoute({1, 2, 3}, true) == 3);
    CHECK(AudioRouting::mainRoute({1, 2, 0}, true) == 0);
    PcmGain initiallyMuted;
    initiallyMuted.setTarget(0.f);
    CHECK(initiallyMuted.apply(samples(20000, -20000, 480)) == QByteArray(1920, char(0)));
    PcmGain gain;
    CHECK(gain.apply(samples(20000, -20000, 1)) == samples(20000, -20000, 1));
    gain.setTarget(0.f);
    auto faded = gain.apply(samples(20000, -20000, 480));
    CHECK(qFromLittleEndian<qint16>(faded.data()) > 0);
    CHECK(qFromLittleEndian<qint16>(faded.data() + 240 * 4) == 0);
    CHECK(qFromLittleEndian<qint16>(faded.data() + 240 * 4 + 2) == 0);
    gain.setTarget(.5f);
    faded = gain.apply(samples(20000, -20000, 480));
    CHECK(qFromLittleEndian<qint16>(faded.data() + 240 * 4) == 10000);
    CHECK(qFromLittleEndian<qint16>(faded.data() + 240 * 4 + 2) == -10000);
    gain.setTarget(1.f);
    gain.apply(samples(1, 1, 240));
    CHECK(gain.apply(samples(20000, -20000, 1)) == samples(20000, -20000, 1));
    PcmMixer mixer;
    mixer.push("a", samples(20000, -20000, 480));
    mixer.push("b", samples(20000, -20000, 480));
    const auto blocks = mixer.take({"a", "b"});
    const auto mixed = PcmMixer::mix(blocks, {"a", "b"});
    CHECK(qFromLittleEndian<qint16>(mixed.data()) == 32767);
    CHECK(qFromLittleEndian<qint16>(mixed.data() + 2) == -32768);
    const auto fanout = PcmMixer::mix(blocks, {"a"});
    CHECK(fanout == PcmMixer::mix(blocks, {"a"}));
    CHECK(qFromLittleEndian<qint16>(fanout.data()) == 20000);
    CHECK(mixer.take({"a"})["a"].isEmpty());
    CHECK(PcmMixer::mix({}, {"missing"}) == QByteArray(1920, '\0'));
    const auto frame = samples(100, -100, 1);
    mixer.push("a", frame.left(3));
    CHECK(mixer.take({"a"})["a"].isEmpty());
    mixer.push("a", frame.mid(3));
    CHECK(mixer.take({"a"})["a"] == frame);
    mixer.push("a", samples(1, 2, 10000));
    int retained = 0;
    for (int i = 0; i < 11; ++i) retained += mixer.take({"a"})["a"].size();
    CHECK(retained == 19200);
    mixer.push("old", frame);
    mixer.take({"other"});
    CHECK(mixer.take({"old"})["old"].isEmpty());
    return 0;
}
