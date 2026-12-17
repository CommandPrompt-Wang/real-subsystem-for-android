// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <functional>

// Session values are snapshots. Callers keep starts disabled until completion.
class StorageForwardCleanup final : public QObject {
public:
    static void start(QProcess* host, QProcess* relay, const QString& adb,
                      const QString& serial, const QString& name, std::function<void()> completed) {
        auto* job = new StorageForwardCleanup(host, relay, adb, serial, name, std::move(completed));
        job->advance();
    }
    ~StorageForwardCleanup() override {
        // Fallback only for application destruction, when no event loop remains.
        for (auto* process : {m_host.data(), m_relay.data(), &m_command}) {
            if (process && process->parent() == this && process->state() != QProcess::NotRunning) {
                process->kill(); process->waitForFinished(250);
            }
        }
    }
private:
    StorageForwardCleanup(QProcess* host, QProcess* relay, const QString& adb, const QString& serial,
                          const QString& name, std::function<void()> completed)
        : QObject(QCoreApplication::instance()), m_host(host), m_relay(relay), m_adb(adb), m_serial(serial),
          m_name(name), m_completed(std::move(completed)), m_command(this), m_poll(this) {
        if (host && host->parent()) { m_hostParent = host->parent(); host->setParent(this); }
        if (relay && relay->parent()) { m_relayParent = relay->parent(); relay->setParent(this); }
        m_poll.setInterval(10);
        connect(&m_poll, &QTimer::timeout, this, [this] { advance(); });
        connect(&m_command, &QProcess::finished, this, [this] { commandFinished(); });
        connect(&m_command, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) commandFinished();
        });
        m_poll.start();
    }
    void commandFinished() {
        if (m_done || !m_issued || m_phase < 2) return;
        ++m_phase;
        m_issued = false;
        advance();
    }
    void advance() {
        if (m_done) return;
        if (m_phase < 2) {
            auto process = m_phase == 0 ? m_host : m_relay;
            if (!process || process->state() == QProcess::NotRunning) {
                ++m_phase; m_issued = false; advance(); return;
            }
            if (!m_issued) {
                m_issued = true; m_elapsed.start(); process->closeWriteChannel();
            }
            if (m_elapsed.elapsed() >= (m_phase == 0 ? 500 : 400)) process->kill();
            return;
        }
        if (m_phase >= 4) {
            m_done = true; m_poll.stop();
            if (m_host && m_hostParent) m_host->setParent(m_hostParent);
            if (m_relay && m_relayParent) m_relay->setParent(m_relayParent);
            if (m_completed) m_completed();
            deleteLater(); return;
        }
        if (!m_issued) {
            m_issued = true; m_elapsed.start();
            const QStringList action = m_phase == 2
                ? QStringList{"reverse", "--remove", "localabstract:" + m_name}
                : QStringList{"shell", "rm", "-f", "/data/local/tmp/" + m_name};
            m_command.start(m_adb, QStringList{"-s", m_serial} + action);
        } else if (m_elapsed.elapsed() >= 600 && m_command.state() != QProcess::NotRunning) {
            m_command.kill();
        }
    }
    QPointer<QProcess> m_host, m_relay;
    QPointer<QObject> m_hostParent, m_relayParent;
    QString m_adb, m_serial, m_name;
    std::function<void()> m_completed;
    QProcess m_command;
    QTimer m_poll;
    QElapsedTimer m_elapsed;
    int m_phase = 0;
    bool m_issued = false, m_done = false;
};
