// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MIRRORPAGE_H
#define MIRRORPAGE_H

#include <functional>
#include <QHash>
#include <QJsonArray>
#include <QIcon>
#include <QList>
#include <QPoint>
#include <QPointer>
#include <QPixmap>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>

#include "ElaScrollPage.h"
#include "smallwindowcompat.h"
#include "utils.h" // DeviceApp

class QImage;
class QLabel;
class QTimer;
class QWidget;
class AdbCommand;
class AppIconLoader;
class MirrorSession;
class ElaDrawerArea;
class ElaMenu;
class ElaPushButton;
class ElaToggleSwitch;

namespace Ui {
class MirrorPageContent;
}

/**
 * “投屏”页 —— 画面的入口。
 *
 * 结构与 HomePage / LogPage 一致（见 homepage.h 的说明）：.ui 根是普通 QWidget，
 * setupUi() 后经 addCentralWidget() 挂进 ElaScrollPage。
 *
 * ## 本页与 HomePage 的分工
 *
 * HomePage 负责“把设备连上”（建会话、收流），本页负责“把流显示出来”。
 * 两者刻意不合并：连接是一次性的、有状态的；投屏是可以开多路、每路一个窗口的。
 *
 * ## 屏幕控制挂的是“已连接”，不是“桌面是否启动”
 *
 * “亮屏 / 熄屏 / 保持物理屏幕熄灭”走的是 HomePage 那条 scrcpy 连接的控制通道
 * （经 SessionBus 暴露）。桌面“启动”另开的 MirrorSession 只管投屏窗口。
 *
 * ## “启动投屏”也跟着“已连接”
 *
 * 设备没连上时“启动”是**禁用**的 —— 早期版本允许先点启动再去 `adb devices` 里
 * 自己挑一台设备另开会话，那等于绕开用户已经在“连接到设备”页选好的那台，
 * 多设备时更会挑错。现在启动必须建立在已连接的那条会话之上。
 *
 * ## 为什么“屏幕”抽屉不进 .ui
 *
 * ElaDrawerArea 构造函数里已经自建了布局，header/内容只能走 setDrawerHeader /
 * addDrawer。放进 .ui 会被 Designer 存盘时乱加 layout、改坏头文件大小写。
 * 所以 .ui 里只留一个 placeholderScreen，真正的抽屉在 initScreenDrawer() 里建。
 */
class MirrorPage : public ElaScrollPage
{
    Q_OBJECT

public:
    explicit MirrorPage(QWidget* parent = nullptr);
    ~MirrorPage() override;
    using NotificationTargetReady = std::function<void(int, const QString&)>;
    void prepareNotificationDisplay(const QString& serial, const QString& package,
                                    const QString& title, QObject* owner, NotificationTargetReady ready);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    /// 第一次显示时才扫“应用”—— 构造发生在主窗口初始化期间，那时多半还没有设备。
    void showEvent(QShowEvent* event) override;

private slots:
    /// “桌面”的启动按钮 —— 开一个镜像整屏的窗口。
    ///
    /// 只在设备已连接时可用（见类注释）。启动的是**已连接的那台** device。
    void onLaunchDesktopClicked();

    /// 一路投屏结束（主动停止 / 断流 / 出错）：回收会话对象。
    void onSessionFinished(const QString& reason);

    /// “保持物理屏幕熄灭”开关 —— 它管的是**物理面板**。
    /// 开：面板立刻灭，并让之后每次唤醒只闪一下面板（服务端 keepDisplayPowerOff）。
    /// 关：面板恢复跟随逻辑态一起亮灭。

    /// “亮屏”—— 注入 KEYCODE_WAKEUP：设备醒过来，投屏画面恢复。
    /// 物理面板会不会跟着亮，取决于上面那个开关。
    void onScreenOnClicked();

    /// “熄屏”—— 注入 KEYCODE_SLEEP：设备睡下去，投屏画面随之变黑（物理屏当然也黑）。
    void onScreenOffClicked();

    /// HomePage 连接的控制通道就绪 / 断开。
    void onScreenControlChanged(bool available);

