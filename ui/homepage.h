// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef HOMEPAGE_H
#define HOMEPAGE_H

#include <QFont>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QVector>

#include "ElaScrollPage.h"
#include "widgets/drawerrow.h"
#include "devicecaps.h"
#include "mdnsdiscovery.h"
#include "scrcpy/scrcpyconnection.h"
#include "utils.h"

class QWidget;
class QVBoxLayout;
class ElaText;
class QHBoxLayout;
class ElaTeachingTip;
class QPushButton;
class ElaDrawerArea;
class ElaLineEdit;
class ElaCheckBox;
class ElaToggleSwitch;
class SndcpySession;
class MdnsBrowser;
class MdnsDeviceRow;
class AdbDeviceRow;
class QTimer;
class QProcess;
class PcDiskSession;
class OpenShellLauncher;
class QShowEvent;
class QHideEvent;
class NotificationWatcher;

namespace Ui {
class HomePageContent;
}

/**
 * “连接到设备”页。
 *
 * 结构约定（与 ElaWidgetTools 官方示例一致，务必遵守）：
 *   ElaScrollPage 在构造函数里已经给自己装了 QVBoxLayout
 *   （面包屑 + 中央堆栈）。所以 .ui 的根必须是**普通 QWidget**，
 *   交给 setupUi() 后再经 addCentralWidget() 挂进 ElaScrollPage。
 *   直接把 this 交给 setupUi() 会多套一层 layout，内容被压成一条。
 *
 * 页面标题走 centralWidget->windowTitle()，所以 .ui 根节点要设 windowTitle。
 *
 * 本页只负责设备选择与添加设备；连接过程日志走 LogBus 单例，
 * 展示在独立的 LogPage 导航页。
 */
class HomePage : public ElaScrollPage
{
    Q_OBJECT

public:
    explicit HomePage(QWidget *parent = nullptr);
    ~HomePage() override;

    /// 外部（设备树监听）请求刷新设备列表：内部走 onRefreshClicked 的防重入逻辑。
    void refreshDeviceList();
    void setFilesystemMountButton(const QString& label, bool enabled, const QString& mountedSerial);
    void syncFilesystemPreferences();
    void stopPcDiskForNodeChanges();
    void stopPcSmbForCredentialChanges();
    /// 打开"自动挂载电脑磁盘"的闸门。
    ///
    /// 启动顺序是 应用列表&图标 → 手机磁盘 → 电脑磁盘：这两步都由主窗口串联，
    /// 轮到电脑磁盘时才把闸门打开，避免三件重活同时抢 adb。
    void allowAutoStorage();
    NotificationWatcher* notificationWatcher() const { return m_notifications; }

signals:
    /// “功能完整性”里点了“设置”链接：请求主窗口跳到设置页。
    void openSettingsRequested();
    void filesystemMountRequested();
    void filesystemPreferencesChanged();

protected:
    /// 页面显示/隐藏：mDNS 浏览只在“抽屉展开 + 页面可见”时运行。
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    NotificationWatcher* m_notifications=nullptr;

private slots:
    /// “添加设备”卡片里的“添加”按钮 —— 走 adb connect 建无线调试连接。
    ///
    /// ⚠️ 名字带 on_ 前缀是照 Qt 的自动连接约定起的，但**自动连接在这里不生效**：
    /// connectSlotsByName() 是 setupUi(m_content) 调在 m_content 上的，它只在
    /// m_content 自己的元对象里找槽，而槽在 HomePage 上（见 initConnections() 里的显式 connect）。
    /// 名字保留是为了和 Ela/Designer 的画风一致。
    void on_btConnectRemote_clicked();
    void onPairRemoteClicked();
    void onPairFinished(bool ok, const QString& output, const QString& errorMessage);

    /// 地址框里按回车 = 点“连接”。
    void on_lineRemote_returnPressed();

private:
    void initRefreshButton();
    void initButtonColors();
    void initStatus();
    void initConnections();

    /// adb 守护进程无响应时问用户是否重启（一次卡死只问一次；成功后重置）。
    void maybePromptAdbRestart(const QString& errorMessage);

    /// 结束所有 adb 进程并重新 start-server；完成后自动刷新设备列表。
    void restartAdbServer();

