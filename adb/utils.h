// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef UTILS_H
#define UTILS_H

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QObject>
#include <QRect>
#include <QRegularExpression>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>

#include "execexception.h"

class ElaPushButton;
class QProcess;
class QTimer;

/// 设备上的一个**桌面应用**（有 MAIN/LAUNCHER 入口的那种）。
///
/// 为什么单独一个类型：这三样东西来自**两条不同的 adb 命令**，必须合到一起才能用 ——
///   · name / isSystem 只有设备端 PackageManager 能给出（scrcpy `list_apps=true`），
///     adb 层的 `query-activities` 只给得出 `labelRes=0x7f...` 这样的**资源 ID**，
///     解析不出文本；
///   · component 只有 `cmd package query-activities` 给得出，scrcpy 的列表里没有。
struct DeviceApp
{
    QString name;      ///< 应用名（人类可读，可能含空格）
    QString package;   ///< 包名
    QString component; ///< 启动入口 "pkg/activity"；空表示没在桌面入口集合里
    bool isSystem{false};
};

/// 应用注册的一个**快捷项** —— 长按桌面图标弹出来的那些（扫一扫、新建日程…）。
///
/// 来源是 `adb shell dumpsys shortcut`，不是 `list_apps` 也不是 `query-activities`：
/// 快捷项属于 ShortcutManager，只有它的 dump 里有 —— 而且那里**连 intent 一起给了**。
///
/// 与 DeviceApp 分开是因为两者根本不是一回事：DeviceApp 是"桌面上有个图标"，
/// 这个是"图标长按之后多出来的入口"。一个应用可以有零到十几个快捷项。
struct AppShortcut
{
    /// ShortcutInfo 的 id（如 `super_macro`）。标签缺失时拿它兜底显示。
    QString id;

    /// shortLabel —— 已本地化的人类可读名字（"超级微距"、"扫名片"）。
    /// 实测这台设备 59 条**一条都不缺**，所以菜单直接用它。
    QString label;

    /// 拼好的 `am start` 参数（**不含** `--display`，那要等虚拟屏 id 才知道）。
    /// 参数保持原始值，由启动后端统一进行 shell 转义。
    QStringList intentArgs;
};

/// `am stack list` 里落在**某一块 display** 上的一条根任务。
///
/// 只抽三样东西：要搬的是根任务 id，判断"归谁"的是包名，"用户正看着哪一个"
/// 是 visible。根任务里的 Activity 名不参与判断 —— 同一个包建新窗口时，
/// 顶层 Activity 可能是 `Main` 也可能是 `ChromeTabbedActivity`（实测两者都有）。
struct DisplayTask
{
    int id{0};           ///< 根任务 id（`RootTask id=` / `Stack id=`）
    QString package;     ///< 该根任务里的包名
    bool visible{false}; ///< 有 task 行标了 `visible=true`
    bool visibilityKnown{false}; ///< 可明确判断至少一个 task 可见，或全部不可见
    QRect bounds;        ///< `RootTask id=... bounds=[l,t][r,b]`；缺失时为空
};

struct DisplayTaskChanges
{
    bool baseline{false};
    QSet<int> added;
    QSet<int> removed;
    QSet<int> becameVisible;
    QSet<int> becameHidden;
};

struct DisplayTaskSnapshot
{
    QSet<int> ids;
    QHash<int, bool> visibility;
    QSet<int> owned; ///< 窗口自己的任务：基线时已在屏上的任务，消失后移出
    bool initialized{false};

    DisplayTaskChanges update(const QSet<int>& current,
                              const QHash<int, bool>& currentVisibility = {});
};

/// 可能是应用另开的窗口的任务。
struct WindowCandidate
{
    enum class Kind
    {
        Created,    ///< 窗口自己的任务之外新出现的根任务
        Reactivated ///< 已存在的非自有任务重新可见（复用隐藏任务）
    };

    int taskId{0};
    Kind kind{Kind::Created};

    bool operator==(const WindowCandidate& other) const
    {
        return taskId == other.taskId && kind == other.kind;
    }
};

/// 从一次快照变化中挑出候选任务；claimed 是已被其他窗口认领的任务，不再重复报告。
/// 只做判定，不触发任何搬移；基线快照没有候选。
QList<WindowCandidate> windowCandidates(const DisplayTaskChanges& changes,
                                        const DisplayTaskSnapshot& snapshot,
                                        const QSet<int>& claimed = {});

