// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "devicewatcher.h"
#include <QCoreApplication>
#include "adbservice.h"

#include "appconfig.h"
#include "devicestate.h"
#include "logbus.h"
#include "scrcpy/scrcpyconnection.h"
#include "sessionbus.h"
#include "utils.h"

#include <QApplication>
#include <QTimer>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dbt.h>
#endif

DeviceWatcher* DeviceWatcher::instance()
{
    static DeviceWatcher watcher;
    return &watcher;
}

DeviceWatcher::DeviceWatcher(QObject* parent)
    : QObject(parent)
{
}

DeviceWatcher::~DeviceWatcher()
{
    stop();
}

void DeviceWatcher::start()
{
    if (m_running) return;
    m_running = true;
    if (!m_debounce)
    {
        m_debounce = new QTimer(this);
        m_debounce->setSingleShot(true);
        m_debounce->setInterval(400);
        connect(m_debounce, &QTimer::timeout, this, &DeviceWatcher::runCheck);
    }
    if (!m_confirmTimer)
    {
        m_confirmTimer = new QTimer(this);
        m_confirmTimer->setSingleShot(true);
        m_confirmTimer->setInterval(1000);
        connect(m_confirmTimer, &QTimer::timeout, this, [this]() {
            m_confirming = true;
            runCheck();
        });
    }
    if (!m_adb)
    {
        m_adb = new AdbCommand(this);
        connect(m_adb, &AdbCommand::finished, this, &DeviceWatcher::onStateFinished);
    }
#ifdef Q_OS_WIN
    if (qApp)
    {
        qApp->installNativeEventFilter(this);
    }
    logDebug(QCoreApplication::translate("rs4a", "[D_DEVICE] USB 通知兼容监听已启动"));
#endif
    startTracking();
}

void DeviceWatcher::stop()
{
    m_running = false;
    m_hasSnapshot = false;
    m_states.clear();
    delete m_tracking;
    m_tracking = nullptr;
#ifdef Q_OS_WIN
    if (qApp)
    {
        qApp->removeNativeEventFilter(this);
    }
#endif
    if (m_debounce)
    {
        m_debounce->stop();
    }
    if (m_confirmTimer)
    {
        m_confirmTimer->stop();
    }
    if (m_adb)
    {
        m_adb->cancel();
    }
    m_checkRunning = false;
    m_confirming = false;
    m_wasLost = false;
}

void DeviceWatcher::startTracking()
{
    if (!m_running || m_tracking || !AdbService::localServerPort()) return;
    m_tracking = new AdbService({QStringLiteral("host:track-devices")}, AdbService::Reply::DeviceSnapshots,
        [this](QByteArray payload) { onSnapshot(payload); },
        [this](QString error, bool) {
            m_tracking = nullptr;
            m_hasSnapshot = false;
            m_confirming = false;
            m_confirmTimer->stop();
            logDebug(QCoreApplication::translate("rs4a", "[D_DEVICE] ADB 设备订阅中断：%1").arg(error));
            if (m_running) QTimer::singleShot(2000, this, &DeviceWatcher::startTracking);
        }, this);
}

void DeviceWatcher::onSnapshot(const QByteArray& snapshot)
{
    QHash<QString, QString> states;
    for (const auto& line : snapshot.split('\n')) {
        const auto tab = line.indexOf('\t');
        if (tab <= 0) continue;
        states.insert(QString::fromUtf8(line.left(tab)), QString::fromUtf8(line.mid(tab + 1)).trimmed());
    }
    if (m_hasSnapshot && states == m_states) return;
    m_states = std::move(states);
    m_hasSnapshot = true;
    if (m_checkRunning) {
        m_adb->cancel();
        m_checkRunning = false;
    }
    scheduleCheck();
}

bool DeviceWatcher::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result)
{
    Q_UNUSED(result);
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG")
    {
        auto* msg = static_cast<MSG*>(message);
        if (msg && msg->message == WM_DEVICECHANGE)
        {
            logDebug(QStringLiteral("[D_DEVICE] WM_DEVICECHANGE wParam=0x%1")
                         .arg(static_cast<qulonglong>(msg->wParam), 0, 16));
            if (msg->wParam == DBT_DEVNODES_CHANGED)
            {
                logDebug(QCoreApplication::translate("rs4a", "[D_DEVICE] 设备树变化（USB 插拔）"));
                scheduleCheck();
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
#endif
    return false;
}

void DeviceWatcher::scheduleCheck()
{
    if (m_debounce)
    {
        m_debounce->start();
    }
}

QString DeviceWatcher::watchedSerial() const
{
    ScrcpyConnection* conn = SessionBus::instance()->connection();
    const QString active = (conn && conn->isActive()) ? conn->serial() : QString();
    return DeviceState::targetSerial(active, SessionBus::instance()->selectedSerial());
}

void DeviceWatcher::runCheck()
{
    if (!m_adb)
    {
        return;
    }
    if (m_checkRunning)
    {
        // 上一次还没回来：等它结束再由 debounce 触发下一轮。
        scheduleCheck();
        return;
    }

    const QString serial = watchedSerial();
    if (serial.isEmpty())
    {
        emit devicesChanged();
        return;
    }

    if (m_confirming && m_pendingSerial != serial) m_confirming = false;
    m_pendingSerial = serial;
    if (m_hasSnapshot) {
        const auto state = m_states.value(serial);
        onStateFinished(state == "device", state, state.isEmpty() ? QStringLiteral("device not found") : QString());
        return;
    }
    m_checkRunning = true;
    m_adb->start({QStringLiteral("-s"), serial, QStringLiteral("get-state")});
}

void DeviceWatcher::onStateFinished(bool ok, const QString& output, const QString& errorMessage)
{
    m_checkRunning = false;

    const QString serial = m_pendingSerial;
    const QString combined = output + QLatin1Char('\n') + errorMessage;
    const QString gone = DeviceState::deviceStateGoneReason(combined);
    const bool healthy = ok && output.trimmed() == QStringLiteral("device");
    QString status = gone;
    if (gone.isEmpty())
        status = healthy ? QStringLiteral("healthy") : Utils::adbDaemonUnavailable(combined)
            ? QCoreApplication::translate("rs4a", "本机 ADB 服务不可用") : QCoreApplication::translate("rs4a", "未确认设备就绪");

    logDebug(QStringLiteral("[D_DEVICE] %1 get-state ok=%2 out=[%3] err=[%4] -> %5")
                 .arg(serial,
                      ok ? QStringLiteral("1") : QStringLiteral("0"),
                      output.trimmed(), errorMessage.trimmed(),
                      status));

    if (gone.isEmpty())
    {
        m_confirmTimer->stop();
        if (healthy && m_wasLost)
        {
            m_wasLost = false;
            logDebug(QCoreApplication::translate("rs4a", "[D_DEVICE] %1 已恢复").arg(serial));
        }
        m_confirming = false;
        emit devicesChanged();
        return;
    }

    if (!m_confirming)
    {
        // 第一次看到异常：等 1 秒再确认，避免把"USB 正在重新枚举"当成断开。
        m_confirming = true;
        if (m_confirmTimer)
        {
            m_confirmTimer->start();
        }
        return;
    }

    m_confirming = false;
    m_wasLost = true;
    SessionBus::instance()->reportDeviceLost(serial, gone);
    emit devicesChanged();
}

void DeviceWatcher::logDebug(const QString& line)
{
    if (!AppConfig::deviceDebugLog)
    {
        return;
    }
    LogBus::instance()->append(LogLevel::Info, line);
}
