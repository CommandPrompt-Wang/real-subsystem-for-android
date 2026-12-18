// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "adb/utils.h"
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "app/applauncher.h"
// 真机回归：先占用本次会话的 reverse 端点，验证 forward 建链和回收。
#include "appconfig.h"
#include "scrcpy/scrcpyconnection.h"
#include "scrcpy/scrcpyprotocol.h"
#include "mirror/inputrouter.h"
#include "mirror/uhidtouchscreen.h"

#include <memory>
#include <QCoreApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTimer>
#include <QtEndian>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const bool backgroundTest = app.arguments().contains("--background");
    const bool normalLayoutTest = app.arguments().contains("--app-layout");
    const bool admLayoutTest = app.arguments().contains("--shortcut-adm") || normalLayoutTest || backgroundTest;
    const bool shortcutTest = app.arguments().contains("--shortcut") || admLayoutTest;
    const bool penTest = app.arguments().contains("--pen");
    const bool routingTest = app.arguments().contains("--routing");
    const bool audioTest = app.arguments().contains("--audio");
    const bool mainTouch = app.arguments().contains("--touch-main");
    const bool mixedTouch = app.arguments().contains("--mixed-touch-main");
    const bool mainPen = app.arguments().contains("--pen-main");
    const bool uhidTouchTest = app.arguments().contains("--uhid-touch");
    if (argc != 3 && !(argc == 4 && (penTest || mainTouch || mainPen || mixedTouch || routingTest || audioTest || shortcutTest || uhidTouchTest))) {
        qCritical() << "Usage: scrcpy_tunnel_test <adb.exe> <serial> [--audio|--pen|--uhid-touch|--routing|--touch-main|--pen-main|--mixed-touch-main|--shortcut|--shortcut-adm|--app-layout|--background]";
        return 1;
    }
    AppConfig::adbPath = app.arguments().at(1);
    if (mainTouch || mainPen || mixedTouch)
        qWarning() << "Manual comparison: sends a stroke into the foreground app on display 0.";
    const auto serial = app.arguments().at(2);
    const auto adb = [&](QStringList args, QByteArray* output = nullptr) {
        QProcess process;
        process.start(AppConfig::adbPath, QStringList{"-s", serial} + args);
        if (!process.waitForFinished(5000)) {
            process.kill();
            process.waitForFinished();
            return false;
        }
        if (output) *output = process.readAllStandardOutput();
        if (process.exitCode()) qWarning() << process.readAllStandardError();
        return process.exitStatus() == QProcess::NormalExit && !process.exitCode();
    };

    QTcpServer sink;
    if (!sink.listen(QHostAddress::LocalHost, 0)) return 1;
    ScrcpyConnection conn;
    QString endpoint;
    bool reserved = false, forwarded = false, video = false, control = false, stopping = false;
    bool penFailed = false;
    QSize frame;
    int audioStage = 0;
    bool audioReady = false, audioPassed = false;
    bool baselineHeadset = false;
    int routeSamples = 0;
    qint64 audioBytes = 0, stageBytes = 0, stagePeak = 0;
    QElapsedTimer audioClock;
    QObject::connect(&conn, &ScrcpyConnection::audioStatusChanged, &app, [&](const QJsonObject& status) {
        if (!audioTest) return;
        qInfo() << "audio status" << audioStage << status;
        if (!status.value("error").toString().isEmpty() || !status.value("playback").toBool()) {
            penFailed = true;
            QTimer::singleShot(0, &conn, &ScrcpyConnection::stop);
            return;
        }
        const int uid = status.value("uid").toInt(-1);
        if (audioStage == 1 && status.value("routeKnown").toBool()) baselineHeadset = status.value("headset").toBool();
        if (audioStage == 4 && !status.value("keep").toBool() && audioClock.elapsed() >= 500) {
            if (!status.value("routeKnown").toBool() || status.value("headset").toBool() != baselineHeadset) {
                qCritical() << "Physical route changed after exclusive capture";
                penFailed = true;
                QTimer::singleShot(0, &conn, &ScrcpyConnection::stop);
                return;
            }
            ++routeSamples;
        }
        audioReady = audioStage == 4 ? !status.value("keep").toBool() && uid == 0
            : status.value("keep").toBool() && (audioStage == 1 ? uid == 0
            : audioStage == 2 ? uid > 0 : audioStage == 3 ? uid == 0 && status.value("excluded").toInt() == 1
            : audioStage == 5 && !status.value("enabled").toBool());
        if (audioStage == 5 && audioReady && status.value("capturing").toBool()) {
            QTimer::singleShot(100, &conn, &ScrcpyConnection::requestAudioStatus);
            return;
        }
        if (audioStage == 5 && audioReady) {
            audioPassed = true;
            QTimer::singleShot(0, &conn, &ScrcpyConnection::stop);
        }
    });
    QObject::connect(&conn, &ScrcpyConnection::audioPcmArrived, &app, [&](const QByteArray& pcm) {
        if (!audioTest) return;
        audioBytes += pcm.size();
        if (audioClock.isValid() && audioClock.elapsed() >= 200) {
            stageBytes += pcm.size();
            for (int i = 0; i + 1 < pcm.size(); i += 2)
                stagePeak = qMax(stagePeak, qint64(qAbs(int(qFromLittleEndian<qint16>(pcm.constData() + i)))));
        }
    });
    InputRouter router;
    int routingPackets = 0;
    router.output = [&](const InputRouter::Event& e) {
        ++routingPackets;
        if (routingTest) qInfo() << "routing output" << e.target << e.action << e.id;
        const bool ok = e.target == InputRouter::Pen
            ? conn.injectPen(e.action, e.tool, e.position, e.size, e.pressure, e.xTilt, e.yTilt, e.buttons)
            : conn.injectTouch(e.action, e.id, e.position.x(), e.position.y(), e.size.width(), e.size.height(),
                               e.pressure, e.actionButton, e.buttons);
        if (!ok) penFailed = true;
    };
    QObject::connect(&conn, &ScrcpyConnection::logMessage, &app, [&](const QString& line) {
        qInfo().noquote() << line;
        if (line.contains("Pen injection failed") || line.contains("ERROR")) penFailed = true;
        static const QRegularExpression scid("scid=([0-9a-f]{8})");
        const auto match = scid.match(line);
        if (endpoint.isEmpty() && match.hasMatch())
            endpoint = "localabstract:scrcpy_" + match.captured(1);
    });
    QObject::connect(&conn, &ScrcpyConnection::stateChanged, &app, [&](ScrcpyConnection::State state) {
        if (state == ScrcpyConnection::State::Tunneling && !endpoint.isEmpty()) {
            reserved = adb({"reverse", "--no-rebind", endpoint, QString("tcp:%1").arg(sink.serverPort())});
        } else if (state == ScrcpyConnection::State::Launching && reserved) {
            // 在 Android server 绑定同名 socket 前释放测试占位。
            reserved = !adb({"reverse", "--remove", endpoint});
            QByteArray list;
            forwarded = !reserved && adb({"forward", "--list"}, &list) && list.contains(endpoint.toUtf8());
        }
    });
    const auto check = [&] {
        if (!video || !control || stopping || (shortcutTest && conn.virtualDisplayId() <= 0)) return;
        stopping = true;
        if (shortcutTest) {
            const int display = conn.virtualDisplayId();
            AppLaunch::Request request;
            request.adb = AppConfig::adbPath; request.serial = serial; request.display = display;
            request.package = "com.microsoft.emmx"; request.shortcutId = "dynamic-new-incognito-tab-shortcut";
            request.intent = {"-a", "chromium.shortcut.action.OPEN_NEW_INCOGNITO_WINDOW", "-n", "com.microsoft.emmx/org.chromium.chrome.browser.LauncherShortcutActivity"};
            if (admLayoutTest) {
                request.package = "com.dv.adm";
                request.intent = {"-n", "com.dv.adm/com.dv.get.Main"};
            }
            QByteArray output;
            const auto shell = "su 2000 -c " + AppLaunch::quote(AppLaunch::command(request));
            if (!admLayoutTest) adb({"shell", shell}, &output);
            if (!admLayoutTest) qInfo() << "shell denied" << AppLaunch::permissionDenied(QString::fromUtf8(output));
            if (!admLayoutTest && !AppLaunch::permissionDenied(QString::fromUtf8(output))) qWarning() << "Shell comparison inconclusive on this ROM; continue Root verification";
            request.allowRoot = true;
            QEventLoop launchLoop;
            bool launched = false;
            if (normalLayoutTest) { launched = conn.startApp("com.dv.adm"); QTimer::singleShot(1000, &launchLoop, &QEventLoop::quit); }
            else AppLaunch::Job::start(request, &launchLoop, [&](const AppLaunch::Result& result) {
                launched = result.backend == AppLaunch::Backend::Root && result.outcome == AppLaunch::Outcome::Started;
                qInfo() << "root launch" << launched << result.detail;
                launchLoop.quit();
            }, {}, AppLaunch::Backend::Root);
            QTimer::singleShot(35000, &launchLoop, &QEventLoop::quit);
            launchLoop.exec();
            if (!launched) penFailed = true;
            if (!conn.resizeVirtualDisplay(640, 960)) penFailed = true;
            QTimer::singleShot(2500, &conn, [&, display] {
                QByteArray tasks;
                const bool listed = adb({"shell", "am stack list"}, &tasks);
                const QString text = QString::fromUtf8(tasks);
                qInfo() << "launch display verified" << display;
                bool parsed = false;
                const auto entries = Utils::parseDisplayTasks(text, display, &parsed);
                bool found = false;
                for (const auto& task : entries) found |= task.package == (admLayoutTest ? "com.dv.adm" : "com.microsoft.emmx");
                const QString block = text.split(QRegularExpression("(?=RootTask id=)")).filter(QRegularExpression(QString("displayId=%1(?: |\\r|\\n)").arg(display))).join("\n");
                const bool fullscreen = block.contains("mWindowingMode=fullscreen") && !block.contains("mWindowingMode=freeform");
                const bool resized = frame == QSize(640, 960) && block.contains("bounds=[0,0][640,960]");
                qInfo() << "fullscreen / resized" << fullscreen << resized << frame;
                if (!fullscreen || !resized) penFailed = true;
                if (!listed || !parsed || !found) penFailed = true;
                if (backgroundTest && found) {
                    const QString prefix = "CLASSPATH=/data/local/tmp/rs4a-launch.jar app_process / com.genymobile.scrcpy.TaskLifecycle ";
                    const auto operation = [&](const QString& arguments) {
                        QByteArray probe;
                        const bool ok = adb({"shell", "su 2000 -c " + AppLaunch::quote(prefix + arguments)}, &probe);
                        const QString text = QString::fromUtf8(probe);
                        const QString marker = "RSA_TASK_RESULT ";
                        const int start = text.lastIndexOf(marker);
                        const auto result = start >= 0 ? QJsonDocument::fromJson(text.mid(start + marker.size()).trimmed().toUtf8()).object() : QJsonObject();
                        qInfo() << "TASK OPERATION" << arguments.section(' ', 0, 0) << ok << text;
                        if (!ok || result.isEmpty()) penFailed = true;
                        return result;
                    };
                    for (int pass = 0; pass < 2; ++pass) {
                        auto record = operation("background " + QString::number(display));
                        if (record.isEmpty()) break;
                        record.insert("id", "regression");
                        const auto saved = record.value("tasks").toArray();
                        bool preserved = false;
                        QByteArray primary;
                        adb({"shell", "am stack list"}, &primary);
                        const auto mainTasks = Utils::parseDisplayTasks(QString::fromUtf8(primary), 0);
                        for (const auto& task : mainTasks)
                            for (const auto& expected : saved) preserved |= task.id == expected.toObject().value("task").toInt();
                        if (!preserved) penFailed = true;
                        auto wrongDevice = record;
                        if (pass == 0) wrongDevice.insert("identity", "different-device");
                        else wrongDevice.insert("boot", "different-boot");
                        const auto wrong = operation("restore " + QString::number(display) + " "
                            + AppLaunch::quote(QString::fromUtf8(QJsonDocument(QJsonArray{wrongDevice}).toJson(QJsonDocument::Compact))));
                        if (wrong.value("restored").toBool()) penFailed = true;
                        const auto restored = operation("restore " + QString::number(display) + " "
                            + AppLaunch::quote(QString::fromUtf8(QJsonDocument(QJsonArray{record}).toJson(QJsonDocument::Compact))));
                        if (!restored.value("restored").toBool()) penFailed = true;
                        QByteArray current;
                        adb({"shell", "am stack list"}, &current);
                        const auto again = Utils::parseDisplayTasks(QString::fromUtf8(current), display);
                        bool sameId = false;
                        for (const auto& task : again)
                            for (const auto& expected : saved) sameId |= task.id == expected.toObject().value("task").toInt();
                        if (!sameId) penFailed = true;
                        qInfo() << "BACKGROUND ROUNDTRIP" << pass << "same task" << sameId;
                    }
                }
                // Remove only tasks in our own temporary display before stopping it.
                auto matches = QRegularExpression("(?:RootTask|Stack) id=(\\d+).*displayId=(\\d+)").globalMatch(text);
                while (matches.hasNext()) { auto match = matches.next(); if (match.captured(2).toInt() == display) adb({"shell","am","stack","remove",match.captured(1)}); }
                conn.stop();
            });
        } else if (audioTest) {
            audioStage = 1;
            audioClock.start();
            conn.configureAudio({}, {}, true, true);
            auto* timer = new QTimer(&conn);
            timer->setInterval(100);
            QObject::connect(timer, &QTimer::timeout, &conn, [&, timer] {
                if (audioStage == 4) {
                    conn.requestAudioStatus();
                    if (audioClock.elapsed() < 3000 || routeSamples < 5) return;
                }
                if (!audioReady || stageBytes < 19200 || audioStage >= 5) return;
                qInfo() << "audio stage" << audioStage << "bytes" << stageBytes << "peak" << stagePeak;
                ++audioStage; stageBytes = 0; stagePeak = 0; audioReady = false; audioClock.restart();
                if (audioStage == 2) conn.configureAudio("com.android.shell", {}, true, true);
                else if (audioStage == 3) conn.configureAudio({}, {"com.android.shell"}, true, true);
                else if (audioStage == 4) conn.configureAudio({}, {}, false, true);
                else { timer->stop(); conn.configureAudio({}, {}, true, false); }
            });
            timer->start();
        } else if (routingTest) {
            auto* timer = new QTimer(&conn);
            timer->setInterval(40);
            timer->setTimerType(Qt::PreciseTimer);
            QObject::connect(timer, &QTimer::timeout, &conn, [&, timer, tick = 0]() mutable {
                if (tick < 27) {
                    const int index = tick / 3;
                    const int from = index / 3, to = index % 3, step = tick % 3;
                    if (step == 0) {
                        qInfo() << "mapping" << from << to;
                        std::array<int, 3> targets{-1, -1, -1};
                        targets[from] = to;
                        router.setTargets(targets);
                    }
                    InputRouter::Event e;
                    e.id = 42; e.size = frame; e.position = {100 + step * 40 + from * 150, 100 + to * 100};
                    e.action = step == 0 ? 0 : step == 1 ? 2 : 1;
                    e.pressure = step == 2 ? 0 : 32768;
                    e.actionButton = step == 1 ? 0 : 1; e.buttons = step == 2 ? 0 : 1;
                    router.route(from, e);
                } else {
                    router.setTargets({2, 2, 2});
                    InputRouter::Event e;
                    e.size = frame; e.position = {100, 100}; e.actionButton = 1; e.buttons = 1; e.pressure = 65535;
                    router.route(0, e);
                    router.setTargets({-1, -1, -1});
                    timer->stop();
                    QTimer::singleShot(500, &conn, &ScrcpyConnection::stop);
                }
                ++tick;
            });
            timer->start();
        } else if (mainTouch || mainPen || mixedTouch) {
            for (int step = 0; step <= 31; ++step) {
                QTimer::singleShot(300 + step * 20, &conn, [&, step] {
                    const quint8 action = step == 0 ? 0 : step == 31 ? 1 : 2;
                    const int x = (300 + qMin(step, 30) * 500 / 30) * frame.width() / 1280;
                    const int y = (mainPen ? 1200 : mixedTouch ? 1350 : 1050) * frame.height() / 2772;
                    const quint16 pressure = action == 1 ? 0 : 65535;
                    const bool ok = mainPen
                        ? conn.injectPen(action, 2, {x, y}, frame, pressure, 0, 0, 0)
                        : conn.injectTouch(action, 7, x, y, frame.width(), frame.height(), pressure, 0, 0);
                    if (!ok) penFailed = true;
                    if (mixedTouch && step > 0 && step < 31)
                        conn.injectTouch(step == 1 ? 0 : step == 30 ? 1 : 2,
                            ScrcpyProtocol::kPointerIdMouse, x, y,
                            frame.width(), frame.height(), step == 30 ? 0 : 65535, 1, step == 30 ? 0 : 1);
                });
            }
            QTimer::singleShot(1600, &conn, &ScrcpyConnection::stop);
        } else if (uhidTouchTest) {
            if (!conn.openHardwareTouchscreen()) {
                penFailed = true;
                QTimer::singleShot(0, &conn, &ScrcpyConnection::stop);
                return;
            }
            auto touch = std::make_shared<UhidTouchscreen>();
            QTimer::singleShot(400, &conn, [&, touch] {
                QByteArray names;
                adb({"shell", "for f in /sys/class/input/event*/device/name; do echo \"$f=$(cat $f)\"; done"}, &names);
                const QString listing = QString::fromUtf8(names);
                qInfo().noquote() << listing;
                if (!listing.contains(QStringLiteral("RSA Virtual Touchscreen"))) penFailed = true;
                QByteArray details;
                adb({"shell", "getevent -pl 2>&1 | grep -A 40 'RSA Virtual Touchscreen'"}, &details);
                const QString detailText = QString::fromUtf8(details);
                qInfo().noquote() << detailText;
                if (!detailText.contains(QStringLiteral("ABS_MT_POSITION_X"))
                    || !detailText.contains(QStringLiteral("ABS_MT_POSITION_Y"))
                    || !detailText.contains(QStringLiteral("ABS_MT_TRACKING_ID")))
                {
                    penFailed = true;
                }
                const QRegularExpression eventPathPattern(
                    QStringLiteral("/sys/class/input/(event\\d+)/device/name=RSA Virtual Touchscreen"));
                const auto eventPathMatch = eventPathPattern.match(listing);
                if (!eventPathMatch.hasMatch())
                {
                    penFailed = true;
                    QTimer::singleShot(0, &conn, &ScrcpyConnection::stop);
                    return;
                }
                auto* capture = new QProcess(&conn);
                capture->start(AppConfig::adbPath,
                               QStringList{"-s", serial, "shell", "timeout", "2", "getevent", "-lt",
                                           QStringLiteral("/dev/input/") + eventPathMatch.captured(1)});
                const QSize size = frame.isValid() ? frame : QSize(800, 600);
                QTimer::singleShot(350, &conn, [&, touch, size, capture] {
                    conn.sendHardwareTouchscreenReport(
                        touch->update(0, 1, QPoint(size.width() / 2, size.height() / 2), size));
                    QTimer::singleShot(100, &conn, [&, touch, size, capture] {
                        conn.sendHardwareTouchscreenReport(
                            touch->update(0, 2, QPoint(size.width() / 3, size.height() / 3), size));
                        QTimer::singleShot(100, &conn, [&, touch, size, capture] {
                            conn.sendHardwareTouchscreenReport(
                                touch->update(2, 1, QPoint(size.width() / 2, size.height() / 3), size));
                            QTimer::singleShot(100, &conn, [&, touch, capture] {
                                conn.sendHardwareTouchscreenReport(touch->releaseAll());
                                QTimer::singleShot(1500, &conn, [&, capture] {
                                    capture->waitForFinished(800);
                                    const QString events = QString::fromUtf8(capture->readAllStandardOutput());
                                    qInfo().noquote() << events;
                                    if (!events.contains(QStringLiteral("ABS_MT_TRACKING_ID"))
                                        || !events.contains(QStringLiteral("ABS_MT_POSITION_X"))
                                        || !events.contains(QStringLiteral("ABS_MT_POSITION_Y")))
                                    {
                                        penFailed = true;
                                    }
                                    capture->deleteLater();
                                    conn.closeHardwareTouchscreen();
                                    QTimer::singleShot(200, &conn, &ScrcpyConnection::stop);
                                });
                            });
                        });
                    });
                });
            });
        } else if (penTest) {
            int delay = 0;
            for (quint8 tool : {ScrcpyProtocol::kToolStylus, ScrcpyProtocol::kToolEraser}) {
                for (quint8 action : {quint8(9), quint8(7), quint8(10), quint8(0), quint8(2), quint8(1)}) {
                    QTimer::singleShot(delay, &conn, [&, tool, action] {
                        const bool down = action == 0 || action == 2;
                        if (!conn.injectPen(action, tool, {100, 100}, frame, down ? 32768 : 0, 1500, -2000, 0))
                            penFailed = true;
                    });
                    delay += 50;
                }
            }
            QTimer::singleShot(delay + 500, &conn, &ScrcpyConnection::stop);
        } else QTimer::singleShot(0, &conn, &ScrcpyConnection::stop);
    };
    QObject::connect(&conn, &ScrcpyConnection::virtualDisplayIdChanged, &app, [&](int) { check(); });
    QObject::connect(&conn, &ScrcpyConnection::streamInfoChanged, &app, [&](const Scrcpy::SessionInfo& info) { frame = info.videoSize; });
    QObject::connect(&conn, &ScrcpyConnection::sessionReady, &app,
        [&](const QString& name, quint32, const QSize& size) {
            video = !name.isEmpty() && size.isValid();
            frame = size;
            check();
        });
    QObject::connect(&conn, &ScrcpyConnection::controlChannelChanged, &app, [&](bool ready) {
        control = ready;
        check();
    });
    QObject::connect(&conn, &ScrcpyConnection::finished, &app, [&](const QString& reason) {
        if (routingTest) qInfo() << "routing packets" << routingPackets << "expected 29";
        if (audioTest) qInfo() << "audio bytes" << audioBytes << "passed" << audioPassed;
        app.exit(stopping && forwarded && reason.isEmpty() && !penFailed
                 && (!routingTest || routingPackets == 29) && (!audioTest || audioPassed) ? 0 : 2);
    });
    QTimer::singleShot(0, &conn, [&] {
        Scrcpy::ServerParams params;
        params.audio = audioTest || !(penTest || mainTouch || mainPen || mixedTouch || routingTest || uhidTouchTest);
        if (audioTest) params.audioSource = "playback";
        if (mainTouch || mainPen || mixedTouch) params.maxSize = 1280;
        if (shortcutTest) params.audio = false;
        if (penTest || routingTest || audioTest || shortcutTest || uhidTouchTest) params.newDisplay = "800x600";
        if (shortcutTest) params.flexDisplay = true;
        conn.start(serial, params);
    });
    QTimer::singleShot(25000, &app, [&] { app.exit(3); });
    const int result = app.exec();
    conn.stop();
    ScrcpyConnection::waitForTunnelCleanup();
    if (reserved && !adb({"reverse", "--remove", endpoint})) return 4;
    QByteArray list;
    if (!adb({"forward", "--list"}, &list) || list.contains(endpoint.toUtf8())) return 4;
    return result;
}
