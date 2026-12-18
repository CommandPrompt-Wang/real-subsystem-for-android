// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SESSIONBUS_H
#define SESSIONBUS_H

#include <QHash>
#include <QObject>
#include <QSize>
#include <QStringList>

class ScrcpyConnection;
class ImeSuppressor;

/**
 * 全局“已连接”会话总线。
 *
 * 与 LogBus 同理：会话的**持有方**（HomePage）和**消费方**（MirrorPage 的屏幕控制）
 * 不在一棵对象树上，没法互相拿指针。用单例把两端解耦 —— HomePage attach 自己的
 * ScrcpyConnection，MirrorPage 只管订阅 / 发屏幕电源指令。
 *
 * ## 为什么屏幕控制必须走这里，而不是 MirrorSession
 *
 * “已连接”是 HomePage 建起来的那条 scrcpy 会话（含控制通道）。桌面“启动”另开
 * 一路 MirrorSession 是投屏窗口的事，跟屏幕电源无关 —— 把三个控件绑到桌面会话，
 * 等于没连上就不能熄屏，语义是错的。
 *
 * ## “保持物理屏幕熄灭”偏好也放这里
 *
 * 它要在**两处**生效：HomePage 起会话时写成 `power_on=false`，以及控制通道就绪后
 * 补发一次熄屏。偏好若只活在 MirrorPage 的开关上，HomePage 起会话时读不到。
 */
class SessionBus : public QObject
{
    Q_OBJECT

public:
    static SessionBus* instance();

    /// HomePage 把自己的连接挂上来；传 nullptr 等于 detach。
    /// 重复 attach 同一指针是空操作；换指针会先卸掉旧的信号。
    void attach(ScrcpyConnection* connection);

    ScrcpyConnection* connection() const { return m_connection; }

    /// 当前连接是否具备可用的控制通道（屏幕控制的总开关）。
    ///
    /// ⚠️ 比 deviceConnected() **更晚**就绪：服务端按 video → audio → control 的顺序
    /// 连过来，所以"已连接"之后还要再等控制 socket 接上。屏幕控制按钮等的是这一个。
    bool hasScreenControl() const;

    /// 设备是否已连接（HomePage 那条会话握手完成、正在收流）。
    ///
    /// 与 hasScreenControl() 的区别就是上面那条时间差：“启动投屏”要的是"设备连上了"，
    /// 它不需要控制通道。
    bool deviceConnected() const;

    /// 转发到当前连接的 setDisplayPower()。无连接 / 无通道时返回 false。
    ///
    /// 这是给“保持物理屏幕熄灭”那个**开关**用的：它管的是**物理面板**。
    /// 关（false）时会在服务端置上 keepDisplayPowerOff，从而让之后每次唤醒都只闪一下
    /// 面板、投屏却照常有画面；开（true）则清掉那个标志，面板恢复跟随逻辑态。
    /// 详见 scrcpyprotocol.h。
    bool setDisplayPower(bool on);

    /// “亮屏”—— 注入 KEYCODE_WAKEUP：设备醒过来，投屏画面恢复。
    ///
    /// 管的是**逻辑电源态**（投屏画面的亮灭）。物理面板是否跟着亮，取决于
    /// “保持物理屏幕熄灭”那个开关当前有没有把服务端的 keepDisplayPowerOff 置上。
    bool wakeDevice();

    /// “熄屏”—— 注入 KEYCODE_SLEEP：设备睡下去，投屏画面随之变黑。
    bool sleepDevice();

    /// 是否有一条**活动**会话（正在建立或已连上）。退出前用它决定要不要询问。
    bool hasActiveSession() const;

    /// 请求建立连接。
    ///
    /// “投屏”页的“启动”在未连接时走这条 —— 那页没有设备选择 UI，真正建会话的是
    /// HomePage（它持有设备下拉框和码率等参数）。HomePage 收到后照常走自己的连接流程。
    void requestConnect();

    /// 请求全局收尾（退出前）：各持有会话的页面据此停掉自己的会话。
    void requestShutdown();
    void notifyScrcpyDebugLogsChanged();
    void notifyForwardLocalImeChanged();
    void notifyKeymapPauseChanged();
    void notifySmallWindowCompatChanged();

    /// “保持物理屏幕熄灭”偏好 —— 它管的是**物理面板**。
    ///
    /// 读的时候：HomePage / MirrorSession 起会话用它决定 `power_on=`。
    /// 写的时候：若控制通道已就绪，立刻 `setDisplayPower(!on)` ——
    ///   开 → 面板立刻灭 + 服务端置上 keepDisplayPowerOff（之后唤醒只闪一下面板）；
    ///   关 → 清掉该标志，面板恢复跟随逻辑态一起亮灭。
    bool keepPhysScreenOff() const { return m_keepPhysScreenOff; }
    void setKeepPhysScreenOff(bool on);

    /// “使用更强的阻止策略”：有活动连接时禁用全部 Android 输入法，断开后恢复。
    void setDisableImeOnConnect(bool on);
    void setPreventSoftKeyboard(bool on);

    /// 最近一次 `adb devices -l` 扫到的设备序列号（由 HomePage 刷新时发布）。
    ///
    /// 设置页的“重启 adb 服务”确认框要列出将被中断的无线连接，读的就是这份缓存。
    /// 确认框**不**为了拿列表再跑一次 adb：既拖慢弹窗，也会在 server 没起来时把它
    /// 顺带拉起来 —— 那就成了"用户还没确认，adb 进程先被重启了"。
    QStringList adbSerials() const { return m_adbSerials; }
    void setAdbSerials(const QStringList& serials) { m_adbSerials = serials; }

