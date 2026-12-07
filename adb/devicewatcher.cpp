#include "devicewatcher.h"

#include "appconfig.h"
#include "devicestate.h"
#include "logbus.h"
#include "scrcpy/scrcpyconnection.h"
#include "sessionbus.h"
#include "utils.h"

#include <QApplication>
#include <QTimer>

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
#ifdef Q_OS_WIN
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
    if (qApp)
    {
        qApp->installNativeEventFilter(this);
    }
    logDebug(QStringLiteral("[D_DEVICE] 设备树监听已启动"));
#endif
}

void DeviceWatcher::stop()
{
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
                logDebug(QStringLiteral("[D_DEVICE] 设备树变化（USB 插拔）"));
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

    m_pendingSerial = serial;
    m_checkRunning = true;
    m_adb->start({QStringLiteral("-s"), serial, QStringLiteral("get-state")});
}

void DeviceWatcher::onStateFinished(bool ok, const QString& output, const QString& errorMessage)
{
    m_checkRunning = false;

    const QString serial = m_pendingSerial;
    const QString combined = output + QLatin1Char('\n') + errorMessage;
    const QString gone = DeviceState::deviceStateGoneReason(combined);

    logDebug(QStringLiteral("[D_DEVICE] %1 get-state ok=%2 out=[%3] err=[%4] -> %5")
                 .arg(serial,
                      ok ? QStringLiteral("1") : QStringLiteral("0"),
                      output.trimmed(), errorMessage.trimmed(),
                      gone.isEmpty() ? QStringLiteral("healthy") : gone));

    if (gone.isEmpty())
    {
        if (m_wasLost)
        {
            m_wasLost = false;
            logDebug(QStringLiteral("[D_DEVICE] %1 已恢复").arg(serial));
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
}

void DeviceWatcher::logDebug(const QString& line)
{
    if (!AppConfig::deviceDebugLog)
    {
        return;
    }
    LogBus::instance()->append(LogLevel::Info, line);
}