/// 确认待搬移的根任务仍属于来源屏及目标包；自动补窗不搬移已隐藏的任务。
bool canMoveDisplayTask(const QList<DisplayTask>& tasks, int taskId,
                        const QString& package, bool requireVisible);

/// adb 命令的默认超时（毫秒）。
///
/// 取值依据：`adb devices` 冷启动要拉起 daemon，`adb connect` 连一个不响应的地址
/// 要等 TCP 超时，两者实测都在数秒量级。10s 是不会误杀、也不会让用户等到怀疑人生的平衡点。
constexpr int kAdbTimeoutMs = 10000;

class Utils
{
public:
    Utils();

    /// 用 Ela 的主题强调色（Primary*）把按钮涂成高亮态。
    /// 颜色取自 ElaTheme，因此会跟随 eTheme->setThemeColor() 的运行时改色。
    static void setBtnHighlightedColor(ElaPushButton* btn);

    /// 用任意基色涂按钮：hover / press 由基色推出来，文字色按基色亮度自动取黑或白。
    /// baseColor 无效时直接返回（不修改按钮）。
    static void setBtnCustomColor(ElaPushButton* btn, const QColor& baseColor);

    /// 同上，但文字色由调用方指定。
    /// textColor 传无效 QColor（默认值）则回退为自动取值。
    static void setBtnCustomColor(ElaPushButton* btn, const QColor& baseColor, const QColor& textColor);

    // ------------------------------------------------------------------------
    //  adb 命令
    // ------------------------------------------------------------------------
    //
    // 全部异步，见 AdbCommand。这里只放**纯函数**：给一段输出，返回解析/判定结果。
    // 抽成纯函数是因为它们承载了最容易出错的协议知识（跳过哪几行、什么算失败），
    // 不依赖进程、不依赖界面，可以直接拿字符串喂进去测。

    /// 把 `adb devices` 的输出解析成设备序列号列表。
    ///
    /// 会剔除表头 "List of devices attached"、空行，以及 daemon 冷启动时
    /// adb 插在表头前的 "* daemon ..." 消息；每行只取第一个空白分隔的成分（序列号），
    /// 其后是 device / offline / unauthorized 状态。
    ///
    /// 返回的是**所有**设备，包括 offline / unauthorized 的 —— 状态不在本函数的
    /// 职责范围内，需要区分的调用方自己去跑 `adb devices -l`。
    static QStringList parseAdbDevices(const QString& output);

    /// 检查一条 `adb connect` 的输出：成功返回空串，失败返回可直接展示给人的原因。
    ///
    /// 为什么不能只看退出码：adb connect 连不上时**照样返回 0**，
    /// 只在 stdout 里写 "failed to connect to '...' after 1000ms"；
    /// 成功时写 "connected to <target>"，重复连同一目标时写
    /// "already connected to <target>"。两种情况都含 "connected to"，所以判这个子串。
    static QString connectFailureReason(const QString& output);

    /// `adb disconnect` 的"其实没什么可断的"判定 —— 返回 true 表示这是预期内的空操作。    ///
    /// adb 对没有映射的 TCP 目标报 `error: no such device`。USB 设备必然命中这一条：
    /// adb disconnect 只认 TCP 目标，参数没冒号时会补上默认端口 5555，
    /// 于是拿 "r58m1234abcd" 去找 "r58m1234abcd:5555"，必然找不到。
    /// 而 USB 设备根本没有"断开"这个概念，所以"删了它还在"是正常的，不该当失败报。
    static bool disconnectWasNoop(const QString& errorOutput);

    /// 把用户给的 adb 路径规则化为**可执行文件**路径。    ///
    /// 输入可以是：
    ///   · 具体文件：`D:\platform-tools\adb.exe`（或别的名字）
    ///   · 它所在的文件夹：`D:\platform-tools`（Windows 下常见的用法）
    ///   · 裸文件名：`adb.exe` —— 原样返回，交给 PATH 解析（不要擅自补成绝对路径）
    ///
    /// 规则化步骤：去首尾空白 → 去掉成对引号（从资源管理器"复制为路径"带出来的）
    /// → 统一分隔符并清理 `..`/多余分隔符 → 不是裸文件名就转成绝对路径。
    ///
    /// 判断"是不是文件夹"直接用 QFileInfo::isDir()：它本来就会跟随符号链接/重分析点
    /// （junction、symlink），所以不必单独识别 REPARSE_POINT。
    ///
    /// 输入为空（或只剩分隔符）时返回空串，调用方据此提示"路径无效"。
    static QString resolveAdbExecutable(const QString& input);

