// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "imesuppressor.h"

#include "appconfig.h"
#include "logbus.h"
#include "utils.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

constexpr int kSyncAdbTimeoutMs = 5000;

QStringList parseEnabledImeList(const QString& output)
{
    QStringList enabled;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString& raw : lines)
    {
        const QString line = raw.trimmed();
        if (!line.isEmpty() && line.contains(QLatin1Char('/')))
        {
            enabled.append(line);
        }
    }
    return enabled;
}

QString parseDefaultIme(const QString& output)
{
    const QString value = output.trimmed();
    return value == QLatin1String("null") ? QString() : value;
}

} // namespace

ImeSuppressor::ImeSuppressor(QObject* parent)
    : QObject(parent)
    , m_command(new AdbCommand(this))
{
    connect(m_command, &AdbCommand::finished, this, &ImeSuppressor::onCommandFinished);
    loadSnapshot();
}

ImeSuppressor::~ImeSuppressor()
{
    restoreNowBlocking();
}

void ImeSuppressor::setEnabled(bool enabled)
{
    m_enabled = enabled;
    pump();
}

void ImeSuppressor::setConnectedSerial(const QString& serial)
{
    m_serial = serial.trimmed();
    pump();
}

void ImeSuppressor::pump()
{
    if (m_busy)
    {
        return;
    }
    const bool wantDisabled = m_enabled && !m_serial.isEmpty();
    if (m_snapshotValid)
    {
        if (wantDisabled && m_serial == m_snapshotSerial)
        {
            if (!m_disableApplied)
            {
                startDisable();
            }
            return;
        }
        startRestore();
        return;
    }
    if (wantDisabled)
    {
        startSnapshot();
    }
}

void ImeSuppressor::startSnapshot()
{
    const QString serial = m_serial;
    startCommand(shellArgs(serial, {QStringLiteral("ime"), QStringLiteral("list"), QStringLiteral("-s")}),
                 [this, serial](bool ok, const QString& output, const QString& error) {
                     if (!ok)
                     {
                         appendLog(true, QCoreApplication::translate(
                                             "rs4a", "读取 Android 输入法列表失败：%1").arg(error));
                         return;
                     }
                     const QStringList enabled = parseEnabledImeList(output);
                     startCommand(shellArgs(serial, {QStringLiteral("settings"), QStringLiteral("get"),
                                                     QStringLiteral("secure"), QStringLiteral("default_input_method")}),
                                  [this, serial, enabled](bool ok, const QString& output, const QString& error) {
                                      if (!ok)
                                      {
                                          appendLog(true, QCoreApplication::translate(
                                                              "rs4a", "读取 Android 默认输入法失败：%1").arg(error));
                                          return;
                                      }
                                      m_snapshotSerial = serial;
                                      m_originalEnabled = enabled;
                                      m_originalDefault = parseDefaultIme(output);
                                      m_disableApplied = false;
                                      m_snapshotValid = true;
                                      saveSnapshot();
                                      pump();
                                  });
                 });
}

void ImeSuppressor::startDisable()
{
    m_workIndex = 0;
    m_workFailed = false;
    disableNext();
}

void ImeSuppressor::disableNext()
{
    if (m_workIndex >= m_originalEnabled.size())
    {
        m_disableApplied = true;
        if (m_workFailed)
        {
            appendLog(true, QCoreApplication::translate(
                                "rs4a", "部分 Android 输入法禁用失败，更强的阻止策略可能不完整"));
        }
        else
        {
            appendLog(false, QCoreApplication::translate(
                                 "rs4a", "已禁用全部 Android 输入法（更强的阻止策略）"));
        }
        pump();
        return;
    }
    const QString ime = m_originalEnabled.at(m_workIndex++);
    startCommand(shellArgs(m_snapshotSerial, {QStringLiteral("ime"), QStringLiteral("disable"), ime}),
                 [this, ime](bool ok, const QString&, const QString& error) {
                     if (!ok)
                     {
                         m_workFailed = true;
                         appendLog(true, QCoreApplication::translate(
                                             "rs4a", "禁用输入法失败（%1）：%2").arg(ime, error));
                     }
                     disableNext();
                 });
}

void ImeSuppressor::startRestore()
{
    m_workIndex = 0;
    m_workFailed = false;
    enableNext();
}