    /// “功能完整性”抽屉：设备能力实测（见 devicecaps.h）。
    void initCapabilityDrawer();
    void initPcStorageDrawer();
    void updatePcStorageDrawer();
    /// 模拟磁盘挂载迟迟未就绪时探测一次：锁屏 / 其他原因，并顺带认领 /storage 下的卷路径。
    void probePcDiskWaitState();
    /// 卸载（清理）迟迟没结束时探测一次：息屏/未解锁时右下角提醒等待解锁。
    void probePcDiskStopState();
    void stopPcStorageForward();
    void startPcStorageForward();
    /// “强制清理残留卷”的实际执行体（按钮与失败提示共用，不再弹确认框）。
    bool startPcDiskForceCleanup();
    /// 失败原因是残留卷时提示用户检查并强制清理；返回 true 表示已经提示过。
    bool promptPcDiskForceCleanup(const QString& error);
    void mountPcDirectory(bool automatic = false);
    /// 停止模拟磁盘前先处理关联的映射 Shell。
    void requestStopPcDisk();
    void maybeAutoStartPcStorage();    void scheduleCapabilityProbe(const QString& serial);
    void onCapabilityProbeFinished(bool ok, const QString& output, const QString& errorMessage);
    void applyCapabilityInfo(const DeviceCaps::Info& info);
    void refreshCapabilityColors();

    /// 条目下方的小字说明：12px + 灰色，与设置页一致。
    /// 颜色是写死的样式表（不跟主题自动变），所以登记下来由 refreshDetailColors() 重刷。
    ElaText* detailText(const QString& text, QWidget* parent);
    void refreshDetailColors();

    /// 抽屉里的一行（见 widgets/drawerrow.h）。说明那行一律预留，各行基线才对得上。
    DrawerRow::Row addDrawerRow(ElaDrawerArea* drawer, const QString& title,
                                const QString& description = QString());

    /// “使用无线连接”抽屉：系统 DNS-SD 发现 + 行内配对/连接。
    void initMdnsDrawer();
    void startMdnsBrowser();
    void stopMdnsBrowser();
    void restartMdnsBrowser();
    void updateMdnsLifecycle();
    void onMdnsServiceFound(const MdnsDiscovery::Service& service);
    void onMdnsServiceLost(const MdnsDiscovery::Kind kind, const QString& instanceName);
    void onMdnsBrowserFailed(const QString& message);
    void rebuildMdnsDevices();
    void updateMdnsRows();
    void resetMdnsState();
    void onMdnsPairRequested(const QString& host, int pairPort);
    void onMdnsConnectRequested(const QString& host, int connectPort);
    QString latestConnectTarget(const QString& host) const;

    /// “选择设备”行内连接按钮：offline 的 TCP 设备重新 adb connect。
    void onDeviceConnect(const QString& serial);
    /// 按当前 adb 状态/忙碌目标刷新“选择设备”各行的按钮。
    void updateDeviceRows();

    void onRefreshClicked();

    /// AdbCommand 的结果处理。
    void onRefreshFinished(bool ok, const QString& output, const QString& errorMessage);
    void applyDeviceList(bool ok, const QString& output, const QString& errorMessage);
    QString wirelessEndpoint(const QString& serial) const;
    QStringList matchingWirelessSerials(const QString& serial) const;
    QString deviceRowSerial(const QString& serial) const;
    void onRemoteConnectFinished(bool ok, const QString& output, const QString& errorMessage);

    /// “删除”：adb disconnect 掉这台设备，然后刷新列表。
    void onRemoveDevice(const QString& serial);
    void onRemoveFinished(bool ok, const QString& output, const QString& errorMessage);

    void onConnectClicked();
    void onStartShellClicked();
    void onReconnectClicked();
    void onDisconnectClicked();
    void onTestFinished(bool ok, const QString& output, const QString& errorMessage);

    /// 投屏页请求建立会话时使用，不是“测试设备”按钮。
    void startSession();

    /// 声音走哪条链路。决定方式是“设置 + 设备 Android 版本”，见 audioRouteFor()。
    enum class AudioRoute
    {
        None,   ///< 不转发（开关关 / 设备太旧）
        Scrcpy, ///< scrcpy 自带音频通道（Android 11+）
        Sndcpy, ///< sndcpy APK（Android 10）
    };

    /// 按设置 + 设备 SDK（含排障用的强制覆盖）决定本轮链路。
    /// sdk <= 0 表示"未知"，此时按 Android 11+ 试一次 —— 猜错最多没声音，不影响视频。
    AudioRoute audioRouteFor(int sdk) const;

    /// 确定路线之后真正拉起会话。sdk 只用于日志与路线判定。
    void startSessionWithSdk(const QString& serial, int sdk);

    /// 停掉本轮的声音附属链路（sndcpy + 播放器）。会话结束/重连/退出都走这里。
    void stopAudioSideChannels();

