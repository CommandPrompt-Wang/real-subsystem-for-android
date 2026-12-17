// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QThread>
#include <QJsonObject>
#include "appconfig.h"

class PcDiskSession final : public QThread
{
    Q_OBJECT
public:
    enum class Action { Mount, Reset, ForceCleanup };
    PcDiskSession(QString adb, QString serial, QJsonObject nodes, bool writable, QObject* parent,
                  Action action = Action::Mount,
                  AppConfig::PcDiskCleanup cleanup = AppConfig::PcDiskCleanup::Off);
    ~PcDiskSession() override;
    const QString serial;
    const QJsonObject nodes;
    const bool writable;
    const Action action;
    const AppConfig::PcDiskCleanup cleanupMode;
    QString failure() const { return m_failure; } // Read after finished().

signals:
    void mounted(const QString& uuid);

private:
    void run() override;
    const QString m_adb;
    QString m_failure;
};