    /// adb 起不来时给用户的补救建议；不是这类问题时返回空串。
    ///
    /// 认得的是这组连锁失败（实测于 Windows）：
    ///
    ///     * daemon not running; starting now at tcp:5037
    ///     F adb : main.cpp:55 cannot open C:\Users\…\Temp\adb.log: Permission denied
    ///     could not read ok from ADB Server
    ///     * failed to start daemon
    ///     adb.exe: failed to check server version: cannot connect to daemon
    ///
    /// 根因是守护进程连自己的日志文件都写不了（临时目录权限/占用），于是每次调用
    /// 都重新尝试拉起、每次又失败。返回的是**日志式**的一句话：讲清现象 + 处置路径，
    /// 不用口语化的长句。
    static QString adbFailureHint(const QString& errorOutput);

    /// 探测本机"绑定一个本地端口"会不会被系统拒绝，返回失败次数（0 = 正常）。
    ///
    /// 这台机器上真的会失败：Windows 的动态端口段里夹着 Hyper-V / WinNAT 的保留
    /// 区间（`netsh int ipv4 show excludedportrange`），内核偶尔会把保留区间里的
    /// 端口分配出来，于是 bind 返回 WSAEACCES(10013) —— 表现就是 adb 守护进程
    /// 起不来、电脑文件系统转发的端口绑不上，而且时好时坏。
    static int probeLoopbackBinds(int attempts = 16);

    /// 端口被系统拒绝（WSAEACCES / 10013）的说明；错误文本里没有该特征就返回空。
    static QString portExclusionHint(const QString& errorOutput);

    /// 探测之后给出的说明：本机端口分配确实不正常才有内容，适合写进日志。
    static QString loopbackPortHint();

    /// "rs4a 无法改变 adb 的端口分配行为……请重试" 的说明（含处置办法）。
    ///
    /// 清单只说明"我们自己的服务已经避开"，但 adb 用的是系统动态端口 —— 这一句
    /// 负责把边界讲清楚，免得用户以为清单列出来就等于 adb 也没事了。
    static QString adbPortRealityCheck();

    /// 把保留段排成便于阅读的多行文本：单个端口写端口号，成段写 `起-止`，每行 6 项。
    static QString formatPortRanges(const QList<QPair<quint16, quint16>>& ranges);

    /// "这可能是 Hyper-V 的保留端口造成的，当前 Hyper-V 的保留端口是：…" 的完整说明。
    ///
    /// 只在真查到保留段时才有内容 —— 没有保留段的机器上这条提示没有意义。
    static QString excludedPortsHint();

    /// 解析 `netsh int ipv4 show excludedportrange protocol=tcp` 的输出，得到 [起, 止] 区间表。
    ///
    /// 输出是"表头 + 每行 起始 结束 [*]"，`*` 表示管理员显式排除的段。
    /// 只认行首的两个数字，所以中英文/markdown 表头都不影响。
    static QList<QPair<quint16, quint16>> parseExcludedPortRanges(const QString& output);

    /// 以当前（非管理员）权限查询系统保留的 TCP 端口区间；查不到返回空表。
    ///
    /// 走 `netsh` 而不是什么私有 API：这条命令**不需要 UAC**（实测非提权会话可用），
    /// 而 Hyper-V/WinNAT 的保留段只在这里看得到。
    static QList<QPair<quint16, quint16>> excludedTcpPortRanges();

    /// 挑一个当下真能绑上的本地端口，避开系统保留区间。
    ///
    /// 用途：Go 侧的服务（rs4a-diskhost / rs4a-pc-smb）自己 `bind(0)` 会撞上保留段，
    /// 由这里先选好再通过环境变量 RS4A_LOOPBACK_PORT 传过去。返回 0 表示没挑到，
    /// 调用方就退回到"让系统分配 + 重试"那条路。
    static quint16 pickLoopbackPort();