    /// 异步 adb getprop ro.build.version.sdk（按设备缓存结果）。
    AdbCommand* m_sdkProbe{nullptr};
    QHash<QString, int> m_sdkCache;

    /// 等待 SDK 探测结果的设备序列号；探测期间用户可能换设备，收尾要用它。
    QString m_pendingStartSerial;

    /// 本轮已确定要走 sndcpy、但还没真正启动（等 scrcpy 会话开始收流再起）。
    QString m_pendingSndcpySerial;

    /// Android 10 的音频链路（独立 APK + 本地 TCP）。
    SndcpySession* m_sndcpy{nullptr};
    /// “投屏”页按了“启动”，但还没连接 —— 那边没有设备选择 UI，走这条请本页建会话。
    ///
    /// 本页启动时就自动刷过一次设备列表，所以通常已经有选中项；万一没有（比如设备是
    /// 刚插上的），先退回到列表第一项再连。
    void onConnectRequested();

    /// 退出前的全局收尾：断开本页持有的会话。
    void onShutdownRequested();

    void onConnectionState(ScrcpyConnection::State state, const QString& detail);
    void onConnectionLog(const QString& line);
    void onSessionReady(const QString& deviceName, quint32 codecId, const QSize& size);
    void onConnectionFinished(const QString& reason);

    /// 按当前会话状态刷新状态标签。
    void refreshStatus();

    /// 按当前设备列表是否有真设备，刷新下拉框与各按钮的可用状态。
    void updateActionState();

    /// 把下拉框当前项切到 serial。找不到返回 false（设备没进列表）。
    /// 会顺带刷新按钮可用状态 —— btConnect 的可用性取决于当前选中项。
    bool selectSerial(const QString& serial);

    /// 用一批序列号重填下拉框，尽量保住 previous 这个选择。
    /// 不含日志 —— "为什么空"只有调用方知道（命令失败 vs 真没设备），
    /// 在调用方打日志才说得准。
    void refillDevices(const QStringList& serials, const QString& previous);

    /// 切换到“无线连接进行中 / 结束”两种外观。
    /// 进行中：按钮和地址框禁用（不响应点击），按钮文字换成转圈字形。
    /// showSpinner=false 时保留手动按钮原文（mDNS 行内连接不抢手动按钮的转圈）。
    void setRemoteBusy(bool busy, bool showSpinner = true);

    /// 统一的配对入口：手动抽屉和 mDNS 行共用。
    /// connectTarget 是配对成功后要 adb connect 的目标（手动抽屉是 host:5555，
    /// mDNS 行是发现到的 host:connectPort）。
    bool startPairing(const QString& host, int port, const QString& code,
                      const QString& displayName, const QString& connectTarget, bool fromMdns);

    /// 统一的 adb connect 入口；负责防重入、日志、忙碌外观。
    bool startWirelessConnect(const QString& target, bool showSpinner);

    /// 下拉框里当前选中的**真**设备序列号；选中占位项或无设备时返回空串。
    QString selectedSerial() const;
    void initDeviceList();
    void initDeviceDrawer();
    void initFilesystemDrawer();
    void initManualWirelessDrawer();
    void updateCurrentDeviceLabel();

    Ui::HomePageContent *ui;
    QWidget *m_content{nullptr};

    ScrcpyConnection *m_conn{nullptr};

    /// 这条会话是否**曾经连上过**（握手完成、开始收流）。
    ///
    /// 用来区分两种"结束原因为非空"：
    ///   · 已经连上、之后被对端关掉 —— 这是**断开**，要提示；
    ///   · 还在推 server / 握手阶段就被对端关掉 —— 这是启动失败，只记日志。
    /// 判定由 DeviceState::sessionGoneReason() 做，这里只提供"当时是否已在收流"。
    bool m_wasStreaming{false};

    /// 异步 adb devices。和 m_remote 一样跟着本页，析构时自己 cancel。
    AdbCommand *m_refresh{nullptr};

    /// 异步 adb connect。
    AdbCommand *m_remote{nullptr};
    /// 异步 adb pair。
    AdbCommand *m_pair{nullptr};

    /// 异步 adb disconnect（下拉框右键菜单的“删除”）。
    /// 单独一个实例，免得和上面两个互相打断 —— AdbCommand::start() 会取消上一次。
    AdbCommand *m_remove{nullptr};

    /// 选中设备的可用性测试（只执行 adb shell，不建立投屏会话）。
    AdbCommand *m_test{nullptr};