    /// “设备已连接”变化 —— 跟着它同步“启动”的可用性，
    /// 并在“启动”曾请求过连接时，连上后自动把投屏起起来。
    void onDeviceConnectedChanged(bool connected);

    /// 退出前的全局收尾：关掉投屏窗口。
    void onShutdownRequested();

    /// “刷新”—— 重新扫描设备上的桌面应用。
    void onRefreshAppsClicked();

    // 扫描链的回调。依次是：
    //   adb devices → push jar → 服务端 list_apps=true → query-activities
    //   （另外 dumpsys shortcut 与它们并行跑，见 startAppScan 的说明）
    void onAppsDevicesFinished(bool ok, const QString& output, const QString& errorMessage);
    void onAppsPushFinished(bool ok, const QString& output, const QString& errorMessage);
    void onAppsListFinished(bool ok, const QString& output, const QString& errorMessage);
    void onAppsActivitiesFinished(bool ok, const QString& output, const QString& errorMessage);

    /// `dumpsys shortcut` 回来 —— 拿到各应用注册的快捷项（扫一扫那一类）。
    ///
    /// 与主链**解耦**：它失败只记一条警告，不影响应用列表照常出来。
    /// 快捷项是锦上添花，不该因为它把整页搞成空的。
    void onAppsShortcutsFinished(bool ok, const QString& output, const QString& errorMessage);

    /// 往虚拟屏里送的那条 `am start` 回来了。
    ///
    /// 失败要**弹窗**，不能只写日志：`am start` 被系统拒绝时**退出码仍然是 0**，
    /// 只有输出里有 "Security exception"。而用户看到的就是"点了没反应"。
    void onAppIntentFinished(bool ok, const QString& output, const QString& errorMessage);

    /// `am stack list` 回来 —— “启动”先看主屏有没有现成任务，有就改走搬移。
    void onAppStackListFinished(bool ok, const QString& output, const QString& errorMessage);

    /// `am display move-stack` 回来 —— 失败要收掉那个空窗口，不能让它黑着。
    void onAppMoveTaskFinished(bool ok, const QString& output, const QString& errorMessage);


    /// `adb shell wm size` 回来 —— 拿到设备分辨率，“应用虚拟屏”才开得起来。
    void onAppsWmSizeFinished(bool ok, const QString& output, const QString& errorMessage);

    // 注意这里**不是** slot：它要区分"是哪一路"结束了，而 MirrorSession::finished
    // 只带一个 reason。靠 connect 一个捕获了 session 指针的 lambda 转进来。

private:
    void initButtonColors();
    void initRefreshButton();

    /// 用 ElaDrawerArea 替换 .ui 里的 placeholderScreen，并接上屏幕控件。
    void initScreenDrawer();

    /// 真正开一路投屏会话（投的是 SessionBus 上那条已连接的会话）。
    /// 设备没连上时返回 false，什么也不做。
    bool startMirrorSession();

    /// 刷新两个屏幕按钮的可用性与提示。
    void updateScreenControls();

    /// 按“设备是否已连接”刷新“启动”的可用性。
    void updateLaunchEnabled();

    Ui::MirrorPageContent* ui;
    QWidget* m_content{nullptr};

    /// 屏幕抽屉与里面的控件 —— 全在 C++ 里建，不进 .ui。
    ///
    /// 就三件：一个开关 + 两个按钮，**永远都在，不做形态切换**。
    ///
    ///   开关“保持物理屏幕熄灭” → 管**物理面板**：SET_DISPLAY_POWER(false/true)
    ///   按钮“亮屏”/“熄屏”    → 管**投屏画面**（逻辑电源态）：KEYCODE_WAKEUP / SLEEP
    ///
    /// 两者叠加：开关关着，亮屏/熄屏就是整体亮灭；开关开着，唤醒后面板会被服务端
    /// 压回去（只闪一下），投屏照常有画面。详见 scrcpyprotocol.h。
    ElaDrawerArea* m_drawerScreen{nullptr};
    ElaToggleSwitch* m_swKeepPhysScreenOff{nullptr};
    ElaPushButton* m_btScreenOn{nullptr};
    ElaPushButton* m_btScreenOff{nullptr};

