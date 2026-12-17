// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "app/storageforwardcleanup.h"
#include "mirror/virtualdisplaycleanup.h"
#include "adb/processcleanup.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QDebug>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x; return 1; } } while (false)
static QString read(const QString& path) { QFile file(path); if (!file.open(QIODevice::ReadOnly)) return {}; return QString::fromUtf8(file.readAll()); }
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
    if (arguments.contains("--host")) { QTimer::singleShot(10000, &app, &QCoreApplication::quit); return app.exec(); }
    if (arguments.contains("-s")) {
        QFile log(qEnvironmentVariable("RS4A_CLEANUP_TEST_LOG"));
        if (log.open(QIODevice::Append)) { log.write(arguments.mid(1).join(' ').toUtf8() + '\n'); log.close(); }
        if (qEnvironmentVariable("RS4A_CLEANUP_TEST_MODE") == "hang") {
            QTimer::singleShot(10000, &app, &QCoreApplication::quit); return app.exec();
        }
        if (arguments.contains("list")) {
            QTimer::singleShot(120, &app, [&] {
                std::puts("RootTask id=10 displayId=7\nRootTask id=11 displayId=8");
                app.quit();
            });
            return app.exec();
        }
        return 0;
    }
    QTemporaryDir directory;
    CHECK(directory.isValid());
    const auto log = directory.filePath("commands.log");
    qputenv("RS4A_CLEANUP_TEST_LOG", log.toUtf8());
    int ticks = 0;
    QTimer heartbeat;
    heartbeat.setInterval(5);
    QObject::connect(&heartbeat, &QTimer::timeout, &app, [&] { ++ticks; });
    heartbeat.start();
    const auto wait = [&](const std::function<bool()>& done, int timeout = 5000) {
        QEventLoop loop;
        QTimer poll, deadline;
        poll.setInterval(5); deadline.setSingleShot(true);
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] { if (done()) loop.quit(); });
        QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
        poll.start(); deadline.start(timeout); loop.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return done();
    };
    bool released = false;
    QPointer<QObject> resource = new QObject;
    VirtualDisplayCleanup::start(resource, app.applicationFilePath(), "old-device", 7, [&] { released = true; });
    CHECK(!released && resource);
    CHECK(wait([&] { return released; }));
    CHECK(!resource && ticks > 2);
    CHECK(read(log).contains("-s old-device shell am stack remove 10"));
    CHECK(!read(log).contains("remove 11"));

    qputenv("RS4A_CLEANUP_TEST_MODE", "hang");
    released = false; resource = new QObject;
    const auto before = ticks;
    VirtualDisplayCleanup::start(resource, app.applicationFilePath(), "timed-out-device", 7, [&] { released = true; });
    CHECK(wait([&] { return released; }));
    CHECK(!resource && ticks - before > 10);
    qunsetenv("RS4A_CLEANUP_TEST_MODE");

    QProcess host, relay;
    host.start(app.applicationFilePath(), {"--host"});
    relay.start(app.applicationFilePath(), {"--host"});
    CHECK(host.waitForStarted(2000) && relay.waitForStarted(2000));
    bool cleaned = false;
    StorageForwardCleanup::start(&host, &relay, app.applicationFilePath(), "old-device", "old-session", [&] { cleaned = true; });
    CHECK(!cleaned);
    CHECK(wait([&] { return cleaned; }));
    CHECK(host.state() == QProcess::NotRunning && relay.state() == QProcess::NotRunning);
    const auto commands = read(log);
    CHECK(commands.contains("-s old-device reverse --remove localabstract:old-session"));
    CHECK(commands.contains("-s old-device shell rm -f /data/local/tmp/old-session"));
    CHECK(!commands.contains("new-session"));

    cleaned = false;
    StorageForwardCleanup::start(nullptr, nullptr, directory.filePath("missing-adb"), "old-device", "missing-session", [&] { cleaned = true; });
    CHECK(wait([&] { return cleaned; }));
    auto* oldOwner = new QObject;
    QPointer<QProcess> adoptedHost = new QProcess(oldOwner);
    adoptedHost->start(app.applicationFilePath(), {"--host"});
    CHECK(adoptedHost->waitForStarted(2000));
    cleaned = false;
    StorageForwardCleanup::start(adoptedHost, nullptr, app.applicationFilePath(), "old-device", "orphan-session", [&] { cleaned = true; });
    delete oldOwner;
    CHECK(adoptedHost);
    CHECK(wait([&] { return cleaned; }));
    CHECK(!adoptedHost);

    QPointer<QProcess> cancelled = new QProcess;
    cancelled->start(app.applicationFilePath(), {"--host"});
    CHECK(cancelled->waitForStarted(2000));
    ProcessCleanup::stopAsync(cancelled);
    CHECK(wait([&] { return cancelled.isNull(); }));
    return 0;
}