    /// 独立控制台里的 ADB Shell；映射 Shell 与模拟磁盘会话关联。
    OpenShellLauncher *m_openShell{nullptr};

    /// “连接”按钮空闲态的外观，转圈期间要换掉、结束后要还原。
    QString m_remoteIdleText;
    QFont m_remoteIdleFont;

    /// 正在尝试连接的 "主机:端口"。异步结果回来时要用它来回填日志与选中项。
    QString m_remoteTarget;

    /// 正在“删除”的设备序列号。和 m_remoteTarget 同理 ——
    /// AdbCommand::finished 不带参数回显，收尾时要用它写日志。
    QString m_removeTarget;
    QStringList m_removeRemaining;
    AdbCommand* m_adbMdnsLookup{nullptr};
    QString m_devicesAwaitingMdns;
    QHash<QString, QString> m_adbMdnsEndpoints;

    /// adb 服务重启：taskkill 结束所有 adb.exe，再 start-server。
    QProcess* m_adbRestartProcess{nullptr};
    /// 本次“守护进程无响应”是否已经问过用户（避免后台刷新反复弹窗）。
    bool m_adbRestartPrompted{false};

    /// “连接成功 → 刷新列表 → 切到该设备”这个链路里，待选中项的传递。
    ///
    /// 不能直接同步做完：刷新是异步的，切选中必须等列表重填之后。
    /// 于是 connect 结束时把它记下，由 onRefreshFinished 收尾。
    QString m_pendingSelect;
    ElaDrawerArea* m_manualWirelessDrawer{nullptr};
    ElaLineEdit* m_pairAddress{nullptr};
    ElaLineEdit* m_pairCode{nullptr};
    ElaPushButton* m_btPairRemote{nullptr};
    ElaLineEdit* m_wirelessConnectAddress{nullptr};
    ElaPushButton* m_btWirelessConnect{nullptr};
    ElaText* m_pairStatus{nullptr};
    QString m_pairHost;
    /// 配对成功后自动连接的目标。手动抽屉是 host:5555；mDNS 行是发现到的
    /// host:connectPort（可能为空 —— 只有配对服务、还没广播连接服务）。
    QString m_pairConnectTarget;
    /// 配对设备名，只用于 mDNS 行的日志/提示。
    QString m_pairDeviceName;
    /// 这次配对是否来自 mDNS 行；决定结果提示写到哪、以及连接失败时是否动 m_pairStatus。
    bool m_pairFromMdns{false};
    bool m_pairingInProgress{false};