    // 这里刻意**没有**"当前屏幕是否亮着"的成员。
    //
    // 早先有过一个 m_displayOn 用来决定电源键往哪边切，那是错的：控制协议里没有
    // "读回屏态"这条消息，只能靠"我们最后一次发了什么"去猜，用户一按实体电源键就
    // 失同步。现在“亮屏”“熄屏”注入的是**确定性**的 WAKEUP / SLEEP，方向由按钮
    // 本身表达，不需要也不应该猜状态。

    /// **桌面整屏**那一路投屏。nullptr 表示没有在投。
    ///
    /// 它 attach 的是 HomePage 那条常驻连接（投主屏）。与“应用虚拟屏”那几路
    /// （m_appDisplays）**互不相干**：各自收尾、各自关窗口，桌面关了不牵连应用窗口，
    /// 某个应用窗口关了也不牵连桌面。
    ///
    /// ⚠️ “原型阶段只支持一路”说的是**这一个槽**：桌面投屏同时只允许一路
    /// （见 updateLaunchEnabled / onLaunchDesktopClicked）。别把它读成全局约束 ——
    /// 应用虚拟屏可以同时开着好几路。
    MirrorSession* m_session{nullptr};

    /// “启动”按下去时设备还没连接：已发出连接请求，等连上后自动开始投屏。
    /// 连接失败 / 掉线时清掉，免得以后随便一次连上就突然弹窗口。
    bool m_launchAfterConnect{false};

    enum class PendingAppAction
    {
        None,
        Launch,
        Settings,
        Shortcut
    };

    PendingAppAction m_pendingAppAction{PendingAppAction::None};
    DeviceApp m_pendingAppActionApp;
    AppShortcut m_pendingAppActionShortcut;

    // ------------------------------------------------------------------------
    //  “应用”区 —— 设备上的桌面应用列表（MAIN/LAUNCHER）
    // ------------------------------------------------------------------------
    //
    // 列表来自**两条** adb 命令的交集，原因见 utils.h 里 DeviceApp 的说明：
    // 应用名只有设备端 PackageManager 给得出（scrcpy 服务端 list_apps=true），
    // 而"哪些包真有桌面入口"和启动组件只有 `cmd package query-activities` 给得出。
    //
    // ⚠️ 四步各占一个 AdbCommand，**不能共用一个实例**：
    // AdbCommand::start() 会取消上一次，共用的话第二步一开就把第一步掐掉，
    // finished 永远不来，界面就永远卡在"扫描中"。

    void startAppScan();
    void setAppsBusy(bool busy);
    void rebuildAppRows();
    void clearAppRows();

    //  ------------------------------------------------------------------
    //   应用图标（异步）
    //  ------------------------------------------------------------------
    //
    // 图标不在 adb 的接口里：只有设备端 PackageManager 能把图标解析成像素。
    // 所以真正干活的是服务端的 `app_icons=true`（见 patches/scrcpy-app-icons.patch），
    // 这里只负责"发起一轮、把回来的图贴到对应行"。
    //
    // ⚠️ 全部按**包名**索引，不用行号：加载期间用户可能刷新、搜索、切排序，
    //    行会被整批删掉重建；而设备端在此期间还可能卸载/安装应用。包名是唯一
    //    稳定的键，行号不是。

    /// 发起一轮图标加载（扫描完成后调用）。
    void loadAppIcons();

    /// 当前设备换了（或被清空）：立即作废旧列表与图标，有目标就自动重扫。
    ///
    /// `serial` 为空表示“连接到设备”页已经没有任何选中设备。
    void retargetDevice(const QString& serial);

    /// 失败时先问一句“是不是设备没了”。
    ///
    /// 是 → 经 SessionBus 报一次（全程序唯一的断开出口，8 秒内同设备只生效一次），
    ///      返回 true —— 调用方**不要**再弹自己的错误：同一窗口只留一条 Toast，
    ///      两条会互相顶掉，看到的哪条全凭先后。
    /// 不是 → 返回 false，调用方照旧 notifyError。
    bool reportDeviceLostIfAny(const QString& rawError, const QString& serial);

