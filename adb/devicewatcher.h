#ifndef DEVICEWATCHER_H
#define DEVICEWATCHER_H

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>

class QTimer;
class AdbCommand;

/**
 * 设备树变化监听（仅 Windows）：USB 插拔时主动查一次设备状态。
 *
 * ## 为什么需要它
 *
 * 现在的断连检测是被动的：等 adb 报错文本、或等 scrcpy 的 socket 被对端关闭。
 * 设备被拔掉时 socket 可能挂很久才报错，用户会以为程序卡住。这里监听
 * WM_DEVICECHANGE / DBT_DEVNODES_CHANGED（系统广播，**用户态即可，不需要管理员**），
 * 防抖后 `adb -s <serial> get-state` 查一眼：
 *
 *   - `device`   → 健康，什么都不做；
 *   - offline / unknown / device not found → 1 秒后再确认一次，仍异常才
 *     SessionBus::reportDeviceLost（沿用现有去重与提示出口）。
 *
 * 只针对 USB：无线 adb 没有设备树事件，仍走原来的被动路径。
 */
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

    void scheduleCheck();
    void runCheck();
    void onStateFinished(bool ok, const QString& output, const QString& errorMessage);
    QString watchedSerial() const;
    void logDebug(const QString& line);

    QTimer* m_debounce{nullptr};
    QTimer* m_confirmTimer{nullptr};
    AdbCommand* m_adb{nullptr};
    QString m_pendingSerial;
    bool m_confirming = false;
    bool m_checkRunning = false;
    bool m_wasLost = false;
};

#endif // DEVICEWATCHER_H