    // ---- “使用无线连接”：系统 mDNS 发现 ----
    ElaDrawerArea* m_mdnsDrawer{nullptr};
    ElaPushButton* m_mdnsRefresh{nullptr};
    ElaText* m_mdnsEmpty{nullptr};
    QWidget* m_mdnsRowsHost{nullptr};
    QVBoxLayout* m_mdnsRowsLayout{nullptr};
    MdnsBrowser* m_mdnsBrowser{nullptr};
    QTimer* m_mdnsEmptyTimer{nullptr};
    /// kind|instance -> 已解析服务；服务下线时按同一个 key 删。
    QMap<QString, MdnsDiscovery::Service> m_mdnsServices;
    /// host(小写) -> 行控件。
    QMap<QString, MdnsDeviceRow*> m_mdnsRows;
    /// 最近一次 groupDevices() 的结果；updateMdnsRows() 用它找回各行的端口。
    QList<MdnsDiscovery::Device> m_mdnsDevices;
    /// 正在配对的 host:pairPort / 正在连接的 host:connectPort（用于行内忙碌文案）。
    QString m_mdnsPairingTarget;
    QString m_mdnsConnectingTarget;
    bool m_mdnsStarted{false};
    QWidget *m_deviceListHost{nullptr};
    ElaText *m_currentLabel{nullptr};
    QMap<QString, QString> m_deviceNames;
    /// serial -> adb 状态（device / offline / unauthorized ...）。
    QMap<QString, QString> m_deviceStates;
    QMap<QString, AdbDeviceRow*> m_deviceRows;
    QWidget* m_deviceRowsHost{nullptr};
    QVBoxLayout* m_deviceRowsLayout{nullptr};
    /// 正在 adb connect / disconnect 的设备；行内按钮据此显示忙碌文案。
    QString m_deviceConnectingSerial;
    QString m_deviceRemovingSerial;
    QString m_selectedSerial;
    QStringList m_serials;
    ElaDrawerArea *m_deviceDrawer{nullptr};
    ElaPushButton *m_btDeviceRefresh{nullptr};
    ElaPushButton *m_btDeviceTest{nullptr};
    ElaPushButton *m_btStartShell{nullptr};
    ElaPushButton *m_btFilesystemMount{nullptr};
    ElaPushButton* m_btPcStorage{nullptr};
    ElaPushButton* m_btPcDiskReset{nullptr};
    ElaPushButton* m_btPcDiskForceCleanup{nullptr};
    /// “模拟磁盘”这一块里包两个磁盘按钮的容器：整块显示/隐藏，块内不画分割线。
    QWidget* m_pcDiskActions{nullptr};
    QWidget* m_pcDiskCleanupSection{nullptr};
    ElaCheckBox* m_pcDiskCleanup{nullptr};
    ElaText* m_pcStorageStatus{nullptr};
    ElaText* m_pcStorageSmbDescription{nullptr};
    /// 模拟磁盘“等待系统挂载”的黄色警告：独立的一个抽屉子项，显示时自带上方分割线。
    QWidget* m_pcDiskWaitRow{nullptr};
    ElaText* m_pcDiskWaitWarning{nullptr};
    QTimer* m_pcDiskWaitTimer{nullptr};
    AdbCommand* m_pcDiskWaitProbe{nullptr};
    /// 卸载（清理）迟迟不结束时，等几秒探测一次设备是否息屏/未解锁。
    QTimer* m_pcDiskStopTimer{nullptr};
    AdbCommand* m_pcDiskStopProbe{nullptr};
    enum class PcDiskWaitReason { None, Locked, Unknown };
    PcDiskWaitReason m_pcDiskWaitReason{PcDiskWaitReason::None};
    /// serial → 上一次挂载到 /storage 下的卷标识。等解锁时用它显示真实路径。
    QHash<QString, QString> m_pcDiskUuids;
    AdbCommand* m_pcStorageCommand{nullptr};
    QProcess* m_pcStorageRelay{nullptr};
    QProcess* m_pcSmbHost{nullptr};
    QString m_pcSmbPassword;
    QString m_pcSmbUser;
    QString m_pcSmbAuthMode;
    ElaText* m_pcSmbLogin{nullptr};
    QJsonObject m_pcSmbNodes;
    bool m_pcSmbReadOnly{false};
    bool m_pcSmb21ReadOnly{false};
    quint16 m_pcSmbHostPort{0};
    QString m_pcStorageSerial;
    QString m_pcStorageAdb;
    QString m_pcStorageName;
    quint16 m_pcStoragePort{0};
    PcDiskSession* m_pcDisk{nullptr};
    QString m_pcDiskUuid;
    bool m_pcStorageDiskMode{false};
    bool m_pcDiskMounted{false};
    QString m_pcStorageAttemptedSerial;
    bool m_pcStorageClosing{false};
    bool m_pcStorageStopping{false};
    bool m_pcStoragePushed{false};
    QString m_pcStorageRelayPayload;
    /// 启动顺序闸门：主窗口跑到"电脑磁盘"这一步才打开（见 allowAutoStorage()）。
    bool m_autoStorageAllowed{false};
    ElaToggleSwitch* m_swFilesystemEnabled{nullptr};
    ElaToggleSwitch* m_swFilesystemRoot{nullptr};
    ElaToggleSwitch* m_swFilesystemReadOnly{nullptr};
    ElaToggleSwitch* m_swFilesystemNamespaceWrite{nullptr};
    ElaLineEdit* m_editFilesystemPath{nullptr};

    /// “功能完整性”抽屉。
    ElaDrawerArea* m_capsDrawer{nullptr};
    ElaTeachingTip* m_capsTip{nullptr};
    ElaText* m_capsHint{nullptr};
    /// 与 m_capsHint 同一行、右对齐显示 SDK 值（和下面的能力列对齐）。
    ElaText* m_capsSdk{nullptr};
    QWidget* m_capsRowsHost{nullptr};
    QVector<ElaText*> m_capAbilityLabels;
    QVector<ElaText*> m_detailLabels;
    QVector<DeviceCaps::Row> m_capsRowsData;
    DeviceCaps::Info m_capsInfo;
    QString m_capsInfoSerial;
    QString m_mountedFilesystemSerial;
    AdbCommand* m_capsProbe{nullptr};
    QString m_capsProbeSerial;

    /// 编码器上限探测：push server jar → `codec_max=true` 打印 CODEC_MAX。
    AdbCommand* m_codecMaxPush{nullptr};
    AdbCommand* m_codecMaxProbe{nullptr};
    QString m_codecMaxSerial;
};

#endif // HOMEPAGE_H