    /// 一张图标到了。fresh=false 是磁盘缓存（不覆盖已有新图），true 是本轮新导出。
    void onAppIconReady(const QString& package, const QImage& image, bool fresh);

    /// 把设备端的方形图标裁成屏幕上要的圆角小图（只允许在 GUI 线程调用 —— 造 QPixmap）。
    QPixmap renderAppIcon(const QImage& image) const;

    /// 按当前排序键/正倒序就地排序（视图层用，不改 m_apps 本身）。
    void sortAppsForDisplay(QList<DeviceApp>& apps) const;

    /// “排序”按钮：设图标、固定宽度、刷新提示语。
    void initAppSortButton();

    /// 弹出排序菜单（排序键 + 递增/递减，同资源管理器的分法）。
    void showAppSortMenu();

    /// 排序状态变了之后：更新按钮提示语并重排列表。
    void updateAppSortUi();

    /// 按钮提示语，形如“排序：名称（递增）”。
    QString sortMenuTooltip() const;

    /// “启动”—— `am start -n <component>`，在设备**主屏**上把应用拉到前台。
    void launchAppOnMainDisplay(const DeviceApp& app);

    /// “启动”—— 在**独立的虚拟屏**（尺寸 = 设备分辨率）里打开这个应用。
    ///
    /// 与上面那条是两件不同的事：那条改的是主屏的前台 Activity，这条要**另起一路
    /// server**，因为 `new_display=` 是启动参数、改不了已经在跑的会话（见
    /// ServerParams::newDisplay）。所以它不复用 m_session，而是往 m_appDisplays
    /// 里加一路 —— 于是可以**同时开着好几个应用**，各自一个独立虚拟屏。
    ///
    /// 已经在虚拟屏里开着的应用再点一次不会重复开，而是把现有窗口抬到前面。
    ///
    /// **已经在主屏运行的应用不新开，而是搬移**：先 `am stack list` 找它的根任务，
    /// 找到就用 `am display move-stack` 整体挪进新虚拟屏（见 startAppDisplaySession
    /// 的 moveRootTaskId）。这样主屏那份不会和虚拟屏里的副本同时存在 ——
    /// 用户看到的始终是同一个任务栈。
    void launchAppInVirtualDisplay(const DeviceApp& app);

    /// “启动”的第一步：先看主屏上有没有这个应用的根任务。
    ///
    /// 有 → 把 id 交给 startAppDisplaySession 走搬移；没有 → 传 0，照旧 START_APP。
    /// 这一步必须异步：`am stack list` 是另起一个 adb 进程，不能在菜单点击里同步等。
    void findMainTaskThenLaunch(const QString& package,
                                const QString& label,
                                const QString& title);

    /// 真正建那路虚拟屏会话。
    ///
    /// intentArgs 决定"往这块屏里放什么"：
    ///   · 空 —— 用 START_APP 控制消息把 package 这个**应用**拉起来（“启动”）。
    ///   · 非空 —— 等虚拟屏 id 回报之后，用 adb `am start --display <id> <intentArgs>`
    ///     在那块屏上跑一个**任意 intent**（“应用设置”、将来的“扫一扫”）。
    ///     这条是 START_APP 做不到的：它只认应用包名，只会拉起应用自己的入口 Activity。
    ///
    /// label 是这个窗口在干什么的人类可读名字（"应用设置"、快捷项的标签），
    /// 只用于失败弹窗 —— 不然用户只看到"打不开这个入口"，不知道是哪个。
    ///
    /// deviceSize 为空时先查 `wm size`，查完再回来调它。
    ///
    /// moveRootTaskId > 0 = 搬移：等 display id 和视频会话，再核验来源并搬移。
    /// 应用不重启、不新开实例；关窗时按“随窗口删除”清掉。
    ///
    /// forked = true 表示这一路是“应用自己又开了个窗口”之后补开的（见 pollTaskWatch）。
    /// 它决定窗口身份 key：不加区分的话，第二路窗口会撞上第一路的 key，
    /// 走进"已经开着，抬到前面"那条分支，用户点完新建窗口什么也不会发生。
    bool startAppDisplaySession(const QString& package,
                               const QStringList& intentArgs = {},
                               const QString& label = {},
                               const QString& title = {},
                               int moveRootTaskId = 0,
                               bool forked = false,
                               int sourceDisplayId = 0,
                               const QString& shortcutId = {}, bool externalAction = false);

