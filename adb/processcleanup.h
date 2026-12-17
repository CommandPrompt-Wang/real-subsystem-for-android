// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef PROCESSCLEANUP_H
#define PROCESSCLEANUP_H

#include <QProcess>
#include <QCoreApplication>

namespace ProcessCleanup {

class AsyncReaper final : public QObject {
public:
    explicit AsyncReaper(QProcess* process) : QObject(QCoreApplication::instance()), m_process(process) {
        process->setParent(this);
        connect(process, &QProcess::finished, this, [this] { deleteLater(); });
        connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) deleteLater();
        });
        if (process->state() == QProcess::NotRunning) deleteLater(); else process->kill();
    }
    ~AsyncReaper() override {
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill(); m_process->waitForFinished(250);
        }
    }
private:
    QProcess* m_process;
};

inline void stopAsync(QProcess* process) { new AsyncReaper(process); }

inline void stop(QProcess& process, int timeoutMs = 1000)
{
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(timeoutMs);
    }
}

inline bool waitOrStop(QProcess& process, int timeoutMs)
{
    if (process.waitForFinished(timeoutMs)) {
        return true;
    }
    stop(process);
    return false;
}

} // namespace ProcessCleanup

#endif
