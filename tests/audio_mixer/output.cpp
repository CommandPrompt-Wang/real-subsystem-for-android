// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "audio/audioplayer.h"
#include "app/appconfig.h"
#include "app/logbus.h"
#include <QAudioDevice>
#include <QCoreApplication>
#include <QEventLoop>
#include <QMediaDevices>
#include <QTimer>
#include <QDebug>
#include <cmath>
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const bool jitter = app.arguments().contains("--jitter");
    AppConfig::audioDebugLog = jitter;
    QObject::connect(LogBus::instance(), &LogBus::appended, &app, [](const LogEntry& entry) { qInfo().noquote() << entry.text; });
    const int packetFrames = jitter ? 1920 : 480;
    const auto device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) { qWarning() << "No default audio output"; return 77; }
    qInfo() << "audio output" << device.description();
    auto* player = AudioPlayer::instance();
    const auto configure = [&] { player->configure({{device.id(), {"first", "second"}}}); };
    QObject::connect(player, &AudioPlayer::outputsChanged, &app, configure);
    configure();
    {
        QEventLoop loop;
        QTimer poll;
        poll.setInterval(10);
        bool ready = false;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (player->isOutputReady(device.id())) { ready = true; loop.quit(); }
        });
        QObject::connect(player, &AudioPlayer::outputFailed, &loop, &QEventLoop::quit);
        QTimer::singleShot(2000, &loop, &QEventLoop::quit);
        poll.start();
        loop.exec();
        poll.stop();
        if (!ready) { qCritical() << player->lastError(); return 1; }
    }
    auto* timer = new QTimer(&app);
    timer->setInterval(jitter ? 40 : 10); timer->setTimerType(Qt::PreciseTimer);
    QObject::connect(timer, &QTimer::timeout, &app, [&, tick = 0]() mutable {
        QByteArray pcm(packetFrames * 4, '\0');
        for (int i = 0; i < packetFrames; ++i) {
            const qint16 value = qint16(std::sin((tick * packetFrames + i) * 2 * 3.141592653589793 * 440 / 48000) * 512);
            qToLittleEndian<qint16>(value, pcm.data() + i * 4);
            qToLittleEndian<qint16>(value, pcm.data() + i * 4 + 2);
        }
        player->write("first", pcm); player->write("second", pcm);
        if (jitter) timer->setInterval(tick % 2 ? 35 : 45);
        if (++tick == (jitter ? 150 : 60)) {
            timer->stop();
            const bool ready = player->isOutputReady(device.id());
            player->stop();
            qInfo() << "output ready after mix" << ready << player->lastError();
            app.exit(ready ? 0 : 2);
        }
    });
    timer->start();
    QTimer::singleShot(10000, &app, [&] { player->stop(); app.exit(3); });
    return app.exec();
}
