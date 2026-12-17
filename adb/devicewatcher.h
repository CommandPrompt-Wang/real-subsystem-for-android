// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef DEVICEWATCHER_H
#define DEVICEWATCHER_H

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QHash>
#include <QString>

class QTimer;
class AdbCommand;
class AdbService;

/// ADB 设备状态订阅。Windows 的 USB 通知与 get-state 保留为兼容路径。
class DeviceWatcher : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    static DeviceWatcher* instance();

    void start();
    void stop();

signals:
    /// 树变化且检查完成（健康/恢复/无目标设备时发），供设备列表刷新。
    void devicesChanged();

private:
    explicit DeviceWatcher(QObject* parent = nullptr);
    ~DeviceWatcher() override;

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

    void startTracking();
    void onSnapshot(const QByteArray& snapshot);
    void scheduleCheck();
    void runCheck();
    void onStateFinished(bool ok, const QString& output, const QString& errorMessage);
    QString watchedSerial() const;
    void logDebug(const QString& line);

    QTimer* m_debounce{nullptr};
    QTimer* m_confirmTimer{nullptr};
    AdbCommand* m_adb{nullptr};
    AdbService* m_tracking{nullptr};
    QHash<QString, QString> m_states;
    bool m_running = false;
    bool m_hasSnapshot = false;
    QString m_pendingSerial;
    bool m_confirming = false;
    bool m_checkRunning = false;
    bool m_wasLost = false;
};

#endif // DEVICEWATCHER_H