    QStringList onlineAdbSerials() const { return m_onlineAdbSerials; }
    void setOnlineAdbSerials(const QStringList& serials);

    /// “连接到设备”页当前选中的设备序列号；空 = 没选中任何设备。
    ///
    /// 为什么放在总线上：选中的是 HomePage 的下拉框，但“投屏”页要拿它决定
    /// "这次扫描/启动该打给哪台设备"。两页不在同一棵对象树上，只能靠总线转一手。
    ///
    /// ⚠️ 它只是"用户选的那台"，不一定正在连接。取"实际该操作的设备"请用
    /// DeviceState::targetSerial()（活动会话优先）。
    QString selectedSerial() const { return m_selectedSerial; }
    QString selectedDeviceName() const { return m_selectedDeviceName; }

    /// 由 HomePage 在选中变化时发布。值没变不会发信号。
    void setSelectedSerial(const QString& serial, const QString& deviceName = {});

    /// 某台设备编码器实际支持的最大尺寸（服务端 codec_max 探针计算）。
    void setCodecMaxSize(const QString& serial, const QSize& size);
    QSize codecMaxSize(const QString& serial) const;

    /// 上报一次“设备断开”—— 全程序唯一的断开出口。
    ///
    /// 一次拔线会在 1~2 秒内从好几个地方被同时发现（主连接 socket 关闭、
    /// 应用扫描失败、图标导出失败），它们都走这里；同一序列号在
    /// kDeviceLostCooldownMs 内只生效一次，避免提示条互相顶掉、日志刷屏。
    ///
    /// 只负责“记一条日志 + 发信号”，**不**改连接状态：状态由连接的
    /// finished/stateChanged 自己维护，这里再改一遍会打架。
    void reportDeviceLost(const QString& serial, const QString& reason);

signals:
    /// 某台设备编码器最大尺寸探测完成（功能完整性用）。
    void codecMaxSizeChanged(const QString& serial);

    /// 挂上 / 卸下连接。
    void connectionChanged();

    /// 有人请求建立连接（见 requestConnect()）。
    void connectRequested();

    /// 有人请求收尾（见 requestShutdown()）。
    void shutdownRequested();
    void scrcpyDebugLogsChanged();
    void forwardLocalImeChanged();
    void keymapPauseChanged();
    void smallWindowCompatChanged();
    void inputRoutingChanged();

    /// “设备已连接”变化（含 attach 时若已就绪的那一次同步通知）。
    ///
    /// 给“启动投屏”用：没连上就不该允许启动 —— 否则启动会自己去 `adb devices`
    /// 挑一台设备另开会话，与用户以为的"已连接的那台"根本不是同一个东西。
    void deviceConnectedChanged(bool connected);

    /// 检测到设备断开（已去重）。目前由 MainWindow 接，弹一条黄色提示条。
    ///
    /// 与 deviceConnectedChanged(false) 的区别：那个只是"状态翻回去了"，
    /// 用户主动断开时也会发；这个只在**确认设备不在了**时才发。
    void deviceLost(const QString& serial, const QString& reason);

    /// “连接到设备”页的选中设备变化（含被清空 —— 那时 serial 是空串）。
    ///
    /// 给“投屏”页用：换设备/清空时要立刻作废旧列表并按新目标重扫。
    void selectedSerialChanged(const QString& serial);
    void onlineAdbSerialsChanged();

    /// 控制通道可用性变化（含 attach 时若已就绪的那一次同步通知）。
    void screenControlChanged(bool available);

    void keepPhysScreenOffChanged(bool on);

private:
    explicit SessionBus(QObject* parent = nullptr);

    void bindConnection(ScrcpyConnection* connection);
    void unbindConnection();

    /// 重新读一次“设备已连接”，翻转时才发 deviceConnectedChanged。
    void notifyDeviceConnected();

    /// 控制通道刚就绪时：若偏好是"保持熄灭"，补发一次熄屏。
    void applyKeepScreenOffIfNeeded();

    ScrcpyConnection* m_connection = nullptr;
    ImeSuppressor* m_imeSuppressor = nullptr;
    bool m_keepPhysScreenOff = false;

    /// 见 adbSerials()。只在 HomePage 刷新设备时更新。
    QStringList m_adbSerials;
    QStringList m_onlineAdbSerials;

    /// 上一次对外报出的“设备已连接”。只在真的翻转时发信号 ——
    /// stateChanged 在推 server / 建隧道 / 握手各阶段都会发，不去重就是一堆噪声。
    bool m_deviceConnected = false;

    /// 这一轮会话是否已经把“保持熄灭”压上去了。
    ///
    /// streamInfoChanged 每次 session 包都会发（旋转 / 改尺寸都会再来），没有这个标记
    /// 就会反复发熄屏。新会话开始时（state 回到 Pushing）重置。
    bool m_keepScreenOffApplied = false;

    /// deviceLost 的去重状态，见 reportDeviceLost()。
    QString m_lastLostSerial;
    qint64 m_lastLostAtMs{0};

    /// 见 selectedSerial()。
    QString m_selectedSerial;
    QString m_selectedDeviceName;
    QHash<QString, QSize> m_codecMaxSizes;
};

#endif // SESSIONBUS_H