    /// 某一路虚拟屏报出了 display id：记下来，并把它欠着的 intent 发出去。
    void onAppDisplayIdReady(MirrorSession* session, int displayId);
    void onAppVideoReady(MirrorSession* session);
    void backgroundAppSession(MirrorSession* session);
    void restoreAppSession(MirrorSession* session, int displayId);
    void startNextTaskMove();
    void onTaskMoveVerified(bool ok, const QString& output, const QString& errorMessage);

    /// 某一路“应用虚拟屏”结束了：把它从列表里摘掉并回收。
    ///
    /// 与 onSessionFinished() 分开，是因为两路会话的生命周期**互不相干**：
    /// 桌面投屏关了不该顺手把应用窗口也关掉，某个应用窗口关了也不该牵连别的。
    void onAppSessionFinished(MirrorSession* session, const QString& reason);

    /// 当前开着的那一路虚拟屏会话。key 见 displayKey()；没有返回 nullptr。
    MirrorSession* appDisplayFor(const QString& key) const;

    /// 按“有没有应用虚拟屏”开关任务巡检（见 pollTaskWatch）。
    void updateTaskWatch();

    /// 巡检一轮：看每块虚拟屏上是不是多出了应用自己新建的窗口。
    void pollTaskWatch();

    /// 巡检结果：把"多出来的根任务"收敛成该有的窗口数。
    void onTaskWatchFinished(bool ok, const QString& output, const QString& errorMessage);

    /// 应用自己新建或重新激活了一个窗口：为它的根任务补一路虚拟屏并搬进去。
    ///
    /// 只在“尝试响应窗口创建功能”开启时动手；关窗仍按既有路径清掉该屏上的任务。
    void forkWindowForTask(const QString& package, const QString& label, int taskId,
                           int sourceDisplayId);

    /// “强行终止”—— `am force-stop`。
    ///
    /// 走 adb 而不是 scrcpy 的控制消息：START_APP 的 `+` 前缀确实会先强杀
    /// （Controller.java:775-778），但那是**启动的附带动作**，杀完就把应用拉起来了；
    /// 这里要的是"只杀掉、不启动"，scrcpy 没有这个单独的消息。
    void forceStopApp(const DeviceApp& app);

    /// “应用设置”—— 拉起系统的应用详情页，**在它自己的虚拟屏窗口里**。    ///
    /// 不走“在主屏幕启动”那条 `am start -a …`：那会把 Activity 直接拉到设备主屏上，
    /// 既占了主屏、又在我们这边没有任何窗口 —— 两头不讨好。这里改成为它单开一路虚拟屏，
    /// 再用 `am start --display <id>` 把详情页送进那块屏。
    ///
    /// 之所以要"单开一路"而不是借用应用自己那个窗口：借来的话就会把应用从它自己的
    /// 屏上顶掉（同一块屏上两套界面打架），而且用户看应用和看设置本来就是两种意图。
    void openAppSettings(const DeviceApp& app);

    /// 应用注册的某个快捷项（"扫一扫"那一类）—— 也为它单开一路虚拟屏窗口。
    ///
    /// 与“应用设置”同一条路：快捷项是**任意 intent**，START_APP 送不进去，
    /// 只能等虚拟屏 id 到手后用 `am start --display <id>` 送。
    void openShortcut(const DeviceApp& app, const AppShortcut& shortcut);

    /// “应用”区那几条 adb 命令该打给哪台设备。
    ///
    /// 规则收在一处：**活动会话（isActive）的序列号优先，其次是“连接到设备”页的
    /// 当前选择**（见 DeviceState::targetSerial），两者都没有才退回 m_appSerial。
    ///
    /// ⚠️ 不能只看"序列号非空"：ScrcpyConnection::teardown() 不清序列号，一次失败
    /// 会话的旧设备会被钉死，之后所有操作都打给它 —— 表现就是"切了设备、刷新还是旧的"。
    QString appAdbSerial() const;