    /// 本机保留端口区间的摘要（适合写进日志）；没有保留段返回空。
    static QString excludedPortSummary();

    // ------------------------------------------------------------------------
    //  桌面应用列表（两条 adb 命令的解析）
    // ------------------------------------------------------------------------

    /// 解析 scrcpy 服务端 `list_apps=true` 的输出。
    ///
    /// 格式来自服务端 `LogUtils.buildAppListMessage()`（列宽写死 30）：
    ///
    ///     List of apps:
    ///      * AppName              com.example.pkg      ← "* " = 系统应用
    ///      - AppName              com.example.pkg      ← "- " = 第三方
    ///
    /// 应用名**可能含空格**，所以不能按空白切分：名字被填充到第 30 列，之后空一格
    /// 才是包名 —— 于是包名是"最后一个空白分隔的 token"，名字是它前面那段（去掉填充）。
    /// 名字本身超过 30 列时服务端会换行，包名单独占一行（前面 33 个空格），
    /// 这时靠"当前行只有一个包名"来归并到上一条。
    ///
    /// 解析不出任何一条时返回空列表（调用方据此报错）。
    static QList<DeviceApp> parseScrcpyAppList(const QString& output);

    /// 解析 `cmd package query-activities --brief -a MAIN -c LAUNCHER` 的输出，
    /// 返回 **包名 → 启动组件（"pkg/activity"）**。
    ///
    /// 输出形如：
    ///
    ///     44 activities found:
    ///       Activity #0:
    ///         priority=0 preferredOrder=0 ... isDefault=true
    ///         com.android.calendar/.AllInOneActivity
    ///
    /// 只认**缩进 4 空格且含 '/'** 的那一行 —— 缩进 2 空格的是 "Activity #N:"，
    /// 不按缩进区分会把标题行也当组件。
    static QHash<QString, QString> parseLaunchableActivities(const QString& output);

    /// 解析 `adb shell wm size` 的输出，取**当前生效**的屏幕尺寸。
    ///
    /// 输出形如：
    ///
    ///     Physical size: 1080x2340
    ///     Override size: 720x1560          ← 有覆盖时才有这一行
    ///
    /// 两行都在时取 **Override**：它是应用真正看到的尺寸（`wm size WxH` 改的就是它，
    /// 改完 Physical 不变）。虚拟屏按它开才和用户当前看到的画面一致。
    /// 解析不出返回空 QSize（调用方据此报错，而不是拿 0x0 去起 server）。
    static QSize parseWmSize(const QString& output);

    /// 在 `am stack list` 的输出里找某个包在指定 display 上的**根任务** id。
    ///
    /// 输出形如（A12+）：
    ///
    ///     RootTask id=1255 bounds=... displayId=0 userId=0
    ///      configuration={...}
    ///       taskId=1255: com.tencent.mobileqq/... visible=true ...
    ///
    /// A10/A11 只是把标签换成 `Stack id=` —— 两个都认，否则 A10/A11 上一条都匹配不到。
    ///
    /// 同一个包可能对应多条根任务（多窗口/文档模式）：优先 `visible=true`，否则取第一条。
    /// 桌面（home）任务会被跳过 —— 把 launcher 搬进虚拟屏只会让主屏没有桌面。
    /// 返回 0 表示没找到。
    static int findRootTaskForPackage(const QString& output, const QString& package, int displayId);

    /// 解析 `am stack list`，返回指定 display 上的根任务，**顺序与输出一致**（自上而下）。
    ///
    /// 与 findRootTaskForPackage() 的区别：那个回答"这个包在哪条根任务上"，
    /// 这个回答"这块屏上现在有哪几条根任务" —— 应用自己新建窗口时，
    /// 同一块屏上会出现**多条同包根任务**，正是靠两份快照的差集发现的。
    ///
    /// 桌面（home）任务与包名为 `unknown` 的系统占位任务会被跳过：
    /// 前者搬走会让主屏没有桌面，后者根本不是应用窗口。
    /// `valid` 为 false 时输出不可信，不能将结果当作空快照。
    static QList<DisplayTask> parseDisplayTasks(const QString& output, int displayId,
                                                bool* valid = nullptr);