void ImeSuppressor::enableNext()
{
    if (m_workIndex < m_originalEnabled.size())
    {
        const QString ime = m_originalEnabled.at(m_workIndex++);
        startCommand(shellArgs(m_snapshotSerial, {QStringLiteral("ime"), QStringLiteral("enable"), ime}),
                     [this, ime](bool ok, const QString&, const QString& error) {
                         if (!ok)
                         {
                             m_workFailed = true;
                             appendLog(true, QCoreApplication::translate(
                                                 "rs4a", "恢复输入法失败（%1）：%2").arg(ime, error));
                         }
                         enableNext();
                     });
        return;
    }
    if (!m_workFailed && !m_originalDefault.isEmpty())
    {
        startCommand(shellArgs(m_snapshotSerial, {QStringLiteral("ime"), QStringLiteral("set"),
                                                  m_originalDefault}),
                     [this](bool ok, const QString&, const QString& error) {
                         if (!ok)
                         {
                             m_workFailed = true;
                             appendLog(true, QCoreApplication::translate(
                                                 "rs4a", "恢复默认输入法失败：%1").arg(error));
                         }
                         finishRestore(!m_workFailed);
                     });
        return;
    }
    finishRestore(!m_workFailed);
}

void ImeSuppressor::finishRestore(bool ok)
{
    if (ok)
    {
        clearSnapshot();
        appendLog(false, QCoreApplication::translate("rs4a", "已恢复 Android 输入法配置"));
        pump();
        return;
    }
    const bool wantDisabled = m_enabled && m_serial == m_snapshotSerial && !m_serial.isEmpty();
    if (wantDisabled)
    {
        m_disableApplied = true;
    }
}

void ImeSuppressor::startCommand(const QStringList& args,
                                 std::function<void(bool, const QString&, const QString&)> done)
{
    m_busy = true;
    m_commandDone = std::move(done);
    m_command->start(args);
}

void ImeSuppressor::onCommandFinished(bool ok, const QString& output, const QString& error)
{
    auto done = std::move(m_commandDone);
    m_commandDone = nullptr;
    m_busy = false;
    if (done)
    {
        done(ok, output, error);
    }
}

void ImeSuppressor::clearSnapshot()
{
    m_snapshotValid = false;
    m_snapshotSerial.clear();
    m_originalEnabled.clear();
    m_originalDefault.clear();
    m_disableApplied = false;
    QFile::remove(backupPath());
}

void ImeSuppressor::saveSnapshot() const
{
    if (!m_snapshotValid)
    {
        return;
    }
    const QString path = backupPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return;
    }
    QJsonArray enabled;
    for (const QString& ime : m_originalEnabled)
    {
        enabled.append(ime);
    }
    const QJsonObject root{
        {QStringLiteral("serial"), m_snapshotSerial},
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("default"), m_originalDefault}
    };
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.commit();
}

bool ImeSuppressor::loadSnapshot()
{
    QFile file(backupPath());
    if (!file.open(QIODevice::ReadOnly))
    {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
    {
        QFile::remove(backupPath());
        return false;
    }
    const QJsonObject root = doc.object();
    const QString serial = root.value(QStringLiteral("serial")).toString().trimmed();
    if (serial.isEmpty())
    {
        QFile::remove(backupPath());
        return false;
    }
    m_snapshotSerial = serial;
    m_originalDefault = parseDefaultIme(root.value(QStringLiteral("default")).toString());
    m_originalEnabled.clear();
    for (const QJsonValue& value : root.value(QStringLiteral("enabled")).toArray())
    {
        const QString ime = value.toString().trimmed();
        if (!ime.isEmpty() && ime.contains(QLatin1Char('/')))
        {
            m_originalEnabled.append(ime);
        }
    }
    m_snapshotValid = true;
    m_disableApplied = false;
    return true;
}

void ImeSuppressor::restoreNowBlocking()
{
    if (!m_snapshotValid)
    {
        return;
    }
    if (m_command)
    {
        m_command->cancel();
    }
    m_commandDone = nullptr;
    m_busy = false;

    auto runSync = [](const QStringList& args) -> bool {
        QProcess process;
        process.start(AppConfig::adbPath, args);
        if (!process.waitForStarted(kSyncAdbTimeoutMs))
        {
            return false;
        }
        return process.waitForFinished(kSyncAdbTimeoutMs) && process.exitCode() == 0;
    };

    bool ok = true;
    for (const QString& ime : m_originalEnabled)
    {
        ok = runSync(shellArgs(m_snapshotSerial, {QStringLiteral("ime"), QStringLiteral("enable"), ime}))
             && ok;
    }
    if (!m_originalDefault.isEmpty())
    {
        ok = runSync(shellArgs(m_snapshotSerial, {QStringLiteral("ime"), QStringLiteral("set"),
                                                  m_originalDefault}))
             && ok;
    }
    if (ok)
    {
        clearSnapshot();
    }
}

QStringList ImeSuppressor::shellArgs(const QString& serial, const QStringList& command)
{
    QStringList args{QStringLiteral("-s"), serial, QStringLiteral("shell")};
    for (const QString& part : command)
    {
        args.append(Utils::shellQuote(part));
    }
    return args;
}

QString ImeSuppressor::backupPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
        .filePath(QStringLiteral("ime-disabled-backup.json"));
}

void ImeSuppressor::appendLog(bool warning, const QString& text)
{
    LogBus::instance()->append(warning ? LogLevel::Warn : LogLevel::Info, text);
}