    /// 行尾“...”菜单。顺序：启动 / 在主屏幕启动 / 强行终止 / 应用设置 / --- / 应用自定义项。
    ///
    /// opener 是那颗“...”按钮：菜单无论因为什么关掉，都要把它复位成未勾选。
    /// 传进来而不是记在成员里，是因为同一时刻只可能有一个菜单，但按钮有很多颗。
    void showAppMenu(const DeviceApp& app, ElaPushButton* opener);

    /// 当前弹着的那个“...”菜单；nullptr = 没弹。
    ///
    /// 用 QPointer：菜单带 WA_DeleteOnClose，close() 之后对象会没，裸指针会悬空。
    ///
    /// ⚠️ 它只用来回答"现在有没有菜单开着"，**不是**显隐状态的来源 —— 显隐完全由
    /// 按钮的 checked 决定（见 mirrorpage.cpp 里 toggled 那段）。
    QPointer<ElaMenu> m_appMenu;

    AdbCommand* m_appDevices{nullptr};
    AdbCommand* m_appPush{nullptr};
    AdbCommand* m_appList{nullptr};
    AdbCommand* m_appActivities{nullptr};
    AdbCommand* m_appLaunch{nullptr};
    AdbCommand* m_appForceStop{nullptr};
    /// `dumpsys shortcut` 专用。与主链并行，所以必须是独立实例。
    AdbCommand* m_appShortcuts{nullptr};

    /// `adb shell wm size` —— 只为“应用虚拟屏”服务，所以不并进上面那条扫描链：
    /// 扫描失败不代表查不到分辨率，两者没有依赖关系。
    AdbCommand* m_appWmSize{nullptr};

    /// `am stack list` —— “启动”前查主屏有没有这个应用的现成任务。
    /// 与 wm size 分开：一个是“要不要搬”，一个是“屏多大”，失败互不牵连。
    AdbCommand* m_appStackList{nullptr};

    /// 这次 `am stack list` 要查的是谁。
    ///
    /// 单独存而不复用 m_pendingApp*：wm size 那条链也在用那组字段，
    /// 两个动作前后脚点下去会互相覆盖，查回来的任务就贴到别的应用上了。
    QString m_stackListPackage;
    QString m_stackListLabel;
    QString m_stackListTitle;

    /// `am display move-stack` —— 把主屏的根任务搬进新虚拟屏。
    AdbCommand* m_appMoveTask{nullptr};
    AdbCommand* m_appMoveVerify{nullptr};


    /// 正在搬的那一路。AdbCommand 是共用的，回调里认不出是哪一窗。
    QPointer<MirrorSession> m_moveSession;
    QString m_movePackage;
    QString m_moveLabel;

    /// 本轮扫描的目标设备序列号；空表示还没定下来。
    QString m_appSerial;
    QList<DeviceApp> m_apps;

    /// 包名 → 图标。GUI 线程独占：QPixmap 只能在 GUI 线程创建。
    QHash<QString, QPixmap> m_appIcons;
    /// 标题栏和任务栏使用未缩小的设备图标。
    QHash<QString, QIcon> m_appWindowIcons;

    /// 包名 → 当前列表里那一行的图标槽。
    ///
    /// 用 QPointer：rebuildAppRows() 会把整批行 deleteLater 掉，裸指针会悬空；
    /// 而图标是异步到达的，完全可能落在一个"刚被摘掉、还没析构"的 label 上。
    QHash<QString, QPointer<QLabel>> m_iconLabels;

    /// 整条图标链不可用（旧 jar / 连不上 / 超时）：干脆不摆图标位，别留一排空格子。
    /// 下一次 loadAppIcons() 会重新置 false 再试。
    bool m_iconSlotHidden{false};

    /// 图标加载器（工作线程里跑 adb）。扫描出应用列表之后才用。
    AppIconLoader* m_iconLoader{nullptr};

    /// 应用列表的搜索词（已 trim、大小写不敏感匹配名称/包名）。
    ///
    /// 只是**视图层**的过滤条件：m_apps 始终是完整扫描结果，
    /// 这样清空搜索词就能立刻恢复全量，不必重扫。
    QString m_appFilter;