    /// 判断指定虚拟 display 的活动 dump 中是否仍有目标应用。
    /// 只有 dump 明确可识别且目标包名确实不存在时才返回 false；
    /// 空输出、错误页或格式无法识别时返回 true，避免误关窗口。
    static bool virtualDisplayPackageActive(const QString& output,
                                            const QString& package,
                                            int displayId);


    // ------------------------------------------------------------------------
    //  设备端 shell 引号
    // ------------------------------------------------------------------------

    /// 把一个参数包成**设备端 sh** 会当字面量看待的形式；不需要包就原样返回。
    ///
    /// ## 为什么必须要有这个
    ///
    /// `adb -s X shell a b c` **不是**把 argv 原样送过去：adb 把剩下的参数用空格拼成
    /// 一条命令，交给设备端的 sh 去解释。所以元字符会在**设备上**被展开 —— 实测：
    ///
    ///     adb shell echo 'A$B'   ->  A        ← $B 被展开成空
    ///     adb shell echo 'A\$B'  ->  A$B
    ///
    /// ## 不包会静默打错地方
    ///
    /// 组件名里带 `$` 是**常态**（内部类，如 `Settings$WifiSettingsActivity`）。实测：
    ///
    ///     am start -n com.android.settings/.Settings$WifiSettingsActivity
    ///     -> Starting: Intent { cmp=com.android.settings/.Settings }   ← 打到了另一个界面
    ///
    /// 注意它**不报错**，只是去了别的地方 —— 这种错最难查。
    ///
    /// ## 为什么不让 AdbCommand 自动包
    ///
    /// 因为 `CLASSPATH=… app_process …` 这种**赋值前缀**一旦被引起来就不再是赋值了，
    /// 会直接变成"执行一个名叫 CLASSPATH=… 的命令"。所以这是调用方按需显式调用的工具，
    /// 不是自动行为。
    ///
    /// 取值只含 `[A-Za-z0-9._/:=+@%,^-]` 时原样返回 —— 包名、路径、`package:x`
    /// 这些常见形态因此不受影响，日志也不会变得满屏引号。
    static QString shellQuote(const QString& arg)
    {
        static const QRegularExpression risky(QStringLiteral("[^A-Za-z0-9._/:=+@%,^-]"));
        if (!risky.match(arg).hasMatch())
        {
            return arg;
        }
        // 单引号包起来，内部的单引号按 POSIX 的老办法断开再拼：'  ->  '\''
        QString inner = arg;
        inner.replace(QLatin1Char('\''), QLatin1String("'\\''"));
        return QLatin1Char('\'') + inner + QLatin1Char('\'');
    }

    /// 用图标字体把一个码位渲染成 QIcon；**字体里没有这个码位时返回空 QIcon**。
    ///
    /// ## 为什么要自己渲染
    ///
    /// 图标字体给的是**字形**，Qt 没有"把某个码位直接当图标用"的 API —— 只能画进
    /// QPixmap 再包成 QIcon。菜单项的 QAction 只认 QIcon，所以这一步省不掉。
    ///
    /// ## 返回空就是"字体不允许"
    ///
    /// 调用方拿到空 QIcon 应当**干脆不设图标**，而不是照设 —— 设了会画出一个豆腐块
    /// （□），比没有图标难看得多。这就是"如果字体允许"的落地方式：判定交给字体本身。
    ///
    /// ## 颜色与尺寸
    ///
    /// color 由调用方给（菜单图标应当跟随主题的正文色，见 BasicText）；
    /// pixelSize 是**逻辑**尺寸，内部按 2 倍渲染并设 devicePixelRatio，高分屏不糊。
    static QIcon glyphIcon(const QString& iconFamily, ushort codePoint,
                           const QColor& color, int pixelSize);

    /// 解析 `adb shell dumpsys shortcut` 的输出，返回 **包名 → 该应用注册的快捷项**。
    ///
    /// 只认 `ShortcutInfo {` 块，按块内的 `packageName=` 归属 —— **不用**外层
    /// `Package:` 行，因为那份 dump 里别处也有 `Package:`（Host packages 等）。
    ///
    /// 拼 `am start` 参数时的几条实测规则（样本：21 个包 59 条）：
    ///   · `intents=[...]` 里可能有**多条** intent（主 + 结果回传），只取**第一条**。
    ///   · 50/59 带 `cmp=`，直接 `-n`；剩下 9 条只有 `act=`，靠 `-a` 加 `-p` 让系统解析。
    ///   · 组件名/action/data 里的元字符一律过 shellQuote()（`$` 会被设备 shell 吃掉）。
    ///   · `}/PersistableBundle[{k=v, …}]` 是 extras，dump 里**看不出类型**，按值猜：
    ///     true/false → `--ez`，整数 → `--ei`/`--el`，其余 → `--es`。这是启发式，
    ///     猜错最多让某个快捷项落到默认页面，不会崩。
    static QHash<QString, QList<AppShortcut>> parseShortcuts(const QString& output);

