// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QCoreApplication>
#include <QProcess>
#include <QTimer>
#include <QRegularExpression>
#include <functional>

// Retain the old connection/display until its task cleanup has completed.
class VirtualDisplayCleanup final : public QObject {
public:
    static void start(QObject* resource, const QString& adb, const QString& serial, int display,
                      std::function<void()> release) {
        auto* job = new VirtualDisplayCleanup(resource, adb, serial, display, std::move(release));
        job->run({"shell", "am", "stack", "list"});
    }
    ~VirtualDisplayCleanup() override {
        if (m_process.state() != QProcess::NotRunning) {
            m_process.kill(); m_process.waitForFinished(250);
        }
        if (!m_done && m_release) m_release();
    }
private:
    VirtualDisplayCleanup(QObject* resource, const QString& adb, const QString& serial, int display, std::function<void()> release)
        : QObject(QCoreApplication::instance()), m_release(std::move(release)), m_adb(adb),
          m_serial(serial), m_display(display), m_process(this), m_timeout(this) {
        resource->setParent(this);
        m_timeout.setSingleShot(true);
        connect(&m_timeout, &QTimer::timeout, this, [this] {
            m_expired = true;
            if (m_process.state() != QProcess::NotRunning) m_process.kill(); else finish();
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) finish();
        });
        connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            if (m_done) return;
            if (m_expired) { finish(); return; }
            if (m_listing) {
                m_listing = false;
                if (code != 0 || status != QProcess::NormalExit) { finish(); return; }
                const QRegularExpression pattern(QStringLiteral("(?:RootTask|Stack) id=(\\d+).*displayId=(\\d+)"));
                auto matches = pattern.globalMatch(QString::fromUtf8(m_process.readAllStandardOutput()));
                while (matches.hasNext()) {
                    const auto match = matches.next();
                    if (match.captured(2).toInt() == m_display) m_tasks.append(match.captured(1));
                }
            }
            if (m_tasks.isEmpty()) { finish(); return; }
            run({"shell", "am", "stack", "remove", m_tasks.takeFirst()});
        });
        m_timeout.start(3000);
    }
    void run(const QStringList& arguments) {
        m_process.start(m_adb, QStringList{"-s", m_serial} + arguments);
    }
    void finish() {
        if (m_done) return;
        m_done = true;
        m_timeout.stop();
        if (m_release) m_release();
        deleteLater();
    }
    std::function<void()> m_release;
    QString m_adb, m_serial;
    int m_display;
    QProcess m_process;
    QTimer m_timeout;
    QStringList m_tasks;
    bool m_listing = true, m_expired = false, m_done = false;
};