    /// 包名 → 该应用注册的快捷项（`dumpsys shortcut` 的解析结果）。
    ///
    /// 缓存在这里而不是开菜单时现查：菜单是**同步**构建的，而 adb 是异步的 ——
    /// 现查就得等，菜单要么空着要么迟到。扫描时顺手拿一次最省事。
    QHash<QString, QList<AppShortcut>> m_shortcuts;

    /// 正在飞的那条 intent 是"哪件事"，用于失败弹窗的标题。
    ///
    /// 启动 Job 完成时按该请求的标签展示错误。
    QString m_intentLabel;

    /// “应用”区是否已经自动扫过一轮。
    bool m_appsScanned{false};

    /// 设备的当前生效分辨率（`wm size` 的 Override 优先）。
    ///
    /// 空 = 还不知道，虚拟屏那一步会先去查。缓存起来是因为分辨率在一次连接里不会变，
    /// 每点一次应用就 fork 一个 adb 不值当。
    QSize m_deviceSize;
    QString m_deviceSizeSerial;
    QString m_wmSizeRequestSerial;

    /// 开着的“应用虚拟屏”—— **可以同时有好几路**。
    ///
    /// 为什么是列表而不是单指针：多路并存正是这个功能的要点。同时看几个应用时，
    /// 开新的**不该**把旧的挤掉。做成单指针会得到最坏的一种行为 —— 设备一旦扛不住
    /// 第二个 server，代码会先把还在正常工作的第一个窗口杀掉，再去开一个可能失败的。
    ///
    /// 每一路 = 设备上一个独立的虚拟屏 + 一个独立的 scrcpy server + 一个编码器。
    /// 能同时开几路取决于设备的编码器实例上限（Android 有并发 MediaCodec 限制），
    /// 所以这里不设人为上限：开了就试，失败了按"这一路没起来"处理，不牵连其余。
    struct AppDisplay
    {
        MirrorSession* session{nullptr};

        /// 这一路窗口的**身份**，见 displayKey()。
        ///
        /// 由"包名 + intent 参数"组成，所以：
        ///   · “启动”某应用 与 “应用设置”该应用 是两个不同的窗口（互不顶替）；
        ///   · 同一件事点两次只会得到一个窗口（第二次是抬到前面）；
        ///   · “强行终止”能精确地只关掉"看这个应用"那一个窗口。
        QString key;

        /// 这一路是给哪个应用开的（日志、以及"哪块屏属于谁"的判断）。
        QString package;
        /// 这个窗口在干什么的人类可读名字（"应用设置"、或快捷项的标签）。
        /// 失败弹窗用它，否则用户只看到一句"打不开这个入口"，不知道是哪个。
        QString label;
        /// 应用名称，也供自动补出的窗口继承。
        QString title;

        /// 这块虚拟屏的 display id；-1 = 服务端还没回报（见 onAppDisplayIdReady）。
        int displayId{-1};

        /// 拿到 displayId 之后要在这块屏上跑的 `am start` 参数（不含 `--display <id>`）。
        ///
        /// 空 = 没有欠账：“启动”走的是 START_APP 控制消息，不需要 adb。
        /// 非空 = 等 id 一到就发出去，然后清掉（“应用设置”、将来的“扫一扫”）。
        QStringList pendingIntent;

        /// > 0 = 这一路是“搬移”：把来源屏上的根任务搬进来，不是 START_APP 新建。
        ///
        /// 0 = “启动”/“应用设置”/快捷项，按 pendingIntent 与 START_APP 的老路走。
        int moveRootTaskId{0};