    /// 判断一条 adb 输出是不是**守护进程不可用**（起不来 / 无响应 / 版本不一致）。
    static bool adbDaemonUnavailable(const QString& errorOutput);

    /// 判断一条 `am start` 的输出是不是**失败**；失败时返回可直接给用户看的原因，成功返回空串。
    ///
    /// ⚠️ 不能只看退出码：被 SecurityException 挡下来时 `am start` **照样可能返回 0**，
    /// 只在输出里留下 "Security exception: Permission Denial: …"。实测原话：
    ///
    ///     Security exception: Permission Denial: starting Intent { cmp=… }
    ///       from null (pid=…, uid=2000) not exported from uid 10049
    ///         at …ActivityStackSupervisor.checkStartAnyActivityPermission(…)
    ///
    /// 这正是"应用自己注册的那些入口有一部分拉不起来"的原因：非 exported 的界面
    /// 只允许应用自己拉起，shell 没有 START_ANY_ACTIVITY 这条权限（设备端 APK 才有）。
    static QString amStartFailureReason(const QString& output);
};

/**
 * 异步执行一条 adb 命令。
 *
 * 为什么必须是异步：QProcess::waitForFinished() 会阻塞事件循环。adb 连一个不响应的
 * 地址要等满超时，`adb devices` 冷启动也要等 daemon 起来 —— 这期间界面完全冻住，
 * 连"正在连接"的转圈都画不出来，用户只能对着无响应的窗口去点关闭。
 *
 * 用法：start() 立即返回，结果通过 finished() 回来，**必定恰好发一次**：
 *   finished(true,  stdout, QString())  —— 命令成功
 *   finished(false, QString(), 原因)    —— 失败，原因是 ExecException::message() 的文本
 *
 * cancel() 是例外：取消是调用方主动的，不再报结果。
 */
class AdbCommand : public QObject
{
    Q_OBJECT

public:
    explicit AdbCommand(QObject* parent = nullptr);
    ~AdbCommand() override;

    /// 发起 `adb <args>`。已经在跑时先取消上一次。
    void start(const QStringList& args, int timeoutMs = kAdbTimeoutMs);

    bool isRunning() const;

    /// 中止并丢弃结果（不发任何信号）。
    void cancel();
    void cancelAsync();

Q_SIGNALS:
    /// ok=true 时 output 是 stdout（已解码）；ok=false 时 errorMessage 说明原因。
    ///
    /// 用一个信号 + bool 而不是 succeeded/failed 两个信号：
    /// 调用方大多两条分支都要碰同一个 output（解析它、或者把它拼进报错里），
    /// 分开写反而要在两处重复变量捕获。
    void finished(bool ok, const QString& output, const QString& errorMessage);

private:
    /// 进程结束（正常或被 kill）后的统一收尾与判定。
    void onProcessFinished();
    /// 进程级错误。只有 FailedToStart 需要在这里收尾 ——
    /// 那种情况 QProcess 不会再发 finished()，光等 finished 会永远收不到结果。
    void onProcessError();

    /// 停掉计时器、断开并释放进程。用 deleteLater 而非 delete：
    /// 可能是在进程自己的信号回调里被调用的，就地析构等于在发信号时删掉发送者。
    void teardown();

    QProcess* m_proc{nullptr};
    QTimer* m_timeout{nullptr};

    /// 超时是我们自己 kill 的，进程那边表现为"被异常终止"，
    /// 得靠这个标记把原因还原成 Timeout 而不是 CrashExit。
    bool m_timedOut{false};

    /// 结果只报一次。FailedToStart 之后如果又有事件进来、或者 cancel 之后
    /// finished 才姗姗来迟，都靠它挡住。
    bool m_reported{false};
};

#endif // UTILS_H
