// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QProcess>
#include <QCoreApplication>
#include <QTimer>
#include <QPointer>
#include <functional>
#include "adb/processcleanup.h"

namespace AppLaunch {
enum class Backend { Shell, Root, Companion };
enum class Outcome { Started, PermissionDenied, Unavailable, Failed, Unknown };
struct Request {
    QString adb, serial, package, shortcutId;
    int user = -1, display = -1;
    QStringList intent; // Raw arguments; shell escaping belongs to this module.
    int windowingMode = 0; // 0 = platform default; 5 = WINDOWING_MODE_FREEFORM.
    bool allowRoot = false;
};
struct Result { Backend backend; Outcome outcome; QString detail; };
inline QString quote(QString value) { return "'" + value.replace("'", "'\\''") + "'"; }
inline QString command(const Request& request) {
    QStringList args{"app_process", "/", "com.genymobile.scrcpy.LaunchIntent",
        QString::number(request.display), QString::number(request.user)};
    if (request.windowingMode > 0) {
        args << QStringLiteral("--windowingMode") << QString::number(request.windowingMode);
    }
    args += request.intent;
    for (auto& arg : args) arg = quote(arg);
    return "CLASSPATH=/data/local/tmp/rs4a-launch.jar " + args.join(' ');
}
inline bool permissionDenied(const QString& text) {
    return text.contains("Permission Denial", Qt::CaseInsensitive)
        || text.contains("SecurityException", Qt::CaseInsensitive)
        || text.contains("Security exception", Qt::CaseInsensitive);
}
// Companion is reserved for an authenticated, capability-checked APK adapter.
inline Backend selectBackend(const Request& request, bool rootAvailable) {
    return request.allowRoot && !request.shortcutId.isEmpty() && rootAvailable
        ? Backend::Root : Backend::Shell;
}

class Job final : public QObject {
public:
    using Done = std::function<void(const Result&)>;
    using CompanionExecutor = std::function<void(const Request&, Done)>;
    static void start(Request request, QObject* owner, Done done, CompanionExecutor companion = {}, Backend initial = Backend::Shell) {
        auto* job = new Job(std::move(request), owner, std::move(done));
        job->m_companion = std::move(companion);
        if (job->m_request.serial.isEmpty() || job->m_request.display < 0 || job->m_request.intent.isEmpty()) {
            job->finish(Outcome::Failed, QCoreApplication::translate("rs4a", "启动请求缺少设备、显示器或 Intent。"));
            return;
        }
        if (initial == Backend::Root) job->startRoot();
        else job->run(command(job->m_request));
    }
    ~Job() override {
        if (m_process->state() != QProcess::NotRunning) {
            m_process->disconnect(this);
            ProcessCleanup::stopAsync(m_process);
        }
    }
private:
    Job(Request request, QObject* owner, Done done)
        : QObject(owner), m_request(std::move(request)), m_done(std::move(done)),
          m_process(new QProcess(this)), m_timer(this) {
        m_process->setProcessChannelMode(QProcess::MergedChannels);
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, [this] {
            finish(m_probing ? Outcome::Unavailable : Outcome::Unknown,
                   QCoreApplication::translate("rs4a", "启动操作超时，未自动重复执行。"));
        });
        connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) finish(Outcome::Unavailable, m_process->errorString());
        });
        connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            if (m_finished) return;
            m_timer.stop();
            const QString output = QString::fromUtf8(m_process->readAll()).trimmed();
            if (m_probing) {
                m_probing = false;
                if (status != QProcess::NormalExit || code != 0 || output != "0") {
                    finish(Outcome::Unavailable, QCoreApplication::translate("rs4a", "Root 未授权或不可用：") + output); return;
                }
                m_backend = selectBackend(m_request, true);
                run("su -c " + quote(command(m_request))); return;
            }
            if (permissionDenied(output)) {
                if (m_backend == Backend::Shell && !m_request.shortcutId.isEmpty()) {
                    tryCompanion(); return;
                }
                finish(Outcome::PermissionDenied, output); return;
            }
            const bool error = output.contains("Error:", Qt::CaseInsensitive)
                || output.contains("Exception", Qt::CaseInsensitive);
            finish(status == QProcess::NormalExit && code == 0 && !error ? Outcome::Started : Outcome::Failed, output);
        });
    }
    void startRoot() {
        if (!m_request.allowRoot || m_request.shortcutId.isEmpty()) {
            finish(Outcome::PermissionDenied, QCoreApplication::translate("rs4a", "快捷方式启动权限不足；APK 不可用，Root 启动未启用。")); return;
        }
        m_backend = Backend::Root; m_probing = true;
        run("su -c 'id -u'");
    }
    void tryCompanion() {
        if (!m_companion) { startRoot(); return; }
        m_backend = Backend::Companion;
        m_timer.start(30000);
        QPointer<Job> self(this);
        m_companion(m_request, [self](const Result& result) {
            if (!self || self->m_finished) return;
            self->m_timer.stop();
            if (result.outcome == Outcome::Unavailable || result.outcome == Outcome::PermissionDenied)
                self->startRoot();
            else self->finish(result.outcome, result.detail);
        });
    }
    void run(const QString& shell) {
        m_timer.start(30000);
        m_process->start(m_request.adb, {"-s", m_request.serial, "shell", shell});
    }
    void finish(Outcome outcome, const QString& detail) {
        if (m_finished) return;
        m_finished = true; m_timer.stop();
        // Cancellation/owner destruction also stops the old process asynchronously.
        auto done = std::move(m_done);
        deleteLater();
        if (done) done({m_backend, outcome, detail});
    }
    Request m_request;
    Done m_done;
    CompanionExecutor m_companion;
    Backend m_backend = Backend::Shell;
    bool m_probing = false, m_finished = false;
    QProcess* m_process;
    QTimer m_timer;
};
}