        /// 这块屏上**属于这个窗口**的根任务 id；-1 = 还没认下来。
        ///
        /// 应用自己新建窗口时，同一块屏上会多出第二条同包根任务 —— 判断"哪条是我的、
        /// 哪条是新来的"全靠它。认下来之后即使应用把旧任务换成新的（唯一的标签被
        /// 移走），也只改这一个字段，不去多开窗口。
        int taskId{-1};
        int sourceDisplayId{0};
        bool videoReady{false};
        QString shortcutId;
        QJsonArray restoreCandidates;
        bool backgrounding{false};
        bool restoring{false};
        /// 当前设备命中“小窗适配模式”目标时，把该虚拟屏上的任务铺满显示区域。
        bool smallWindowCompat{false};
        /// 本窗口创建时确定的新任务启动模式（5 = 小窗 / freeform）。
        int launchWindowingMode{0};
    };
    QList<AppDisplay> m_appDisplays;
    QHash<QString, QJsonArray> m_backgroundTasks;

    QTimer* m_taskWatchTimer{nullptr};
    AdbCommand* m_taskWatchCommand{nullptr};
    /// 上一轮还没回来：跳过这一轮，绝不排队（`am stack list` 偶尔会慢到几百毫秒）。
    bool m_taskWatchBusy{false};
    bool m_taskWatchFailureReported{false};
    quint64 m_taskWatchGeneration{0};
    quint64 m_taskWatchPollGeneration{0};

    QHash<int, DisplayTaskSnapshot> m_taskWatch;

    /// 小窗适配：按当前设备身份匹配 SQLite 中的设备 ID / 型号条目。
    AdbCommand* m_smallWindowIdentityProbe{nullptr};
    QString m_smallWindowIdentitySerial;
    SmallWindowCompat::DeviceInfo m_smallWindowDeviceInfo;
    bool m_smallWindowIdentityPending{false};
    bool m_smallWindowIdentityLoaded{false};
    bool m_smallWindowIdentityMatched{false};
    void ensureSmallWindowIdentity(const QString& serial);
    void onSmallWindowIdentityProbeFinished(bool ok, const QString& output,
                                            const QString& errorMessage);
    void refreshSmallWindowCompatDisplays();
    bool smallWindowMatchesForSerial(const QString& serial) const;
    void activateSmallWindowWatch();

    /// 身份探针未返回时暂存的启动请求：等确认是否命中规则后，再决定虚拟屏
    /// server 的启动窗口模式，保证第一次启动就是正确模式。
    struct PendingDisplayLaunch
    {
        QString package;
        QStringList intentArgs;
        QString label;
        QString title;
        int moveRootTaskId{0};
        bool forked{false};
        int sourceDisplayId{0};
        QString shortcutId;
    };
    QList<PendingDisplayLaunch> m_pendingDisplayLaunches;
    void flushPendingDisplayLaunches();
    QSet<int> m_smallWindowInitialResizeSent;

    struct SmallWindowResizeRequest
    {
        QString serial;
        int taskId{0};
        QSize size;
    };
    AdbCommand* m_smallWindowResizeCommand{nullptr};
    QList<SmallWindowResizeRequest> m_smallWindowResizeQueue;
    QString m_smallWindowResizeActiveSerial;
    int m_smallWindowResizeActiveTask{0};
    QSize m_smallWindowResizeActiveSize;
    void scheduleSmallWindowResize(const QString& serial, int taskId, const QSize& size);
    void startNextSmallWindowResize();

    /// 正在为它开新窗口的根任务：搬移没结束之前不许再开第二个。
    QSet<int> m_forkingTasks;

    /// 搬移失败过的根任务：再试只会反复开窗又收窗，放弃。应用下次真正重开
    /// 会得到新的任务 ID，自然不受影响。
    QSet<int> m_forkIgnoredTasks;

    /// 正在搬的那个根任务（`onAppMoveTaskFinished` 里认不出是谁，只能提前记下）。
    int m_moveTaskId{0};

    /// 正在等 `wm size` 回来时挂着的请求。
    ///
    /// 查分辨率是**异步**的，回不来就没法开虚拟屏，所以"要开什么"必须记在这里，
    /// 回调里接着走。intent 为空即“启动”，非空即“应用设置”这类任意 intent。
    QString m_pendingAppPackage;
    QString m_pendingAppTitle;
    QStringList m_pendingAppIntent;
    QString m_pendingShortcutId;
    /// 与 m_pendingAppIntent 配套的名字，查完分辨率后一起交回 startAppDisplaySession。
    QString m_pendingAppLabel;
};

#endif // MIRRORPAGE_H
