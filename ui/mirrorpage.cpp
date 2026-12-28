// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "app/applauncher.h"
#include <QCoreApplication>
#include "mirrorpage.h"
#include "pinyinsearch.h"
#include <QShortcut>
#include <QKeyEvent>
#include <QScrollArea>
#include "uistyle.h"

#include "ElaDrawerArea.h"
#include "ElaMenu.h"
#include "ElaPushButton.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaToggleSwitch.h"
#include "ElaWidgetToolsDef.h" // ElaThemeType::BasicBase / BasicPress
#include "appiconloader.h"
#include "devicestate.h"
#include "logbus.h"
#include "mirrorsession.h"
#include "mirrorwindow.h"
#include "appconfig.h"
#include "audioplayer.h"
#include "audiorouter.h"
#include "notify.h"
#include "taskbus.h"
// 必须带上完整定义：SessionBus::connection() 返回的是裸指针，取它的 serial()
// 需要看到 ScrcpyConnection 的完整类型（sessionbus.h / mirrorsession.h 都只前置声明）。
#include "scrcpy/scrcpyconnection.h"
#include "scrcpy/scrcpyprotocol.h"
#include "scrcpy/videodecoderfactory.h"
#include "sessionbus.h"
#include "ui_mirrorpage.h"
#include "utils.h"

#include <QApplication>
#include <QCursor>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QHBoxLayout>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QScreen>
#include <QShowEvent>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QCollator>
#include <QPointer>
#include <QLocale>

#include <algorithm>
#include <utility>
#include <memory>

namespace {

/// 写一条日志到全局总线（与 HomePage 同一套约定）。
void log(LogLevel level, const QString& text)
{
    LogBus::instance()->append(level, text);
}

void log(const QString& text)
{
    LogBus::instance()->append(text);
}

constexpr ushort kGlyphRefresh = 0xE72C;
constexpr ushort kGlyphSpinner = 0xF16A;

/// “排序”按钮的图标 —— **就是资源管理器（Explorer）用的那个**：
/// Segoe Fluent Icons / MDL2 Assets 的 Sort 字形 U+E8CB（一上一下两个箭头）。
/// （用户提过的 E8FD 是 BulletedList“项目符号列表”，长得像但语义不是排序。）
constexpr ushort kGlyphSort = 0xE8CB;

// “应用”行尾菜单用的码位（与 HomePage / MirrorPage 同一套候选字体与判定）。
//
// 都是 **Segoe MDL2 Assets / Segoe Fluent Icons** 的码位 —— 也就是 pickIconFamily()
// 实际会挑中的那两套。**不是** Ela 自带图标字体的码位：Ela 那套是从 0xe800 起
// 顺序重映射的自定义子集，同样的数值在那边是完全不同的图形（见 ElaWidgetToolsDef.h
// 的 ElaIconType：Broom = 0xe800、Number00 = 0xe801 …）。
//
// 这几个图形是从字体文件里渲染出来逐个看过的（探针见 build/_glyphpreview.ps1）：
//   E768 ▶ Play       “启动”
//   E944 ↗ 向外打开的箭头 “在主屏幕启动”
//   E8BB ✕ 叉          “强行终止”
//   E713 ⚙ 齿轮        “应用设置”
//   E712 ⋯ 更多       行尾那颗按钮
//
// ⚠️ E944 是**明确选定**的，不是没找到 Home 图标的将就：字面意义上的 Home 是 E80F，
//    这里故意用"向外打开"那个箭头，语义是"到主屏幕那边去"。别当成写错去"修"。
constexpr ushort kGlyphPlay = 0xE768;
constexpr ushort kGlyphMore = 0xE712;
constexpr ushort kGlyphLaunchOnMain = 0xE944;
constexpr ushort kGlyphForceStop = 0xE8BB;
constexpr ushort kGlyphAppSettings = 0xE713;

/// 菜单图标用多大。QAction 的图标会被菜单按自己的行高居中，16 是常规值。
constexpr int kMenuIconPx = 16;

/// 应用行左侧图标槽的**逻辑**尺寸（像素）。
///
/// 32 是与 15px 应用名 / 13px 包名两行文字视觉齐平的最小值：再小图标会和文字
/// 一起显得"缩在角落"，再大就会把行撑高、一屏少看三条。
constexpr int kAppIconPx = 32;

/// 图标圆角半径（逻辑像素）。
///
/// 设备端给的是**方形**图标位图（自适应图标是 108dp 满版画的），桌面（Launcher）
/// 才会按系统形状去裁。我们不裁的话就是一个硬边方形，和本页的圆角控件风格不搭；
/// 统一裁 7px 圆角，近似桌面观感。
constexpr qreal kAppIconRadius = 7.0;

/// 只读任务观察的采样间隔（毫秒）。
constexpr int kTaskWatchIntervalMs = 600;
/// 小窗适配等待任务出现/铺满时临时加快采样，避免首次打开或缩放后长时间停在旧尺寸。
constexpr int kSmallWindowWatchIntervalMs = 150;

QString formatTaskIds(const QSet<int>& ids)
{
    QList<int> sorted = ids.values();
    std::sort(sorted.begin(), sorted.end());
    QStringList text;
    for (int id : std::as_const(sorted))
    {
        text.append(QString::number(id));
    }
    return text.join(QLatin1Char(','));
}

/// 一路虚拟屏窗口的**身份**：看的是"哪个包的哪件事"。
///
/// 为什么要区分"哪件事"而不是只认包名：“启动”某应用和“应用设置”该应用是两个
/// 互不相干的窗口 —— 只按包名去重的话，点“应用设置”会被当成"这个应用已经开着窗口了"，
/// 于是把应用的窗口抬到前面，设置页根本出不来。
///
/// intentArgs 为空即“启动”，非空即"用 am start 送一个 intent 进去"。
QString displayKey(const QString& package, const QStringList& intentArgs)
{
    return intentArgs.isEmpty()
               ? package
               : package + QLatin1Char('\n') + intentArgs.join(QLatin1Char(' '));
}

QString backTargetPackage(const QString& package, const QStringList& intentArgs)
{
    for (int i = 0; i + 1 < intentArgs.size(); ++i)
    {
        if (intentArgs.at(i) == QLatin1String("-n")
            || intentArgs.at(i) == QLatin1String("-p"))
        {
            const QString value = intentArgs.at(i + 1);
            const int slash = value.indexOf(QLatin1Char('/'));
            const QString candidate =
                slash > 0 ? value.left(slash) : value;
            if (!candidate.isEmpty())
            {
                return candidate;
            }
        }
    }
    return package;
}

/// 把行尾“...”按钮画成"按住不放 / 展开中"的样子。
///
/// ## 为什么不能指望 setCheckable 自己变样
///
/// ElaPushButton 重写了 paintEvent，底色**只看它自己的 `_isPressed`**：
///
///     painter.setBrush(isEnabled() ? d->_isPressed ? d->_pLightPressColor
///                                  : (underMouse() ? hover : default) : disable);
///                                                        （ElaPushButton.cpp:105-110）
///
/// 它**完全不认 `isChecked()`**，也没有 checked 相关的颜色属性。所以勾选态只能靠
/// **换底色**表达 —— 用 BasicPress，也就是按下去时的那个色，语义正好是"按住不放"。
///
/// 两种主题的变体都设上（同 Utils::setBtnHighlightedColor 的套路）：只设当前那个的话，
/// 菜单开着时切主题会留下一个不对色的底色。
///
/// ⚠️ 这里必须写成两个分支而**不能**把色号存进变量再传 —— `ElaThemeColor` 是宏：
///
///     #define ElaThemeColor(themeMode, themeColor) \
///         eTheme->getThemeColor(themeMode, ElaThemeType::themeColor)   （ElaTheme.h:12）
///
/// 第二个参数会被粘到 `ElaThemeType::` 后面，传变量会展开成 `ElaThemeType::fill` 直接编译不过。
///
/// 末尾**必须**自己 update()：这些属性 setter 只做 `d->_p##M = M; emit …Changed();`
/// 两件事（ElaPropertyMacro.h:77-87），**不碰 update()** —— 属性变了不等于重绘了。
void setMoreButtonChecked(ElaPushButton* btn, bool checked)
{
    if (checked)
    {
        btn->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, BasicPress));
        btn->setDarkDefaultColor(ElaThemeColor(ElaThemeType::Dark, BasicPress));
    }
    else
    {
        btn->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, BasicBase));
        btn->setDarkDefaultColor(ElaThemeColor(ElaThemeType::Dark, BasicBase));
    }
    btn->update();
}

/// 服务端 list_apps 的超时。比 kAdbTimeoutMs 长得多：服务端自己会说
/// "Processing Android apps... (this may take some time)"，几百个应用的设备上
/// 十几秒是正常的，用默认 10s 会把正常的扫描掐掉。
constexpr int kListAppsTimeoutMs = 60000;

/// “应用”扫描链专用的设备端 jar 路径 —— 与 scrcpy 会话那份**必须分开**。
///
/// scrcpy 起会话时会 fork 一个 CleanUp 进程，而它第一件事就是 `unlinkSelf()`
/// （CleanUp.main），删的正是**会话自己**的 jar 路径。共用同一路径的话，它会顺手
/// 把扫描刚推上去的那份删掉 —— 表现是 list_apps 偶发
/// `ClassNotFoundException` → exit=134（实测踩过一次）。
///
/// 图标导出那边同理，见 appiconloader.cpp 的 kDeviceIconServerPath。
/// 三份路径各归各的，谁都不删别人的。
constexpr char kDeviceScanServerPath[] = "/data/local/tmp/scrcpy-server-list.jar";

/// 返回第一个真正装了的图标字体族名；都没有就返回空串。
QString pickIconFamily()
{
    const QStringList candidates{
        QStringLiteral("Segoe Fluent Icons"),
        QStringLiteral("Segoe MDL2 Assets"),
    };
    for (const QString& family : candidates)
    {
        // 字体没装时 QFontInfo 会返回被替换后的族名 —— 借这个判定可用性，
        // 比遍历 QFontDatabase::families() 便宜，也不用猜全名。
        if (QFontInfo(QFont(family)).family().compare(family, Qt::CaseInsensitive) == 0)
        {
            return family;
        }
    }
    return {};
}

} // namespace

MirrorPage::MirrorPage(QWidget* parent)
    : ElaScrollPage(parent)
    , ui(new Ui::MirrorPageContent)
{
    m_content = new QWidget(this);
    ui->setupUi(m_content);
    ui->lbDesktop->setWordWrap(false);
    ui->lbAppSection->setWordWrap(false);
    addCentralWidget(m_content);
    setPageTitlePixelSize(UiStyle::FontPageTitle);

    // .ui 里给搜索框设了 minimumSize/maximumSize，会把 ElaLineEdit 构造函数里的
    // setFixedHeight(35) 覆盖掉；控件于是退回 QLineEdit 的 sizeHint（约 30px），
    // 和同一行两个 38px 的方形按钮不齐。setupUi 之后再钉一次，三者同高。
    ui->lineAppSearch->setFixedHeight(38);

    // ⚠️ ElaScrollPageArea 的构造函数里写死了 setFixedHeight(75)（ElaScrollPageArea.cpp:16）——
    // 那是"单行卡片"的尺寸，本 app 其它卡片（桌面、扫描头）都是单行，正好。
    // 但“应用”卡装的是**变高**的列表：不放开上下限的话，布局会把所有行硬压进 75px 里，
    // 表现就是"扫描出 9 个应用，界面一片空白"。
    ui->cardApp->setMinimumHeight(0);
    ui->cardApp->setMaximumHeight(QWIDGETSIZE_MAX);

    // 末尾留一个可伸展的 spacer，把卡片都顶到上方。
    // setStretchFactor 只接受 widget / layout，接不了 spacer item，所以用
    // indexOf 定位再 setStretch —— 顺便也不必硬编码下标（以后往 .ui 里插控件不会错位）。
    ui->layRoot->setStretch(ui->layRoot->indexOf(ui->spacerRoot), 1);

    // 音频开关的消息进运行日志（开/关设备采集）。
    connect(AudioRouter::instance(), &AudioRouter::logMessage, this, [this](const QString& line) {
        log(line);
    });

    initButtonColors();
    initRefreshButton();
    initAppSortButton();
    initScreenDrawer();

    connect(ui->btLaunchDesktop, &ElaPushButton::clicked, this,
            &MirrorPage::onLaunchDesktopClicked);
    connect(ui->btRefreshApps, &ElaPushButton::clicked, this, &MirrorPage::onRefreshAppsClicked);
    connect(ui->btSortApps, &ElaPushButton::clicked, this, &MirrorPage::showAppSortMenu);

    // 搜索只影响"显示哪些行"，不动 m_apps —— 所以不用重扫，输入即时生效。
    ui->lineAppSearch->setPlaceholderText(QCoreApplication::translate("rs4a", "搜索应用名或包名 (Ctrl+F)"));
    auto* findApps = new QShortcut(QKeySequence::Find, this);
    findApps->setContext(Qt::WidgetWithChildrenShortcut);
    auto* refreshApps = new QShortcut(QKeySequence(QStringLiteral("Ctrl+R")), this);
    refreshApps->setContext(Qt::WidgetWithChildrenShortcut);
    connect(refreshApps, &QShortcut::activated, this, [this]() {
        if (ui->btRefreshApps->isEnabled()) ui->btRefreshApps->click();
    });
    connect(findApps, &QShortcut::activated, this, [this]() {
        ui->lineAppSearch->setFocus(Qt::ShortcutFocusReason);
        ui->lineAppSearch->selectAll();
    });
    connect(ui->lineAppSearch, &ElaLineEdit::returnPressed, this, [this]() {
        for (auto* button : findChildren<ElaPushButton*>(QStringLiteral("AppLaunchButton"))) {
            if (button->isVisible() && button->isEnabled()) {
                button->setFocus(Qt::TabFocusReason);
                break;
            }
        }
    });
    connect(ui->lineAppSearch, &ElaLineEdit::textChanged, this, [this](const QString& text) {
        const QString filter = text.trimmed();
        if (filter == m_appFilter)
        {
            return;
        }
        m_appFilter = filter;
        rebuildAppRows();
    });

    // “应用”扫描链：四步各占一个 AdbCommand —— AdbCommand::start() 会取消上一次，
    // 共用一个实例的话后一步会把前一步掐掉，finished 永远不来。
    m_appDevices = new AdbCommand(this);
    m_appPush = new AdbCommand(this);
    m_appList = new AdbCommand(this);
    m_appActivities = new AdbCommand(this);
    m_appLaunch = new AdbCommand(this);
    m_appForceStop = new AdbCommand(this);
    m_appShortcuts = new AdbCommand(this);
    m_appWmSize = new AdbCommand(this);
    m_appStackList = new AdbCommand(this);
    m_appMoveTask = new AdbCommand(this);
    m_appMoveVerify = new AdbCommand(this);
    m_taskWatchCommand = new AdbCommand(this);
    m_smallWindowIdentityProbe = new AdbCommand(this);
    m_smallWindowResizeCommand = new AdbCommand(this);

    connect(m_appDevices, &AdbCommand::finished, this, &MirrorPage::onAppsDevicesFinished);
    connect(m_appPush, &AdbCommand::finished, this, &MirrorPage::onAppsPushFinished);
    connect(m_appList, &AdbCommand::finished, this, &MirrorPage::onAppsListFinished);
    connect(m_appActivities, &AdbCommand::finished, this, &MirrorPage::onAppsActivitiesFinished);
    connect(m_appShortcuts, &AdbCommand::finished, this, &MirrorPage::onAppsShortcutsFinished);
    connect(m_appWmSize, &AdbCommand::finished, this, &MirrorPage::onAppsWmSizeFinished);
    connect(m_appStackList, &AdbCommand::finished, this, &MirrorPage::onAppStackListFinished);
    connect(m_appMoveTask, &AdbCommand::finished, this, &MirrorPage::onAppMoveTaskFinished);
    connect(m_appMoveVerify, &AdbCommand::finished, this, &MirrorPage::onTaskMoveVerified);

    // 第一阶段只观察任务集合，不搬移任务。
    m_taskWatchTimer = new QTimer(this);
    m_taskWatchTimer->setInterval(kTaskWatchIntervalMs);
    connect(m_taskWatchTimer, &QTimer::timeout, this, &MirrorPage::pollTaskWatch);
    connect(m_taskWatchCommand, &AdbCommand::finished, this, &MirrorPage::onTaskWatchFinished);
    connect(m_smallWindowIdentityProbe, &AdbCommand::finished, this,
            &MirrorPage::onSmallWindowIdentityProbeFinished);
    connect(m_smallWindowResizeCommand, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString& errorMessage) {
                const int taskId = m_smallWindowResizeActiveTask;
                const QSize size = m_smallWindowResizeActiveSize;
                const bool amFailure = output.contains(QLatin1String("Exception"))
                                       || output.contains(QLatin1String("Error:"));
                if (!ok || amFailure)
                {
                    const QString detail = !errorMessage.trimmed().isEmpty()
                        ? errorMessage.trimmed() : output.trimmed();
                    log(LogLevel::Warn, QCoreApplication::translate(
                            "rs4a", "小窗适配：调整任务 %1 失败：%2").arg(taskId).arg(detail));
                }
                else
                {
                    log(QCoreApplication::translate(
                            "rs4a", "小窗适配：已将任务 %1 调整为 %2x%3")
                            .arg(taskId).arg(size.width()).arg(size.height()));
                }
                m_smallWindowResizeActiveSerial.clear();
                m_smallWindowResizeActiveTask = 0;
                m_smallWindowResizeActiveSize = QSize();
                QTimer::singleShot(0, this, &MirrorPage::startNextSmallWindowResize);
            });
    // 送进虚拟屏的那条 intent 单独接：它失败必须**弹窗**（见 onAppIntentFinished）。

    // 下面三条是"发出去就不管结果"的一次性命令（在主屏启动 / 强行终止 / 应用设置）。
    // 成功没什么可说的，但**失败必须说出来** —— 否则用户点了没反应，只能猜是没连上、
    // 应用没装，还是命令本身写错了。
    const auto reportFailure = [](const QString& what) {
        return [what](bool ok, const QString&, const QString& errorMessage) {
            if (!ok)
            {
                log(LogLevel::Error, QCoreApplication::translate("rs4a", "%1 失败：%2").arg(what, errorMessage));
            }
        };
    };
    connect(m_appLaunch, &AdbCommand::finished, this, reportFailure(QCoreApplication::translate("rs4a", "在主屏启动")));
    connect(m_appForceStop, &AdbCommand::finished, this, reportFailure(QCoreApplication::translate("rs4a", "强行终止")));

    // 应用图标：线程现在就建好（构造很轻），真正干活要等扫描出列表。
    //
    // 图标本身不在 adb 的接口里，是设备端渲染好、按行流回来的（见 appiconloader.h）。
    // 这里只负责把回来的图按**包名**贴到对应行 —— 不用行号，因为加载期间用户可能
    // 刷新/搜索/切排序（行会整批重建），设备端还可能卸载/安装应用。
    m_iconLoader = new AppIconLoader(this);
    connect(m_iconLoader, &AppIconLoader::iconCached, this,
            [this](const QString& package, const QImage& image) {
                onAppIconReady(package, image, false);
            });
    connect(m_iconLoader, &AppIconLoader::iconReady, this,
            [this](const QString& package, const QImage& image) {
                onAppIconReady(package, image, true);
            });
    connect(m_iconLoader, &AppIconLoader::failed, this, [this](const QString& reason) {
        // 只警告、不动主链：没有图标的应用列表照样能用。
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "应用图标不可用：%1（应用列表不受影响）").arg(reason));
        TaskBus::instance()->finish(QStringLiteral("icons"), false, reason);

        // 断开导致的失败交给统一出口（8 秒去重，只会有一条提示）；
        // 其他原因（旧 jar、超时）不弹红条 —— 图标是锦上添花，不值得打断用户。
        reportDeviceLostIfAny(reason, appAdbSerial());

        // 一个都没拿到：别在每行前面留一个空坑，把整列收掉。下次刷新会重试。
        if (m_appIcons.isEmpty() && !m_iconSlotHidden)
        {
            m_iconSlotHidden = true;
            rebuildAppRows();
        }
    });
    connect(m_iconLoader, &AppIconLoader::finished, this,
            [this](int fresh, qint64 elapsedMs) {
                if (fresh > 0)
                {
                    log(QCoreApplication::translate("rs4a", "应用图标：本轮导出 %1 个，耗时 %2 ms")
                            .arg(fresh)
                            .arg(elapsedMs));
                }
                TaskBus::instance()->finish(QStringLiteral("icons"), true,
                                            QCoreApplication::translate("rs4a", "%1 个图标，%2 ms")
                                                .arg(fresh)
                                                .arg(elapsedMs));
            });

    // 主题切换时重建应用行：包名用的是弱化色，颜色取自 ElaTheme，不重建就跟不上主题。
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        if (!m_apps.isEmpty())
        {
            rebuildAppRows();
        }
    });

    // 屏幕控制挂“已连接”（HomePage → SessionBus），不是桌面是否启动。
    auto* bus = SessionBus::instance();
    connect(bus, &SessionBus::screenControlChanged, this, &MirrorPage::onScreenControlChanged);
    connect(bus, &SessionBus::deviceConnectedChanged, this, &MirrorPage::onDeviceConnectedChanged);
    connect(bus, &SessionBus::smallWindowCompatChanged, this,
            [this] { refreshSmallWindowCompatDisplays(); });
    // 设备掉线（不论是谁先发现的：设备树监听、扫描/投屏失败）：立即清空应用列表。
    // 和"操作后检测到设备掉线"走同一个出口（SessionBus::deviceLost），保证两条路一致。
    connect(bus, &SessionBus::deviceLost, this,
            [this](const QString& serial, const QString&) {
                if (serial.isEmpty() || serial == m_appSerial || serial == appAdbSerial())
                {
                    retargetDevice(QString());
                }
            });
    // “连接到设备”页换设备 / 清空：立刻作废旧列表并按新目标重扫。
    //
    // 这是"切了设备、点刷新还是旧设备"的正解：刷新只负责发起扫描，
    // 真正决定打给哪台的是 appAdbSerial()/startAppScan() 里的目标规则；
    // 这里补的是"目标变了要主动作废，而不是等用户去点刷新"。
    connect(bus, &SessionBus::selectedSerialChanged, this, [this](const QString& serial) {
        auto* conn = SessionBus::instance()->connection();
        const bool replaceConnection = conn && conn->isActive() && conn->serial() != serial;
        if (replaceConnection || (!m_appSerial.isEmpty() && m_appSerial != serial)) {
            m_launchAfterConnect = false;
            m_pendingAppAction = PendingAppAction::None;
            m_pendingAppActionApp = {};
            m_pendingAppActionShortcut = {};
            log(QCoreApplication::translate("rs4a", "切换设备：关闭旧设备投屏会话，应用列表改为 %1")
                .arg(serial.isEmpty() ? QCoreApplication::translate("rs4a", "(无)") : serial));
            if (m_session) m_session->stop();
            const QList<AppDisplay> displays = m_appDisplays;
            for (const auto& display : displays) display.session->stop();
            if (replaceConnection) conn->stop();
        }
        retargetDevice(serial);
    });
    // 退出前的全局收尾：把投屏窗口关掉。
    connect(bus, &SessionBus::shutdownRequested, this, &MirrorPage::onShutdownRequested);
    // 构造时通道可能已经就绪（用户先连上再切到本页）。
    onScreenControlChanged(bus->hasScreenControl());
    onDeviceConnectedChanged(bus->deviceConnected());
}

bool MirrorPage::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::FocusIn) {
        if (auto* button = qobject_cast<QWidget*>(watched)) {
            for (QWidget* parent = button->parentWidget(); parent; parent = parent->parentWidget()) {
                if (auto* scroll = qobject_cast<QScrollArea*>(parent)) {
                    scroll->ensureWidgetVisible(button, 12, 12);
                    break;
                }
            }
        }
    }
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        auto* button = qobject_cast<QWidget*>(watched);
        if (button && key->modifiers() == Qt::NoModifier &&
            (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down)) {
            QList<QWidget*> column;
            for (auto* candidate : findChildren<ElaPushButton*>(button->objectName())) {
                if (candidate->isVisible() && candidate->isEnabled()) column.append(candidate);
            }
            const int index = column.indexOf(button);
            const int next = index + (key->key() == Qt::Key_Up ? -1 : 1);
            if (index >= 0 && next >= 0 && next < column.size()) {
                column[next]->setFocus(Qt::TabFocusReason);
            } else if (index == 0 && key->key() == Qt::Key_Up) {
                ui->lineAppSearch->setFocus(Qt::TabFocusReason);
            }
            return true;
        }
    }
    return ElaScrollPage::eventFilter(watched, event);
}

MirrorPage::~MirrorPage()
{
    delete ui;
}

void MirrorPage::initButtonColors()
{
    // 启动是主操作，走 Ela 的主题强调色。
    // 用 ElaThemeColor(...) 而非字面量：运行期改强调色后重新调用本函数即可刷新。
    Utils::setBtnHighlightedColor(ui->btLaunchDesktop);
}

void MirrorPage::initRefreshButton()
{
    const QString iconFamily = pickIconFamily();
    if (iconFamily.isEmpty())
    {
        // 一个图标字体都没装：保留 .ui 里的“刷新”二字，不显示豆腐块。
        return;
    }

    QFont iconFont(iconFamily);
    iconFont.setPixelSize(15);
    ui->btRefreshApps->setFont(iconFont);
    ui->btRefreshApps->setText(QString(QChar(kGlyphRefresh)));

    ui->btRefreshApps->setToolTip(QCoreApplication::translate("rs4a", "刷新 (Ctrl+R)"));
    ui->btRefreshApps->setAccessibleName(QCoreApplication::translate("rs4a", "刷新"));

    // 方形图标，和 ElaPushButton 固定的 38px 行高对齐。
    ui->btRefreshApps->setFixedWidth(38);
}

void MirrorPage::initAppSortButton()
{
    const QString iconFamily = pickIconFamily();
    if (!iconFamily.isEmpty())
    {
        QFont iconFont(iconFamily);
        iconFont.setPixelSize(15);
        ui->btSortApps->setFont(iconFont);
        ui->btSortApps->setText(QString(QChar(kGlyphSort)));
    }
    // 没装图标字体时保留 .ui 里的“排序”二字，不至于变成方块。

    ui->btSortApps->setFixedWidth(38);
    ui->btSortApps->setToolTip(sortMenuTooltip());
    ui->btSortApps->setAccessibleName(QCoreApplication::translate("rs4a", "排序"));
}

QString MirrorPage::sortMenuTooltip() const
{
    QString key;
    switch (AppConfig::appSortKey)
    {
    case AppConfig::AppSortKey::Package:
        key = QCoreApplication::translate("rs4a", "包名");
        break;
    case AppConfig::AppSortKey::SystemFirst:
        key = QCoreApplication::translate("rs4a", "系统应用优先");
        break;
    case AppConfig::AppSortKey::Name:
        key = QCoreApplication::translate("rs4a", "名称");
        break;
    }
    return QCoreApplication::translate("rs4a", "排序：%1（%2）")
        .arg(key, AppConfig::appSortDescending ? QCoreApplication::translate("rs4a", "递减")
                                               : QCoreApplication::translate("rs4a", "递增"));
}

void MirrorPage::showAppSortMenu()
{
    // 与行尾“更多”菜单同样用 popup() 而不是 exec()：不跑嵌套事件循环。
    auto* menu = new ElaMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    // 排序键单选：菜单里只给勾选项，不在按钮上做 checked（那颗按钮不是开关）。
    const auto addKey = [this, menu](const QString& text, AppConfig::AppSortKey key) {
        QAction* action = menu->addAction(text);
        action->setCheckable(true);
        action->setChecked(AppConfig::appSortKey == key);
        connect(action, &QAction::triggered, this, [this, key]() {
            AppConfig::appSortKey = key;
            AppConfig::save();
            updateAppSortUi();
        });
    };

    // 顺序照资源管理器：先排序依据，分隔线，再递增/递减。
    addKey(QCoreApplication::translate("rs4a", "名称"), AppConfig::AppSortKey::Name);
    addKey(QCoreApplication::translate("rs4a", "包名"), AppConfig::AppSortKey::Package);
    addKey(QCoreApplication::translate("rs4a", "系统应用优先"), AppConfig::AppSortKey::SystemFirst);

    menu->addSeparator();

    const auto addOrder = [this, menu](const QString& text, bool descending) {
        QAction* action = menu->addAction(text);
        action->setCheckable(true);
        action->setChecked(AppConfig::appSortDescending == descending);
        connect(action, &QAction::triggered, this, [this, descending]() {
            AppConfig::appSortDescending = descending;
            AppConfig::save();
            updateAppSortUi();
        });
    };
    addOrder(QCoreApplication::translate("rs4a", "递增"), false);
    addOrder(QCoreApplication::translate("rs4a", "递减"), true);

    menu->popup(ui->btSortApps->mapToGlobal(QPoint(0, ui->btSortApps->height())));
}

void MirrorPage::updateAppSortUi()
{
    ui->btSortApps->setToolTip(sortMenuTooltip());
    rebuildAppRows();
}

void MirrorPage::initScreenDrawer()
{
    // ElaDrawerArea 构造函数里已经自建了布局（ElaDrawerArea.cpp:15-21），
    // header / 内容只能走 setDrawerHeader / addDrawer，所以整段在 C++ 里建，
    // .ui 只留一个占位 —— 避免 Designer 存盘时乱加 layout / 改坏头文件大小写。

    m_drawerScreen = new ElaDrawerArea(m_content);

    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(12, 12, 0, 12);
    auto* screenTitle = new ElaText(QCoreApplication::translate("rs4a", "屏幕"), 15);
    screenTitle->setWordWrap(false);
    headerLayout->addWidget(screenTitle);
    headerLayout->addStretch();

    auto* body = new QWidget;
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(12, 12, 12, 12);
    bodyLayout->addStretch();
    auto* keepPhysOffLabel = new ElaText(QCoreApplication::translate("rs4a", "保持物理屏幕熄灭"), 15);
    keepPhysOffLabel->setWordWrap(false);
    bodyLayout->addWidget(keepPhysOffLabel);
    m_swKeepPhysScreenOff = new ElaToggleSwitch;
    m_swKeepPhysScreenOff->setIsToggled(SessionBus::instance()->keepPhysScreenOff());
    bodyLayout->addWidget(m_swKeepPhysScreenOff);

    m_btScreenOn = new ElaPushButton(QCoreApplication::translate("rs4a", "亮屏"));
    bodyLayout->addWidget(m_btScreenOn);

    m_btScreenOff = new ElaPushButton(QCoreApplication::translate("rs4a", "熄屏"));
    bodyLayout->addWidget(m_btScreenOff);

    m_drawerScreen->setDrawerHeader(header);
    m_drawerScreen->addDrawer(body);

    // 用抽屉替换 .ui 里的占位。
    const int index = ui->layRoot->indexOf(ui->placeholderScreen);
    ui->layRoot->removeWidget(ui->placeholderScreen);
    ui->placeholderScreen->deleteLater();
    ui->placeholderScreen = nullptr;
    ui->layRoot->insertWidget(index, m_drawerScreen);

    connect(m_btScreenOn, &ElaPushButton::clicked, this, &MirrorPage::onScreenOnClicked);
    connect(m_btScreenOff, &ElaPushButton::clicked, this, &MirrorPage::onScreenOffClicked);
    connect(m_swKeepPhysScreenOff, &ElaToggleSwitch::toggled, this,
            [](bool checked) { SessionBus::instance()->setKeepPhysScreenOff(checked); });

    updateScreenControls();
    updateLaunchEnabled();
}

void MirrorPage::updateScreenControls()
{
    // 挂的是 HomePage“已连接”的控制通道，不是桌面是否启动。
    const bool usable = SessionBus::instance()->hasScreenControl();

    const QString noSession =
        QCoreApplication::translate("rs4a", "需要先在“连接到设备”页连上设备：屏幕控制走的是那条会话的控制通道。");

    // 两个按钮永远都在，不做形态切换。
    //
    // “亮屏 / 熄屏”注入的是**确定性**的 KEYCODE_WAKEUP / SLEEP，控制**逻辑电源态**
    // ——也就是投屏画面的亮灭。物理屏会不会跟着亮，取决于上面那个开关有没有把服务端的
    // keepDisplayPowerOff 置上。两者叠加的效果（开关开着时"只闪一下"）见 scrcpyprotocol.h。
    m_btScreenOn->setEnabled(true);
    m_btScreenOn->setToolTip(
        usable ? QCoreApplication::translate("rs4a", "让设备醒过来（KEYCODE_WAKEUP），投屏画面恢复。\n"
                                "“保持物理屏幕熄灭”关着时，物理屏也一起亮；\n"
                                "开着时物理屏只会闪一下、保持熄灭。")
               : noSession);

    m_btScreenOff->setEnabled(true);
    m_btScreenOff->setToolTip(
        usable ? QCoreApplication::translate("rs4a", "让设备睡下去（KEYCODE_SLEEP），投屏画面随之变黑。\n"
                                "这是真睡，编码器会停帧 —— 想“屏黑但投屏还在”"
                                "请用上面那个开关。")
               : noSession);
}

void MirrorPage::updateLaunchEnabled()
{
    const bool busy = m_session != nullptr;

    // “启动”**不再因为"未连接"而灰置** —— 它的语义已经改成"连接 + 投屏"：
    // 没连就先请求 HomePage 建会话，连上后自动开始投屏。
    // 唯一禁用的情形是本页已经有一路在投（原型阶段只支持一路）。
    ui->btLaunchDesktop->setEnabled(!busy);

    if (busy)
    {
        ui->btLaunchDesktop->setToolTip(
            QCoreApplication::translate("rs4a", "已经在投屏了。原型阶段一次只支持一路，先关掉现有窗口。"));
        return;
    }

    const bool connected = SessionBus::instance()->deviceConnected();
    const bool pending = m_launchAfterConnect;
    ui->btLaunchDesktop->setToolTip(
        pending ? QCoreApplication::translate("rs4a", "正在建立连接，连上后会自动开始投屏…")
                : connected ? QCoreApplication::translate("rs4a", "开始投屏（设备已连接）。")
                            : QCoreApplication::translate("rs4a", "连接设备并开始投屏。\n"
                                             "会在“连接到设备”页建会话，连上后自动投屏；\n"
                                             "成功后下方的屏幕控件也会随之可用。"));
}


void MirrorPage::onScreenOnClicked()
{
    // 注入 KEYCODE_WAKEUP：让设备醒过来，投屏画面恢复。
    //
    // 物理屏会不会跟着亮，取决于“保持物理屏幕熄灭”那个开关：
    // 开着时服务端的 keepDisplayPowerOff 会把面板在 200ms 后压回去（只闪一下），
    // 这正是"物理屏保持熄灭、投屏照常"要的效果。
    if (!SessionBus::instance()->wakeDevice())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "亮屏被忽略：设备尚未连接或控制通道未就绪"));
    }
}

void MirrorPage::onScreenOffClicked()
{
    // 注入 KEYCODE_SLEEP：设备真睡下去，投屏画面随之变黑（编码器停帧）。
    if (!SessionBus::instance()->sleepDevice())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "熄屏被忽略：设备尚未连接或控制通道未就绪"));
    }
}

void MirrorPage::onScreenControlChanged(bool /*available*/)
{
    updateScreenControls();
}

void MirrorPage::onDeviceConnectedChanged(bool connected)
{
    if (!connected)
    {
        if (m_appWmSize->isRunning())
        {
            m_appWmSize->cancel();
            log(LogLevel::Warn, QCoreApplication::translate("rs4a", "设备连接已结束，取消分辨率查询和待启动的应用"));
        }
        if (m_appStackList->isRunning())
        {
            m_appStackList->cancel();
            log(LogLevel::Warn, QCoreApplication::translate("rs4a", "设备连接已结束，取消主屏任务查询和待启动的应用"));
        }
        m_stackListPackage.clear();
        m_stackListLabel.clear();
        m_stackListTitle.clear();
        m_wmSizeRequestSerial.clear();
        m_pendingAppPackage.clear();
        m_pendingAppTitle.clear();
        m_pendingAppIntent.clear();
        m_pendingAppLabel.clear();
        m_deviceSize = QSize();
        m_deviceSizeSerial.clear();
        if (m_smallWindowIdentityProbe)
        {
            m_smallWindowIdentityProbe->cancel();
        }
        m_smallWindowIdentitySerial.clear();
        m_smallWindowDeviceInfo = {};
        m_smallWindowIdentityPending = false;
        m_smallWindowIdentityLoaded = false;
        m_smallWindowIdentityMatched = false;
        m_smallWindowInitialResizeSent.clear();
        m_smallWindowResizeQueue.clear();
        m_pendingDisplayLaunches.clear();
        if (m_smallWindowResizeCommand && m_smallWindowResizeCommand->isRunning())
        {
            m_smallWindowResizeCommand->cancel();
        }
        m_smallWindowResizeActiveSerial.clear();
        m_smallWindowResizeActiveTask = 0;
        m_smallWindowResizeActiveSize = QSize();
    }

    // 先对齐"当前设备"：会话连上/断开都可能让目标变成另一台。
    //
    //   连上   → 会话那台就是实打实在用的，列表应跟着它（可能和之前扫描的那台不同）；
    //   断开   → 回落到“连接到设备”页的选择；选择还是原来那台就不动列表。
    const QString activeSerial =
        (connected && SessionBus::instance()->connection())
            ? SessionBus::instance()->connection()->serial()
            : QString();
    const QString desired = activeSerial.isEmpty()
                                ? SessionBus::instance()->selectedSerial()
                                : activeSerial;
    if (!desired.isEmpty() && desired != m_appSerial)
    {
        retargetDevice(desired);
    }
    if (connected && !desired.isEmpty())
    {
        ensureSmallWindowIdentity(desired);
    }

    // “启动”在未连接时请求过建会话：连上后把投屏接着起起来（这就是"连接 + 投屏"）。
    if (connected && m_launchAfterConnect && !m_session && Scrcpy::hasVideoDecoder())
    {
        m_launchAfterConnect = false;
        log(QCoreApplication::translate("rs4a", "连接已就绪，开始投屏。"));
        startMirrorSession();
    }
    else if (connected && m_pendingAppAction != PendingAppAction::None)
    {
        const PendingAppAction action = m_pendingAppAction;
        const DeviceApp app = m_pendingAppActionApp;
        const AppShortcut shortcut = m_pendingAppActionShortcut;
        m_pendingAppAction = PendingAppAction::None;
        m_pendingAppActionApp = {};
        m_pendingAppActionShortcut = {};

        if (action == PendingAppAction::Launch)
        {
            launchAppInVirtualDisplay(app);
        }
        else if (action == PendingAppAction::Settings)
        {
            openAppSettings(app);
        }
        else if (action == PendingAppAction::Shortcut)
        {
            openShortcut(app, shortcut);
        }
    }
    else if (!connected && !m_session)
    {
        // 没连上 / 掉线了：别把"待启动"一直挂着，否则以后随便一次连上都会突然弹窗口。
        m_launchAfterConnect = false;
        m_pendingAppAction = PendingAppAction::None;
        m_pendingAppActionApp = {};
        m_pendingAppActionShortcut = {};
    }

    updateLaunchEnabled();
}

void MirrorPage::onShutdownRequested()
{
    if (m_session)
    {
        log(QCoreApplication::translate("rs4a", "退出中：关闭投屏窗口…"));
        m_session->stop(); // teardown 会关窗口 / 解码器 / 连接
    }

    // 先把列表拷一份：每一路 stop() 都会**同步**经 onAppSessionFinished 改 m_appDisplays，
    // 直接遍历原列表会在半路失效。拷贝里存的是裸指针，被摘掉的那些对象还活着（deleteLater）。
    const QList<AppDisplay> displays = m_appDisplays;
    for (const AppDisplay& display : displays)
    {
        log(QCoreApplication::translate("rs4a", "退出中：关闭应用虚拟屏窗口…"));
        display.session->stop();
    }
}

void MirrorPage::onLaunchDesktopClicked()
{
    // 先问画面链路缺不缺解码器 —— 那是另一类失败，和"连没连上"分开说。
    if (!Scrcpy::hasVideoDecoder())
    {
        const QString hint = QCoreApplication::translate("rs4a", 
            "未找到 FFmpeg 解码库，无法解码画面。\n"
            "Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，"
            "再以 -DFFMPEG_ROOT=<msys2>/ucrt64 重新 configure。");
        notifyError(this, QCoreApplication::translate("rs4a", "画面解码不可用"), hint);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "启动桌面投屏失败：%1").arg(hint));
        return;
    }

    if (m_session)
    {
        // 原型阶段只支持一路。与其默默再开一个窗口，不如明说。
        notifyError(this, QCoreApplication::translate("rs4a", "已在投屏"),
                    QCoreApplication::translate("rs4a", "原型阶段一次只支持一路，请先关掉现有的投屏窗口。"));
        return;
    }

    // 已连接 → 直接投屏。
    if (SessionBus::instance()->deviceConnected() && startMirrorSession())
    {
        return;
    }

    // 没连接 → 这一步就是"连接 + 投屏"里的连接：请 HomePage 建会话，
    // 连上后由 onDeviceConnectedChanged() 接着把投屏起起来。
    m_launchAfterConnect = true;
    log(QCoreApplication::translate("rs4a", "启动投屏：尚未连接，先请求建立会话…"));
    SessionBus::instance()->requestConnect();
    updateLaunchEnabled();
}

bool MirrorPage::startMirrorSession()
{
    // 复用“启动”建立的那条**持久连接**，不另开会话。
    //
    // ⚠️ 这里曾经是 `m_session->start(serial, params)` —— 那会再开一条 scrcpy 会话。
    //    而设备端**同时只能有一个采集会话**：第二条 server 去建 ScreenCapture 时
    //    显示/编码器已被第一条占住，它直接 `Aborted`（实测 exit=134 = SIGABRT）：
    //
    //        [14:03:48] 启动设备端 server…
    //        [14:03:49] [server] Aborted
    //        [14:03:49] ✗ 设备端 server 结束（exit=134）
    //
    //    所以“启动”的两条路径分工是：建立连接（持久）走 HomePage，
    //    画面只是**挂到那条连接上**看帧而已。
    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn || !SessionBus::instance()->deviceConnected())
    {
        return false;
    }

    m_session = new MirrorSession(this);
    connect(m_session, &MirrorSession::logMessage, this,
            [](const QString& line) { log(line); });
    connect(m_session, &MirrorSession::finished, this, &MirrorPage::onSessionFinished);

    log(QCoreApplication::translate("rs4a", "启动桌面投屏：复用已连接会话 %1").arg(conn->serial()));

    // attach 失败时会同步走 fail() → finished → onSessionFinished，把 m_session 收掉；
    // 所以这里不能无条件再 delete 一次，得看它还在不在。
    const bool ok = m_session->attach(conn);
    if (!ok && m_session)
    {
        m_session->deleteLater();
        m_session = nullptr;
    }

    if (ok)
    {
        // 声音开关现在由 AudioRouter 按窗口数统一管理，这里不再单独解静音。
    }

    updateLaunchEnabled();
    return ok;
}

void MirrorPage::onSessionFinished(const QString& reason)
{
    // 声音开关由 AudioRouter 在会话 teardown 时按窗口数配平，这里不再单独静音。

    if (m_session)
    {
        // 会话可能正是在自己的信号回调栈上被结束的，所以用 deleteLater 而不是 delete。
        m_session->deleteLater();
        m_session = nullptr;
    }

    updateLaunchEnabled();

    // 正常停止（reason 为空）只走日志，不打扰；出错才弹提示。
    if (!reason.isEmpty())
    {
        // 设备断开时**不弹红条**：统一交给 SessionBus 的“设备已断开”那一条。
        // 同一个窗口里 Toast 只留一条，两条会互相顶掉 —— 实测就是黄色警告刚冒出来
        // 就被这条红条替换掉了，用户根本看不到"设备已断开"。
        if (!reportDeviceLostIfAny(reason, appAdbSerial()))
        {
            notifyError(this, QCoreApplication::translate("rs4a", "投屏结束"), reason);
        }
    }
}

void MirrorPage::onAppSessionFinished(MirrorSession* session, const QString& reason)
{
    // 只摘掉**这一路**：桌面那路（m_session）不归这里管，别的应用那几路也不该被牵连。
    QString package;
    for (int i = 0; i < m_appDisplays.size(); ++i)
    {
        if (m_appDisplays.at(i).session != session)
        {
            continue;
        }

        package = m_appDisplays.at(i).package;

        // 该屏上还没执行的小窗适配 resize 请求一并作废。
        const int closingDisplayId = m_appDisplays.at(i).displayId;
        const QString closingSerial = m_appDisplays.at(i).session->serial();
        const auto closingWatch = m_taskWatch.constFind(closingDisplayId);
        if (closingWatch != m_taskWatch.cend())
        {
            for (int id : closingWatch->ids)
            {
                m_smallWindowInitialResizeSent.remove(id);
            }
            for (int pos = m_smallWindowResizeQueue.size() - 1; pos >= 0; --pos)
            {
                const SmallWindowResizeRequest& request = m_smallWindowResizeQueue.at(pos);
                if (request.serial == closingSerial
                    && closingWatch->ids.contains(request.taskId))
                {
                    m_smallWindowResizeQueue.removeAt(pos);
                }
            }
        }

        // 同 onSessionFinished()：回调可能就在会话自己的信号栈上，用 deleteLater。
        m_appDisplays.at(i).session->deleteLater();
        // 显示屏 id 可能被复用，结束时丢弃对应快照。
        m_taskWatch.remove(closingDisplayId);
        ++m_taskWatchGeneration;
        // 补开的窗口没起来（或已被关掉）：它那个任务不再算"正在搬"，
        // 否则任务留在原屏上时，同一条根任务再也等不到第二次判断。
        if (m_appDisplays.at(i).taskId > 0)
        {
            m_forkingTasks.remove(m_appDisplays.at(i).taskId);
        }
        m_appDisplays.removeAt(i);
        break;
    }

    // 可能的最后一路已经关了：巡检该停了（updateTaskWatch 会自己判断）。
    updateTaskWatch();
    startNextTaskMove();

    if (!reason.isEmpty())
    {
        // 同 onSessionFinished()：设备整体断开时只留一条统一警告，不在这里按窗口弹红条。
        if (!reportDeviceLostIfAny(reason, appAdbSerial()))
        {
            // 带上包名：同时开着好几路时，"某一窗结束了"不说清是哪个等于没说。
            notifyError(this, QCoreApplication::translate("rs4a", "应用虚拟屏结束"),
                        package.isEmpty() ? reason
                                          : QStringLiteral("%1：%2").arg(package, reason));
        }
    }
}

MirrorSession* MirrorPage::appDisplayFor(const QString& key) const
{
    for (const AppDisplay& display : m_appDisplays)
    {
        if (display.key == key)
        {
            return display.session;
        }
    }
    return nullptr;
}

void MirrorPage::ensureSmallWindowIdentity(const QString& serial)
{
    if (serial.isEmpty() || !m_smallWindowIdentityProbe)
    {
        return;
    }
    if (m_smallWindowIdentitySerial == serial
        && (m_smallWindowIdentityPending || m_smallWindowIdentityLoaded))
    {
        return;
    }
    m_smallWindowIdentitySerial = serial;
    m_smallWindowDeviceInfo = {};
    m_smallWindowIdentityPending = true;
    m_smallWindowIdentityLoaded = false;
    m_smallWindowIdentityMatched = false;
    m_smallWindowIdentityProbe->start(
        {QStringLiteral("-s"), serial, QStringLiteral("shell"),
         SmallWindowCompat::probeCommand()});
}

bool MirrorPage::smallWindowMatchesForSerial(const QString& serial) const
{
    return m_smallWindowIdentityLoaded && m_smallWindowIdentityMatched
           && !serial.isEmpty() && m_smallWindowIdentitySerial == serial;
}

void MirrorPage::refreshSmallWindowCompatDisplays()
{
    if (m_smallWindowIdentityLoaded && !m_smallWindowIdentitySerial.isEmpty())
    {
        m_smallWindowIdentityMatched =
            !m_smallWindowDeviceInfo.isEmpty()
            && SmallWindowCompat::matchesDevice(m_smallWindowDeviceInfo);
    }
    else
    {
        m_smallWindowIdentityMatched = false;
    }
    bool activate = false;
    for (AppDisplay& display : m_appDisplays)
    {
        if (display.session
            && display.session->serial() == m_smallWindowIdentitySerial)
        {
            display.smallWindowCompat = m_smallWindowIdentityMatched;
            if (display.smallWindowCompat && display.videoReady && display.displayId > 0)
            {
                activate = true;
            }
        }
    }
    if (activate)
    {
        activateSmallWindowWatch();
    }
}

void MirrorPage::activateSmallWindowWatch()
{
    if (!m_taskWatchTimer || !m_taskWatchTimer->isActive())
    {
        return;
    }
    if (m_taskWatchTimer->interval() != kSmallWindowWatchIntervalMs)
    {
        m_taskWatchTimer->setInterval(kSmallWindowWatchIntervalMs);
    }
    if (!m_taskWatchBusy)
    {
        QTimer::singleShot(0, this, [this] {
            if (m_taskWatchTimer && m_taskWatchTimer->isActive()
                && !m_taskWatchBusy)
            {
                pollTaskWatch();
            }
        });
    }
}

void MirrorPage::onSmallWindowIdentityProbeFinished(bool ok, const QString& output,
                                                    const QString& errorMessage)
{
    m_smallWindowIdentityPending = false;
    if (!ok)
    {
        m_smallWindowDeviceInfo = {};
        m_smallWindowIdentityLoaded = true;
        m_smallWindowIdentityMatched = false;
        log(LogLevel::Warn, QCoreApplication::translate(
                "rs4a", "小窗适配：读取设备信息失败：%1").arg(errorMessage));
        refreshSmallWindowCompatDisplays();
        flushPendingDisplayLaunches();
        return;
    }
    m_smallWindowDeviceInfo = SmallWindowCompat::parseProbe(output);
    m_smallWindowIdentityLoaded = true;
    refreshSmallWindowCompatDisplays();
    if (m_smallWindowIdentityMatched)
    {
        log(QCoreApplication::translate("rs4a", "小窗适配：当前设备匹配目标列表，应用将以小窗模式启动并自动铺满"));
    }
    flushPendingDisplayLaunches();
}

void MirrorPage::flushPendingDisplayLaunches()
{
    const QList<PendingDisplayLaunch> pending = std::exchange(m_pendingDisplayLaunches, {});
    for (const PendingDisplayLaunch& launch : pending)
    {
        if (!SessionBus::instance()->deviceConnected())
        {
            break;
        }
        startAppDisplaySession(launch.package, launch.intentArgs, launch.label, launch.title,
                               launch.moveRootTaskId, launch.forked, launch.sourceDisplayId,
                               launch.shortcutId);
    }
}

void MirrorPage::scheduleSmallWindowResize(const QString& serial, int taskId,
                                           const QSize& size)
{
    if (serial.isEmpty() || taskId <= 0 || !size.isValid()
        || size.width() <= 0 || size.height() <= 0)
    {
        return;
    }
    for (SmallWindowResizeRequest& request : m_smallWindowResizeQueue)
    {
        if (request.serial == serial && request.taskId == taskId)
        {
            request.size = size;
            return;
        }
    }
    if (m_smallWindowResizeActiveSerial == serial
        && m_smallWindowResizeActiveTask == taskId
        && m_smallWindowResizeActiveSize == size)
    {
        return;
    }
    m_smallWindowResizeQueue.append(SmallWindowResizeRequest{serial, taskId, size});
    startNextSmallWindowResize();
}

void MirrorPage::startNextSmallWindowResize()
{
    if (!m_smallWindowResizeCommand || m_smallWindowResizeCommand->isRunning()
        || m_smallWindowResizeQueue.isEmpty())
    {
        return;
    }
    const SmallWindowResizeRequest request = m_smallWindowResizeQueue.takeFirst();
    m_smallWindowResizeActiveSerial = request.serial;
    m_smallWindowResizeActiveTask = request.taskId;
    m_smallWindowResizeActiveSize = request.size;
    m_smallWindowResizeCommand->start(
        {QStringLiteral("-s"), request.serial, QStringLiteral("shell"),
         QStringLiteral("am"), QStringLiteral("task"), QStringLiteral("resize"),
         QString::number(request.taskId), QStringLiteral("0"), QStringLiteral("0"),
         QString::number(request.size.width()), QString::number(request.size.height())});
}

void MirrorPage::updateTaskWatch()
{
    for (const AppDisplay& display : std::as_const(m_appDisplays))
    {
        if (display.displayId > 0 && display.session)
        {
            if (!m_taskWatchTimer->isActive())
            {
                m_taskWatchTimer->setInterval(kTaskWatchIntervalMs);
                m_taskWatchTimer->start();
            }
            return;
        }
    }
    m_taskWatchTimer->stop();
    m_taskWatch.clear();
    m_taskWatchFailureReported = false;
}

void MirrorPage::pollTaskWatch()
{
    // 上一轮还没回来就跳过这一轮：宁可晚一轮，也不要把 adb 命令排成队。
    if (m_taskWatchBusy)
    {
        return;
    }

    const QString serial = appAdbSerial();
    if (serial.isEmpty())
    {
        m_taskWatchTimer->stop();
        return;
    }

    m_taskWatchBusy = true;
    m_taskWatchPollGeneration = m_taskWatchGeneration;
    m_taskWatchCommand->start(QStringList{QStringLiteral("-s"),
                                          serial,
                                          QStringLiteral("shell"),
                                          QStringLiteral("am"),
                                          QStringLiteral("stack"),
                                          QStringLiteral("list")});
}

void MirrorPage::onTaskWatchFinished(bool ok, const QString& output, const QString& errorMessage)
{
    m_taskWatchBusy = false;
    if (!m_taskWatchTimer->isActive() || m_taskWatchPollGeneration != m_taskWatchGeneration)
    {
        return;
    }
    if (!ok)
    {
        if (!m_taskWatchFailureReported)
        {
            log(LogLevel::Warn, QCoreApplication::translate("rs4a", "窗口任务观察失败：%1").arg(errorMessage));
            m_taskWatchFailureReported = true;
        }
        return;
    }

    bool snapshotFailure = false;
    bool fastSmallWindowPoll = false;
    // 候选收集完再动手：开新窗口会往 m_appDisplays 里追加，边遍历边追加会让
    // 上面那个 range-for 的引用失效。
    QList<WindowCandidate> forkRequests;
    QString forkPackage;
    QString forkLabel;
    int forkDisplayId = -1;
    for (const AppDisplay& display : std::as_const(m_appDisplays))
    {
        if (display.displayId <= 0 || !display.session || display.package.isEmpty()
            || display.backgrounding || display.restoring || !display.restoreCandidates.isEmpty())
        {
            continue;
        }
        bool valid = false;
        const QList<DisplayTask> tasks = Utils::parseDisplayTasks(output, display.displayId, &valid);
        if (!valid)
        {
            snapshotFailure = true;
            if (!m_taskWatchFailureReported)
            {
                log(LogLevel::Warn, QCoreApplication::translate("rs4a", "窗口任务观察输出无法解析，保留上次快照"));
                m_taskWatchFailureReported = true;
            }
            continue;
        }
        const auto ambiguous = std::find_if(tasks.cbegin(), tasks.cend(),
                                            [](const DisplayTask& task) {
                                                return task.package.isEmpty();
                                            });
        if (ambiguous != tasks.cend())
        {
            snapshotFailure = true;
            if (!m_taskWatchFailureReported)
            {
                log(LogLevel::Warn, QCoreApplication::translate("rs4a", "窗口任务观察遇到跨包根任务，保留上次快照"));
                m_taskWatchFailureReported = true;
            }
            continue;
        }
        if (display.smallWindowCompat && display.session && display.videoReady
            && display.session->virtualDisplayId() == display.displayId)
        {
            const QSize target = display.session->displaySizeTarget();
            if (target.isValid() && target.width() > 0 && target.height() > 0)
            {
                const QRect fullBounds(QPoint(0, 0), target);
                const QString serial = display.session->serial();
                bool hasTask = false;
                for (const DisplayTask& task : tasks)
                {
                    if (task.id <= 0 || task.package != display.package)
                    {
                        continue;
                    }
                    hasTask = true;
                    if (task.visibilityKnown && !task.visible)
                    {
                        continue;
                    }
                    if (!task.bounds.isValid())
                    {
                        continue;
                    }
                    const bool firstResize =
                        !m_smallWindowInitialResizeSent.contains(task.id);
                    if (task.bounds == fullBounds && !firstResize)
                    {
                        continue;
                    }
                    if (task.bounds != fullBounds)
                    {
                        fastSmallWindowPoll = true;
                    }
                    if (firstResize)
                    {
                        m_smallWindowInitialResizeSent.insert(task.id);
                    }
                    scheduleSmallWindowResize(serial, task.id, target);
                }
                if (!hasTask)
                {
                    fastSmallWindowPoll = true;
                }
            }
        }
        QSet<int> current;
        QHash<int, bool> currentVisibility;
        for (const DisplayTask& task : tasks)
        {
            if (task.package == display.package)
            {
                current.insert(task.id);
                if (task.visibilityKnown)
                {
                    currentVisibility.insert(task.id, task.visible);
                }
            }
        }
        DisplayTaskSnapshot& watch = m_taskWatch[display.displayId];
        const qsizetype previousCount = watch.ids.size();
        const DisplayTaskChanges changes = watch.update(current, currentVisibility);
        if (changes.baseline)
        {
            if (AppConfig::activityEventLog)
            {
                log(QCoreApplication::translate("rs4a", "[D_ACTIVITY] 任务观察基线 display=%1 package=%2 count=%3 ids=[%4]")
                        .arg(display.displayId).arg(display.package).arg(current.size())
                        .arg(formatTaskIds(current)));
            }
            continue;
        }
        if (!changes.added.isEmpty() || !changes.removed.isEmpty())
        {
            if (AppConfig::activityEventLog)
            {
                log(QCoreApplication::translate("rs4a", "[D_ACTIVITY] 任务观察变化 display=%1 package=%2 count=%3->%4 added=[%5] removed=[%6]")
                        .arg(display.displayId).arg(display.package)
                        .arg(previousCount).arg(current.size())
                        .arg(formatTaskIds(changes.added), formatTaskIds(changes.removed)));
            }
        }
        // 已移除的任务从忽略列表中清理，允许该任务 ID 后续复用
        for (int id : changes.removed)
        {
            m_forkIgnoredTasks.remove(id);
            m_smallWindowInitialResizeSent.remove(id);
        }
        if (!changes.becameVisible.isEmpty() || !changes.becameHidden.isEmpty())
        {
            if (AppConfig::activityEventLog)
            {
                log(QCoreApplication::translate("rs4a", "[D_ACTIVITY] 任务可见性变化 display=%1 package=%2 visible=[%3] hidden=[%4]")
                        .arg(display.displayId).arg(display.package)
                        .arg(formatTaskIds(changes.becameVisible), formatTaskIds(changes.becameHidden)));
            }
        }
        for (const WindowCandidate& candidate :
             windowCandidates(changes, watch, m_forkingTasks + m_forkIgnoredTasks))
        {
            if (AppConfig::activityEventLog)
            {
                log(QCoreApplication::translate("rs4a", "[D_ACTIVITY] 窗口候选 display=%1 package=%2 task=%3 %4")
                        .arg(display.displayId).arg(display.package).arg(candidate.taskId)
                        .arg(candidate.kind == WindowCandidate::Kind::Created
                                 ? QCoreApplication::translate("rs4a", "新建") : QCoreApplication::translate("rs4a", "重新激活")));
            }
            if (forkRequests.isEmpty())
            {
                // 一次巡检只创建一路窗口，避免共享迁移状态并发冲突
                forkPackage = display.package;
                forkLabel = display.title;
                forkDisplayId = display.displayId;
                forkRequests.append(candidate);
            }
        }
    }
    if (!snapshotFailure)
    {
        m_taskWatchFailureReported = false;
    }
    if (m_taskWatchTimer)
    {
        const int wantedInterval =
            fastSmallWindowPoll ? kSmallWindowWatchIntervalMs : kTaskWatchIntervalMs;
        if (m_taskWatchTimer->interval() != wantedInterval)
        {
            m_taskWatchTimer->setInterval(wantedInterval);
        }
    }
    for (const WindowCandidate& candidate : std::as_const(forkRequests))
    {
        forkWindowForTask(forkPackage, forkLabel, candidate.taskId, forkDisplayId);
    }
}

void MirrorPage::forkWindowForTask(const QString& package, const QString& label, int taskId,
                                   int sourceDisplayId)
{
    if (taskId <= 0 || package.isEmpty())
    {
        return;
    }
    if (m_forkingTasks.contains(taskId) || m_forkIgnoredTasks.contains(taskId)
        || m_moveTaskId > 0 || m_appMoveTask->isRunning())
    {
        // 已经在这个任务上开过窗口，或另一路正在搬：am display move-stack 的进度
        // 由共享状态跟踪，同时发两条会互相顶掉。
        return;
    }
    if (!AppConfig::syncWindowCreation)
    {
        return;
    }
    if (!SessionBus::instance()->connection() || !SessionBus::instance()->deviceConnected())
    {
        return;
    }

    m_forkingTasks.insert(taskId);
    const QString text = label.isEmpty() ? package : label;
    if (!startAppDisplaySession(package, {}, text, text, taskId, true, sourceDisplayId))
    {
        m_forkingTasks.remove(taskId);
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "为应用 %1 创建窗口失败（任务 ID：%2）").arg(package).arg(taskId));
        return;
    }
    log(QCoreApplication::translate("rs4a", "为应用 %1 创建独立投屏窗口（任务 ID：%2）").arg(package).arg(taskId));
}

void MirrorPage::onAppDisplayIdReady(MirrorSession* session, int displayId)
{
    for (AppDisplay& display : m_appDisplays)
    {
        if (display.session != session)
        {
            continue;
        }

        const bool firstReport = display.displayId < 0;
        display.displayId = displayId;
        if (firstReport)
        {
            ++m_taskWatchGeneration;
            log(AppConfig::syncWindowCreation ? LogLevel::Info : LogLevel::Warn,
                QCoreApplication::translate("rs4a", "窗口任务观察已启用；%1")
                    .arg(AppConfig::syncWindowCreation
                             ? QCoreApplication::translate("rs4a", "自动补窗已开启")
                             : QCoreApplication::translate("rs4a", "自动补窗已关闭，新窗口留在原窗口")));
        }
        updateTaskWatch();
        if (display.smallWindowCompat && display.videoReady)
        {
            activateSmallWindowWatch();
        }

        if (!display.restoreCandidates.isEmpty()) {
            if (!display.videoReady) return;
            if (!display.restoring) {
                display.restoring = true;
                restoreAppSession(session, displayId);
            }
            return;
        }
        if (display.moveRootTaskId > 0)
        {
            startNextTaskMove();
            return;
        }

        if (display.pendingIntent.isEmpty())
        {
            m_intentLabel = display.label.isEmpty() ? display.package : display.label;
            log(QCoreApplication::translate("rs4a", "在虚拟屏 %1 启动 %2")
                    .arg(displayId)
                    .arg(display.package));
            return;
        }

        // 先把欠账取出来清掉再发：发失败也不该无限重试（一次 intent 而已），
        // 而且清掉能防止将来重复收到同一个 id 时又发一遍。
        const QStringList intent = display.pendingIntent;
        display.pendingIntent.clear();
        session->setVirtualBackTarget(
            backTargetPackage(display.package, intent));

        // 启动回调携带请求标签，避免并行启动时混淆错误来源。
        m_intentLabel = display.label;

        log(QCoreApplication::translate("rs4a", "在虚拟屏 %1 上启动 Intent：%2")
                .arg(displayId)
                .arg(intent.join(QLatin1Char(' '))));

        AppLaunch::Request request;
        request.adb = AppConfig::adbPath;
        request.serial = session->serial();
        request.package = display.package;
        request.shortcutId = display.shortcutId;
        request.intent = intent;
        request.display = displayId;
        request.windowingMode = display.launchWindowingMode;
        request.allowRoot = AppConfig::rootShortcutLaunch;
        const QString launchLabel = display.label;
        AppLaunch::Job::start(request, session, [this, launchLabel](const AppLaunch::Result& result) {
            m_intentLabel = launchLabel;
            log(QCoreApplication::translate("rs4a", "启动后端：%1").arg(result.backend == AppLaunch::Backend::Root ? "Root" : result.backend == AppLaunch::Backend::Companion ? "APK" : "Shell"));
            onAppIntentFinished(result.outcome == AppLaunch::Outcome::Started, result.detail,
                                result.outcome == AppLaunch::Outcome::Started ? QString() : result.detail);
        });
        return;
    }
}

void MirrorPage::onAppVideoReady(MirrorSession* session)
{
    for (AppDisplay& display : m_appDisplays)
    {
        if (display.session == session)
        {
            display.videoReady = true;
            if (display.smallWindowCompat && display.displayId > 0)
            {
                activateSmallWindowWatch();
            }
            if (!display.restoreCandidates.isEmpty() && display.displayId > 0) {
                onAppDisplayIdReady(session, display.displayId);
                return;
            }
            startNextTaskMove();
            return;
        }
    }
}

void MirrorPage::startNextTaskMove()
{
    if (m_moveTaskId > 0 || m_appMoveTask->isRunning() || m_appMoveVerify->isRunning())
    {
        return;
    }
    for (AppDisplay& display : m_appDisplays)
    {
        if (!display.session || display.displayId <= 0 || !display.videoReady
            || display.moveRootTaskId <= 0 || display.restoring || display.backgrounding
            || !display.restoreCandidates.isEmpty())
        {
            continue;
        }
        m_moveSession = display.session;
        m_movePackage = display.package;
        m_moveLabel = display.label.isEmpty() ? display.package : display.label;
        m_moveTaskId = display.moveRootTaskId;
        log(QCoreApplication::translate("rs4a", "检查 root task %1 是否仍在 display %2…")
                .arg(m_moveTaskId).arg(display.sourceDisplayId));
        m_appMoveVerify->start({QStringLiteral("-s"), display.session->serial(),
                                QStringLiteral("shell"), QStringLiteral("am"),
                                QStringLiteral("stack"), QStringLiteral("list")});
        return;
    }
}

void MirrorPage::onTaskMoveVerified(bool ok, const QString& output, const QString& errorMessage)
{
    MirrorSession* session = m_moveSession.data();
    AppDisplay* target = nullptr;
    for (AppDisplay& display : m_appDisplays)
    {
        if (display.session == session && display.moveRootTaskId == m_moveTaskId)
        {
            target = &display;
            break;
        }
    }
    bool valid = false;
    QList<DisplayTask> tasks;
    if (ok && target)
    {
        tasks = Utils::parseDisplayTasks(output, target->sourceDisplayId, &valid);
    }
    if (!target || !valid
        || !canMoveDisplayTask(tasks, m_moveTaskId, m_movePackage, target->sourceDisplayId > 0))
    {
        const QString detail = !ok ? errorMessage
            : !target ? QCoreApplication::translate("rs4a", "目标窗口已关闭")
            : !valid ? QCoreApplication::translate("rs4a", "无法解析来源屏幕任务")
                     : QCoreApplication::translate("rs4a", "任务已不在来源屏幕或不可见");
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "取消搬移 task %1：%2").arg(m_moveTaskId).arg(detail));
        if (m_forkingTasks.contains(m_moveTaskId))
        {
            m_forkIgnoredTasks.insert(m_moveTaskId);
        }
        m_forkingTasks.remove(m_moveTaskId);
        m_moveSession = nullptr;
        m_moveTaskId = 0;
        m_movePackage.clear();
        m_moveLabel.clear();
        if (session)
        {
            session->stop();
        }
        startNextTaskMove();
        return;
    }

    const int displayId = target->displayId;
    target->moveRootTaskId = 0;
    log(QCoreApplication::translate("rs4a", "正在将根任务 %1 迁移至虚拟屏 %2…").arg(m_moveTaskId).arg(displayId));
    m_appMoveTask->start({QStringLiteral("-s"), session->serial(),
                          QStringLiteral("shell"), QStringLiteral("am"),
                          QStringLiteral("display"), QStringLiteral("move-stack"),
                          QString::number(m_moveTaskId), QString::number(displayId)});
}

QString MirrorPage::appAdbSerial() const
{
    // 规则见 DeviceState::targetSerial()：**活动会话优先，其次“连接到设备”页的当前选择**。
    //
    // ⚠️ 以前这里只判 `conn->serial()` 非空，踩过坑：teardown() 不清序列号，
    // 一次失败/结束的会话会把旧设备钉死，之后所有操作都打给那台已经拔掉的设备
    // （实测：切换设备后刷新，扫描仍然打给上一台已拔掉的设备）。
    const ScrcpyConnection* conn = SessionBus::instance()->connection();
    const QString activeSerial = (conn && conn->isActive()) ? conn->serial() : QString();
    const QString target =
        DeviceState::targetSerial(activeSerial, SessionBus::instance()->selectedSerial());
    if (!target.isEmpty())
    {
        return target;
    }
    return m_appSerial;
}

// ---------------------------------------------------------------------------
//  “应用”区 —— 设备上的桌面应用列表
// ---------------------------------------------------------------------------
//
// 列表不是 `pm list packages`（那是**所有已安装 apk**，含大量没有桌面入口的系统组件），
// 而是向 PackageManager 要 MAIN + LAUNCHER —— 也就是安卓桌面（Launcher）的判据。
// 详见 utils.h 里 DeviceApp 的说明与 mirrorpage.h 的成员注释。

void MirrorPage::showEvent(QShowEvent* event)
{
    ElaScrollPage::showEvent(event);

    // 构造发生在主窗口初始化期间，那时通常还没有设备；所以推迟到第一次真正显示。
    // 再用一个 0ms 定时器推到本轮事件循环之后：设备列表/当前选择是在启动流程里
    // 填进去的，同步扫描会在"还没定设备"时白跑一次。
    if (!m_appsScanned)
    {
        m_appsScanned = true;
        QTimer::singleShot(0, this, [this]() { startAppScan(); });
    }
}

void MirrorPage::onRefreshAppsClicked()
{
    startAppScan();
}

void MirrorPage::retargetDevice(const QString& serial)
{
    if (serial == m_appSerial && !m_apps.isEmpty())
    {
        return; // 同一台、列表还在：什么都不用做（避免每次刷新都白重建一遍）
    }

    m_pendingDisplayLaunches.clear();
    if (!serial.isEmpty())
    {
        ensureSmallWindowIdentity(serial);
    }

    // 上一台设备的一切作废：行、图标、快捷项、在途的图标导出。
    //
    // 图标必须 cancel() 而**不是**放着不管：那一轮还没回来的图属于旧设备，
    // 贴到新列表上就是错的（同包名也可能长得不一样 —— 不同 ROM 的图标主题不同）。
    if (m_iconLoader)
    {
        m_iconLoader->cancel();
    }

    for (auto* command : {m_appDevices, m_appPush, m_appList, m_appActivities, m_appShortcuts})
        if (command) command->cancel();

    m_appSerial = serial;
    m_apps.clear();
    m_shortcuts.clear();
    m_appIcons.clear();
    m_appWindowIcons.clear();
    m_iconSlotHidden = false;
    // 已经有了明确目标（哪怕为空），首次 showEvent 不必再自作主张扫一遍。
    m_appsScanned = true;

    clearAppRows();
    rebuildAppRows();

    if (serial.isEmpty())
    {
        setAppsBusy(false);
        log(QCoreApplication::translate("rs4a", "当前没有选中设备，已清空应用列表。"));
        return;
    }

    log(QCoreApplication::translate("rs4a", "当前设备已切换为 %1，重新扫描应用列表…").arg(serial));
    startAppScan();
}

void MirrorPage::startAppScan()
{
    setAppsBusy(true);

    // 第一步先定设备，规则同 appAdbSerial()：活动会话 > “连接到设备”页的当前选择。
    // 两者都没有时才去 `adb devices` 挑第一台（这时才是"还没定设备"）。
    //
    // 任务中心那条**等真扫起来再挂**（见 onAppsDevicesFinished）：没有设备时
    // 根本不会有扫描，提前挂上会留下一个永远转圈的条目。
    const ScrcpyConnection* conn = SessionBus::instance()->connection();
    const QString activeSerial = (conn && conn->isActive()) ? conn->serial() : QString();
    const QString target =
        DeviceState::targetSerial(activeSerial, SessionBus::instance()->selectedSerial());
    if (!target.isEmpty())
    {
        m_appSerial = target;
        // 设备已知，跳过 `adb devices`，直接进第二步。
        onAppsDevicesFinished(true, QString(), QString());
        return;
    }

    m_appSerial.clear();
    log(QCoreApplication::translate("rs4a", "扫描桌面应用…"));
    m_appDevices->start(QStringList{QStringLiteral("devices")});
}

void MirrorPage::onAppsDevicesFinished(bool ok, const QString& output, const QString& errorMessage)
{
    if (m_appSerial.isEmpty())
    {
        if (!ok)
        {
            setAppsBusy(false);
            const QString hint = QCoreApplication::translate("rs4a", "读取设备列表失败：%1").arg(errorMessage);
            log(LogLevel::Error, hint);
            // 守护进程起不来时单独记一条处置建议（弹窗只放原始错误）。
            const QString advice = Utils::adbFailureHint(errorMessage);
            if (!advice.isEmpty())
            {
                log(LogLevel::Warn, advice);
            }
            if (!reportDeviceLostIfAny(errorMessage, m_appSerial))
            {
                notifyError(this, QCoreApplication::translate("rs4a", "无法扫描应用"), hint);
            }
            // 没有目标设备时卡片里要有一句说明，否则只剩一条空边看着像坏了。
            // （rebuildAppRows 只在 m_appSerial 为空时才会摆这句）
            if (m_apps.isEmpty())
            {
                rebuildAppRows();
            }
            return;
        }

        const QStringList serials = Utils::parseAdbDevices(output);
        if (serials.isEmpty())
        {
            setAppsBusy(false);
            const QString hint =
                QCoreApplication::translate("rs4a", "没有已连接的设备。先在“连接到设备”页连上设备再扫描。");
            log(LogLevel::Warn, hint);
            notifyError(this, QCoreApplication::translate("rs4a", "没有设备"), hint);
            // 同上：把"未选择设备"那句摆出来，别让卡片空着。
            if (m_apps.isEmpty())
            {
                rebuildAppRows();
            }
            return;
        }

        m_appSerial = serials.first();
        if (serials.size() > 1)
        {
            log(LogLevel::Warn,
                QCoreApplication::translate("rs4a", "检测到 %1 台设备，本轮只扫描第一台：%2")
                    .arg(serials.size())
                    .arg(m_appSerial));
        }
        log(QCoreApplication::translate("rs4a", "扫描桌面应用（设备 %1）…").arg(m_appSerial));
    }

    // 第二步：把服务端 jar 推上去。`list_apps` 要靠它跑（应用名只有设备端
    // PackageManager 解析得出来），而没连过设备时 jar 可能还不在设备上。
    //
    // 顺带把 `dumpsys shortcut` 也发出去 —— 它与这条主链**没有依赖**（不碰 jar、
    // 不碰 scrcpy），并行跑省一轮往返。它失败只记警告，不拖累应用列表。
    // 走到这里才算"真的开始扫了"：任务中心从这里挂上条目。
    TaskBus::instance()->start(QStringLiteral("apps"), QCoreApplication::translate("rs4a", "扫描应用列表"),
                               QCoreApplication::translate("rs4a", "读取 %1 上的桌面入口…").arg(m_appSerial));
    m_appShortcuts->start(QStringList{QStringLiteral("-s"),
                                      m_appSerial,
                                      QStringLiteral("shell"),
                                      QStringLiteral("dumpsys"),
                                      QStringLiteral("shortcut")});

    const QString jar = ScrcpyConnection::serverJarPath();
    if (!QFile::exists(jar))
    {
        setAppsBusy(false);
        const QString hint = QCoreApplication::translate("rs4a", "找不到 scrcpy-server jar：%1").arg(jar);
        log(LogLevel::Error, hint);
        notifyError(this, QCoreApplication::translate("rs4a", "无法扫描应用"), hint);
        return;
    }

    m_appPush->start(QStringList{QStringLiteral("-s"),
                                 m_appSerial,
                                 QStringLiteral("push"),
                                 jar,
                                 QString::fromLatin1(kDeviceScanServerPath)});
}

void MirrorPage::onAppsPushFinished(bool ok, const QString& output, const QString& errorMessage)
{
    if (!ok)
    {
        setAppsBusy(false);
        const QString hint = QCoreApplication::translate("rs4a", "推送 server 失败：%1").arg(errorMessage);
        log(LogLevel::Error, hint);
        if (!reportDeviceLostIfAny(errorMessage, m_appSerial))
        {
            notifyError(this, QCoreApplication::translate("rs4a", "无法扫描应用"), hint);
        }
        return;
    }

    // 第三步：跑服务端的 list_apps 模式。它在开 socket **之前**就 return
    // （Server.java:268-269 "Just print the requested data, do not mirror"），
    // 所以不需要建会话，一条 adb shell 就够。
    log(QCoreApplication::translate("rs4a", "读取应用列表（设备端解析应用名）…"));
    m_appList->start(QStringList{QStringLiteral("-s"),
                                 m_appSerial,
                                 QStringLiteral("shell"),
                                 QStringLiteral("CLASSPATH=%1")
                                     .arg(QString::fromLatin1(kDeviceScanServerPath)),
                                 QStringLiteral("app_process"),
                                 QStringLiteral("/"),
                                 QString::fromLatin1(ScrcpyProtocol::kServerMainClass),
                                 QString::fromLatin1(ScrcpyProtocol::kServerVersion),
                                 QStringLiteral("list_apps=true"),
                                 // 不许删 jar：它和镜像会话共用设备上那一份。删掉的时机
                                 // 一旦撞上"会话正在启动"就是 exit=134（服务端找不到
                                 // 类直接 abort，实测踩过）。
                                 QStringLiteral("cleanup=false")},
                     kListAppsTimeoutMs);
}

void MirrorPage::onAppsListFinished(bool ok, const QString& output, const QString& errorMessage)
{
    if (!ok)
    {
        setAppsBusy(false);
        const QString hint = QCoreApplication::translate("rs4a", "读取应用列表失败：%1").arg(errorMessage);
        log(LogLevel::Error, hint);
        if (!reportDeviceLostIfAny(errorMessage, m_appSerial))
        {
            notifyError(this, QCoreApplication::translate("rs4a", "无法扫描应用"), hint);
        }
        return;
    }

    QList<DeviceApp> parsed = Utils::parseScrcpyAppList(output);
    if (parsed.isEmpty())
    {
        setAppsBusy(false);
        const QString hint =
            QCoreApplication::translate("rs4a", "没能从服务端输出里解析出应用。原始输出已记入日志，便于核对格式。");
        log(LogLevel::Error, hint);
        log(LogLevel::Info, output);
        notifyError(this, QCoreApplication::translate("rs4a", "没有解析到应用"), hint);
        return;
    }

    // 这里**不排序**：排序是显示层的事（用户可切排序键/正倒序），
    // 放在 rebuildAppRows() 里做，改排序时才能立刻生效。
    m_apps = parsed;

    // 第四步：拿桌面入口集合（MAIN + LAUNCHER）—— 这既是"安卓桌面"真正的判据，
    // 也顺带给出 am start 需要的组件名。
    m_appActivities->start(QStringList{QStringLiteral("-s"),
                                       m_appSerial,
                                       QStringLiteral("shell"),
                                       QStringLiteral("cmd"),
                                       QStringLiteral("package"),
                                       QStringLiteral("query-activities"),
                                       QStringLiteral("--brief"),
                                       QStringLiteral("-a"),
                                       QStringLiteral("android.intent.action.MAIN"),
                                       QStringLiteral("-c"),
                                       QStringLiteral("android.intent.category.LAUNCHER")});
}

void MirrorPage::onAppsActivitiesFinished(bool ok,
                                          const QString& output,
                                          const QString& errorMessage)
{
    setAppsBusy(false);

    if (!ok)
    {
        const QString hint = QCoreApplication::translate("rs4a", "读取桌面入口失败：%1").arg(errorMessage);
        log(LogLevel::Error, hint);
        if (!reportDeviceLostIfAny(errorMessage, m_appSerial))
        {
            notifyError(this, QCoreApplication::translate("rs4a", "无法扫描应用"), hint);
        }
        return;
    }

    const QHash<QString, QString> launchable = Utils::parseLaunchableActivities(output);
    if (launchable.isEmpty())
    {
        const QString hint = QCoreApplication::translate("rs4a", "没能解析出桌面入口，原始输出已记入日志。");
        log(LogLevel::Error, hint);
        log(LogLevel::Info, output);
        notifyError(this, QCoreApplication::translate("rs4a", "没有解析到桌面入口"), hint);
        return;
    }

    // 取交集：只留下**真有桌面入口**的包。服务端那份列表是全集还是子集都无所谓 ——
    // 这一步之后结果精确等于桌面入口集合，与安卓桌面看到的完全一致。
    QList<DeviceApp> kept;
    kept.reserve(m_apps.size());
    for (const DeviceApp& app : m_apps)
    {
        const auto it = launchable.constFind(app.package);
        if (it == launchable.constEnd())
        {
            continue;
        }
        DeviceApp withComponent = app;
        withComponent.component = it.value();
        kept.append(withComponent);
    }

    const int listed = m_apps.size();
    m_apps = kept;
    rebuildAppRows();

    // 列表已经画出来了，再去异步要图标：先让用户看见名字，图标慢慢填进来。
    // 走的是另一条线程 + 另一条 adb 命令，失败也不影响上面这张列表。
    loadAppIcons();

    ui->lbAppSection->setToolTip(QCoreApplication::translate("rs4a", "设备：%1\n服务端列出 %2 条，其中 %3 条有桌面入口")
                                     .arg(m_appSerial)
                                     .arg(listed)
                                     .arg(m_apps.size()));

    // 三个数一起报：万一数量还是不对，一眼就能看出丢在哪一步
    //（服务端没列全？还是桌面入口解析漏了？还是交集不匹配？）
    log(QCoreApplication::translate("rs4a", "桌面应用扫描完成：%1 个（服务端列出 %2 条，桌面入口 %3 条）")
            .arg(m_apps.size())
            .arg(listed)
            .arg(launchable.size()));
    TaskBus::instance()->finish(QStringLiteral("apps"), true,
                                QCoreApplication::translate("rs4a", "%1 个桌面应用").arg(m_apps.size()));

    if (m_apps.isEmpty())
    {
        notifyError(this, QCoreApplication::translate("rs4a", "没有桌面应用"),
                    QCoreApplication::translate("rs4a", "设备上没找到任何有桌面入口的应用。"));
    }
}

void MirrorPage::onAppsShortcutsFinished(bool ok, const QString& output, const QString& errorMessage)
{
    if (!ok)
    {
        // 只警告，不弹窗、不动主链 —— 快捷项缺失不影响应用列表可用。
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "读取应用快捷项失败（不影响应用列表）：%1")
                                .arg(errorMessage));
        return;
    }

    m_shortcuts = Utils::parseShortcuts(output);

    int total = 0;
    for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it)
    {
        total += it.value().size();
    }

    // 记录包数与条目数，便于校验快捷方式解析完整性
    log(QCoreApplication::translate("rs4a", "应用快捷方式扫描完成：%1 个应用，共 %2 项")
            .arg(m_shortcuts.size())
            .arg(total));
}

void MirrorPage::onAppIntentFinished(bool ok, const QString& output, const QString& errorMessage)
{
    // ⚠️ 失败判定**必须看输出**，不能只看 ok：
    //    am start 被系统拒绝时退出码仍然是 0，只有输出里有 "Security exception: …"。
    //    只看 ok 的话，用户点了"扫一扫"什么都不会发生，也没有任何提示。
    QString reason;
    if (!ok)
    {
        reason = errorMessage.trimmed();
        if (reason.isEmpty())
        {
            reason = QCoreApplication::translate("rs4a", "adb 命令执行失败。");
        }
    }
    else
    {
        reason = Utils::amStartFailureReason(output);
    }

    if (reason.isEmpty())
    {
        return; // 成功（输出就是一句 "Starting: Intent { … }"）
    }

    const QString what = m_intentLabel.isEmpty() ? QCoreApplication::translate("rs4a", "这个入口") : m_intentLabel;
    const QString hint = QCoreApplication::translate("rs4a", "无法打开“%1”。\n\n%2\n\n"
                                        "（可在设置 → 兼容性 → 输入与键盘启用 Root 快捷方式启动。部分应用把界面设成"
                                        "不对外导出，只允许它自己拉起。）")
                             .arg(what, reason);

    log(LogLevel::Warn, QCoreApplication::translate("rs4a", "打开“%1”失败：%2").arg(what, reason));
    notifyError(this, QCoreApplication::translate("rs4a", "打不开这个入口"), hint);
}

void MirrorPage::setAppsBusy(bool busy)
{
    ui->btRefreshApps->setEnabled(!busy);
    ui->btRefreshApps->setToolTip(busy ? QCoreApplication::translate("rs4a", "扫描中…") : QCoreApplication::translate("rs4a", "刷新 (Ctrl+R)"));

    // 收口：所有提前返回的路径（没设备、找不到 jar、推送失败…）都会走到这里，
    // 不在这里收掉的话任务中心会一直转圈。
    if (!busy)
    {
        TaskBus* bus = TaskBus::instance();
        for (const TaskBus::Task& task : bus->tasks())
        {
            if (task.id == QStringLiteral("apps") && task.state == TaskBus::State::Running)
            {
                bus->finish(QStringLiteral("apps"), false,
                            m_apps.isEmpty() ? QCoreApplication::translate("rs4a", "没有拿到应用列表")
                                             : QCoreApplication::translate("rs4a", "%1 个桌面应用").arg(m_apps.size()));
                break;
            }
        }
    }
}

void MirrorPage::clearAppRows()
{
    // 行一删，菜单就失去了锚点（它记着那颗 more 按钮）。先收掉 ——
    // close() 会同步发 aboutToHide，此刻按钮还在；等 deleteLater 生效后再发就晚了。
    if (m_appMenu)
    {
        ElaMenu* menu = m_appMenu;
        m_appMenu = nullptr;
        menu->close();
    }

    // 从后往前删：removeWidget 会改动布局下标。
    while (QLayoutItem* item = ui->layApps->takeAt(0))
    {
        if (QWidget* w = item->widget())
        {
            w->deleteLater();
        }
        delete item;
    }

    // 行没了，包名到 label 的映射也得清 —— QPointer 自己会变 null，但留着没意义。
    m_iconLabels.clear();
}

void MirrorPage::rebuildAppRows()
{
    clearAppRows();

    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const QColor weakColor = ElaThemeColor(mode, BasicTextCategory);
    /// 图标占位块的颜色：卡片底色同一档，存在感足够低，加载完成后又被图标盖住。
    const QColor iconTileColor = ElaThemeColor(mode, BasicBase);
    const QString iconFamily = pickIconFamily();

    // 先按搜索词过滤，再按当前排序键排 —— 两道都是视图层的事，
    // m_apps 始终是完整扫描结果。
    QList<DeviceApp> visible;
    visible.reserve(m_apps.size());
    for (const DeviceApp& app : m_apps)
    {
        if (m_appFilter.isEmpty()
            || app.name.contains(m_appFilter, Qt::CaseInsensitive)
            || app.package.contains(m_appFilter, Qt::CaseInsensitive)
            || PinyinSearch::matches(app.name, m_appFilter))
        {
            visible.append(app);
        }
    }
    sortAppsForDisplay(visible);

    // 卡片顶部一行数量提示：有搜索词就说"匹配到几项"，否则说"共几项"。
    // 没扫过（m_apps 为空）时不显示 —— 否则会先冒出一句"共 0 个应用"。
    if (!m_apps.isEmpty())
    {
        auto* count = new ElaText(
            m_appFilter.isEmpty()
                ? QCoreApplication::translate("rs4a", "共 %1 个应用").arg(m_apps.size())
                : QCoreApplication::translate("rs4a", "匹配到 %1 个应用").arg(visible.size()),
            UiStyle::FontDescription);
        count->setWordWrap(false);
        count->setStyleSheet(QStringLiteral("color:%1;").arg(weakColor.name()));
        count->setContentsMargins(9, 6, 9, 0);
        ui->layApps->addWidget(count);
    }
    else if (m_appSerial.isEmpty())
    {
        // 没有目标设备（换设备时被清空、或从来就没选过）：留一句说明，
        // 不然卡片里空空如也，看着像坏了。
        auto* hint = new ElaText(
            QCoreApplication::translate("rs4a", "未选择设备。先在“连接到设备”页选中一台设备，再点刷新。"),
            UiStyle::FontDescription);
        hint->setWordWrap(false);
        hint->setStyleSheet(QStringLiteral("color:%1;").arg(weakColor.name()));
        hint->setContentsMargins(9, 6, 9, 6);
        ui->layApps->addWidget(hint);
    }

    QWidget::setTabOrder(ui->btLaunchDesktop, m_drawerScreen);
    QWidget::setTabOrder(m_drawerScreen, ui->btRefreshApps);
    QWidget::setTabOrder(ui->btRefreshApps, ui->lineAppSearch);
    QWidget::setTabOrder(ui->lineAppSearch, ui->btSortApps);
    QWidget* tabPrevious = ui->btSortApps;
    for (const DeviceApp& app : visible)
    {        //  应用名                            [启动]   [...]
        //  包名（小字，弱化色）
        auto* row = new QWidget;
        auto* rowLayout = new QHBoxLayout(row);
        // 行高：上下 6 偏挤，放到 10（约 64px 一行），条目之间更松快。
        rowLayout->setContentsMargins(9, UiStyle::ListRowMarginV, 9, UiStyle::ListRowMarginV);
        rowLayout->setSpacing(9);

        // 图标槽：位置**先留出来**。图标是异步到达的，先不占位的话，图一到整行
        // 就会被往右顶一下，滚动时整列表跟着跳。
        //
        // 只按包名取 `m_appIcons` —— 这行是刚建出来的，它的"旧图标"只可能来自
        // 缓存或上一轮，不可能是别的应用（键就是包名）。
        if (!m_iconSlotHidden)
        {
            auto* lbIcon = new QLabel(row);
            lbIcon->setFixedSize(kAppIconPx, kAppIconPx);
            lbIcon->setAttribute(Qt::WA_TranslucentBackground);

            const auto cached = m_appIcons.constFind(app.package);
            if (cached != m_appIcons.constEnd())
            {
                lbIcon->setPixmap(*cached);
            }
            else
            {
                // 还没到：先给一块主题弱色圆角占位。比一排空坑像样，也说明"在加载"。
                lbIcon->setStyleSheet(QStringLiteral("background:%1;border-radius:%2px;")
                                          .arg(iconTileColor.name())
                                          .arg(int(kAppIconRadius)));
            }

            m_iconLabels.insert(app.package, lbIcon);
            rowLayout->addWidget(lbIcon);
        }

        auto* names = new QWidget(row);
        auto* namesLayout = new QVBoxLayout(names);
        namesLayout->setContentsMargins(0, 0, 0, 0);
        namesLayout->setSpacing(2);

        auto* lbName = new ElaText(app.name, UiStyle::FontItemTitle, names);
        // ⚠️ ElaText 构造函数写死了 setWordWrap(true)，而折行 QLabel 的 minimumSizeHint
        // 只按"最长的那个词"算 —— 这一行里有按钮跟它抢宽度，不关折行会被压成好几行。
        // （同一个坑 homepage.cpp 的 lbStatus / lbBitrateWarn 也踩过。）
        lbName->setWordWrap(false);

        auto* lbPackage = new ElaText(app.package, UiStyle::FontDescription, names);
        lbPackage->setWordWrap(false);
        lbPackage->setStyleSheet(QStringLiteral("color:%1;").arg(weakColor.name()));

        namesLayout->addWidget(lbName);
        namesLayout->addWidget(lbPackage);

        // 名字/包名占满剩余宽度，把按钮顶到右边。
        rowLayout->addWidget(names, 1);

        auto* btLaunch = new ElaPushButton(row);
        btLaunch->setObjectName(QStringLiteral("AppLaunchButton"));
        btLaunch->installEventFilter(this);
        btLaunch->setToolTip(QCoreApplication::translate("rs4a", "启动 %1").arg(app.name));
        btLaunch->setAccessibleName(QCoreApplication::translate("rs4a", "启动 %1").arg(app.name));
        if (iconFamily.isEmpty())
        {
            // 一个图标字体都没装：退回文字，不显示豆腐块。
            btLaunch->setText(QCoreApplication::translate("rs4a", "启动"));
            btLaunch->setFixedWidth(64);
        }
        else
        {
            QFont iconFont(iconFamily);
            iconFont.setPixelSize(15);
            btLaunch->setFont(iconFont);
            btLaunch->setText(QString(QChar(kGlyphPlay)));
            btLaunch->setFixedWidth(38);
        }
        connect(btLaunch, &ElaPushButton::clicked, this,
                [this, app]() { launchAppInVirtualDisplay(app); });
        rowLayout->addWidget(btLaunch);

        // 行内“启动”是这一行的主操作，涂成主题强调色（与“桌面”的大“启动”一致）。
        // 放在 connect 之后：rebuildAppRows() 在主题切换时会被重新调用（见构造函数），
        // 每次都重新取色，所以这里不需要另接 themeModeChanged。
        Utils::setBtnHighlightedColor(btLaunch);

        auto* btMore = new ElaPushButton(row);
        btMore->setObjectName(QStringLiteral("AppMoreButton"));
        btMore->installEventFilter(this);
        // “...”是**开关**，不是一次性按钮：按下弹出子菜单并保持"按住"的样子，
        // 再点一下就收回去，菜单自己丢焦点（点到别处 / Esc）也收回去。
        btMore->setCheckable(true);
        btMore->setToolTip(QCoreApplication::translate("rs4a", "更多操作"));
        btMore->setFixedWidth(38);
        if (iconFamily.isEmpty())
        {
            btMore->setText(QStringLiteral("..."));
        }
        else
        {
            QFont iconFont(iconFamily);
            iconFont.setPixelSize(15);
            btMore->setFont(iconFont);
            btMore->setText(QString(QChar(kGlyphMore)));
        }
        // 显隐**完全**由 checked 决定：勾上就弹，取消就收。
        //
        // 两条戒律，都是踩出来的：
        //
        // 1) 不挂 clicked：一次物理点击会被算成两次（按下被菜单关掉、松开漏给按钮又触发
        //    一次 clicked），表现是"闪一下又重弹"。
        // 2) 不自己 setChecked()：setCheckable(true) 的按钮自动翻转发生在**松开**时，
        //    在按下里手工置 true 会在松手时被 Qt 从"当前为 true"再翻一次，直接变回
        //    false —— 按钮永远勾不上。用 toggled 就是让 Qt 自己翻，我们只响应结果。
        //
        // ⚠️ 而且这里**刻意不做反向同步**：菜单自己关掉（点到别处 / Esc）时**不去**取消
        //    勾选。所以那种情况下按钮会停在勾选态、而菜单已经不在了；要回到未勾选得再点
        //    一下按钮，第三下才能重新弹出。这是"显隐完全由 checked 决定"这个模型的
        //    直接后果，先按这个模型看清楚行为再说。
        connect(btMore, &ElaPushButton::toggled, this, [this, app, btMore](bool checked) {
            // ElaPushButton 的 paintEvent 不认 isChecked()（只看它自己的 _isPressed），
            // 所以"勾上了"这件事必须我们自己涂出来。
            setMoreButtonChecked(btMore, checked);

            if (checked)
            {
                if (m_appMenu)
                {
                    return; // 已经勾着且菜单开着，不重复弹
                }
                showAppMenu(app, btMore);
                return;
            }

            if (m_appMenu)
            {
                m_appMenu->close(); // 取消勾选 -> 收起
            }
        });
        rowLayout->addWidget(btMore);

        ui->layApps->addWidget(row);
        QWidget::setTabOrder(tabPrevious, btLaunch);
        QWidget::setTabOrder(btLaunch, btMore);
        tabPrevious = btMore;
    }
}

bool MirrorPage::reportDeviceLostIfAny(const QString& rawError, const QString& serial)
{
    // 两种来源都要认：扫描/图标那几条是 adb 的原文（device not found…），
    // 投屏窗口那几条是会话自己的结束原因（设备端断开了连接 / socket 错误…）。
    // 只认前者的话，“投屏结束”的红条会把统一的黄色警告顶掉 —— 实测就是这样。
    QString why = DeviceState::adbGoneReason(rawError);
    if (why.isEmpty())
    {
        why = DeviceState::sessionGoneReason(rawError);
    }
    if (why.isEmpty())
    {
        return false;
    }
    SessionBus::instance()->reportDeviceLost(serial, why);
    return true;
}

void MirrorPage::loadAppIcons()
{
    if (m_apps.isEmpty() || !m_iconLoader)
    {
        return;
    }

    const QString serial = appAdbSerial();
    if (serial.isEmpty())
    {
        // 没设备不是错误：等下次扫描/连接再说，别刷一条警告打扰用户。
        return;
    }

    // 上一轮整列收掉过（jar 旧 / 断线）：这次重新试，先把坑位摆回来。
    if (m_iconSlotHidden)
    {
        m_iconSlotHidden = false;
        rebuildAppRows();
    }

    log(QCoreApplication::translate("rs4a", "读取应用图标（设备端渲染）…"));
    TaskBus::instance()->start(QStringLiteral("icons"), QCoreApplication::translate("rs4a", "读取应用图标"),
                               QCoreApplication::translate("rs4a", "设备端渲染，逐个回传…"));
    m_iconLoader->reload(serial);
}

void MirrorPage::onAppIconReady(const QString& package, const QImage& image, bool fresh)
{
    if (!fresh && m_appIcons.contains(package))
    {
        // 缓存图只用来"先垫着"：本轮新图已经在了，慢到的旧图不该把它盖回去。
        return;
    }

    const QPixmap pixmap = renderAppIcon(image);
    if (pixmap.isNull())
    {
        return;
    }
    m_appIcons.insert(package, pixmap);
    const QIcon icon(QPixmap::fromImage(image));
    m_appWindowIcons.insert(package, icon);
    for (const AppDisplay& display : std::as_const(m_appDisplays))
    {
        if (display.package == package && display.session
            && display.session->serial() == m_appSerial)
        {
            display.session->setWindowIcon(icon);
        }
    }

    // 行可能已经不在了：用户在这几秒里搜索、切排序、点刷新，都会把整批行删掉重建。
    // QPointer 在这里自动变成 null，跳过即可 —— 下次 rebuildAppRows() 会从 m_appIcons 取。
    QLabel* label = m_iconLabels.value(package).data();
    if (!label)
    {
        return;
    }

    // 占位块是 stylesheet 画的背景，贴上真图前要清掉，否则圆角底色会留在透明区。
    label->setStyleSheet(QString());
    label->setPixmap(pixmap);
}

QPixmap MirrorPage::renderAppIcon(const QImage& image) const
{
    if (image.isNull())
    {
        return {};
    }

    // 按当前屏幕的 DPR 渲染成物理像素，再标回 DPR —— 高分屏才不糊。
    const qreal dpr = devicePixelRatioF();
    const int side = qMax(1, qRound(kAppIconPx * dpr));
    const QImage scaled =
        image.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    QPixmap pixmap(side, side);
    pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        // 设备端给的是方形位图（自适应图标满版绘制）。桌面上看到的是系统裁过的形状，
        // 这里补一个圆角，免得硬边方块和本页的圆角控件风格打架。
        QPainterPath clip;
        const qreal radius = kAppIconRadius * dpr;
        clip.addRoundedRect(QRectF(0, 0, side, side), radius, radius);
        painter.setClipPath(clip);

        // KeepAspectRatio 之后可能不是正方（非方形图标），居中放。
        painter.drawImage(QPoint((side - scaled.width()) / 2, (side - scaled.height()) / 2),
                          scaled);
    }
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}

void MirrorPage::sortAppsForDisplay(QList<DeviceApp>& apps) const
{
    // 中文按拼音、数字按自然序（natsort）—— 与之前扫描阶段那套完全一致，
    // 只是搬到了显示层，这样切换排序键能立刻重排。
    QCollator collator(QLocale(QLocale::Chinese, QLocale::China));
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);

    const AppConfig::AppSortKey key = AppConfig::appSortKey;
    const bool descending = AppConfig::appSortDescending;

    std::sort(apps.begin(), apps.end(), [&collator, key, descending](
                                            const DeviceApp& a, const DeviceApp& b) {
        int cmp = 0;
        if (key == AppConfig::AppSortKey::SystemFirst && a.isSystem != b.isSystem)
        {
            cmp = a.isSystem ? -1 : 1; // 系统应用在前
        }
        if (cmp == 0)
        {
            const bool byPackage = (key == AppConfig::AppSortKey::Package);
            cmp = collator.compare(byPackage ? a.package : a.name,
                                   byPackage ? b.package : b.name);
            if (cmp == 0)
            {
                // 排序键相同时用包名兜底，保证顺序稳定（不随扫描顺序抖动）。
                cmp = collator.compare(a.package, b.package);
            }
        }
        return descending ? cmp > 0 : cmp < 0;
    });
}

void MirrorPage::launchAppOnMainDisplay(const DeviceApp& app)
{
    if (app.component.isEmpty())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "%1 没有桌面入口，无法在主屏启动").arg(app.package));
        return;
    }

    // 走 adb，跟有没有 scrcpy 会话无关 —— 所以哪怕还没连接也应该照做。
    //
    // -n 接受 "pkg/.Activity" 这种缩写形式，query-activities 给的正是这个形状。
    //
    // ⚠️ 组件名必须过 shellQuote()：里面带 `$` 的内部类 activity 很常见
    //    （Settings$WifiSettingsActivity 这种），而设备端 sh 会把 `$X` 当变量展开成空，
    //    结果**不报错、只是打到另一个界面**去。详见 Utils::shellQuote 的说明。
    log(QCoreApplication::translate("rs4a", "在主屏启动 %1（%2）").arg(app.name, app.component));
    m_appLaunch->start(QStringList{QStringLiteral("-s"),
                                   appAdbSerial(),
                                   QStringLiteral("shell"),
                                   QStringLiteral("am"),
                                   QStringLiteral("start"),
                                   QStringLiteral("-n"),
                                   Utils::shellQuote(app.component)});

    // 主屏上的动作要看得见才有意义：还没在投屏就顺手把桌面那路起起来。
    //
    // 这里刻意**不**为每个应用各开一路 —— 投的是设备主屏，应用起来之后画面自己就变了。
    if (m_session)
    {
        return;
    }

    if (!Scrcpy::hasVideoDecoder())
    {
        // 应用**已经**在设备上起来了，只是看不到画面。说清楚，别让人以为启动失败。
        const QString hint = QCoreApplication::translate("rs4a", 
            "应用已在设备上启动，但没有 FFmpeg 解码库，无法显示画面。\n"
            "Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，"
            "再以 -DFFMPEG_ROOT=<msys2>/ucrt64 重新 configure。");
        notifyError(this, QCoreApplication::translate("rs4a", "无法显示画面"), hint);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "投屏不可用：%1").arg(hint));
        return;
    }

    if (SessionBus::instance()->deviceConnected() && startMirrorSession())
    {
        return;
    }

    // 没连接 → 请 HomePage 建会话，连上后由 onDeviceConnectedChanged() 把窗口起起来。
    m_launchAfterConnect = true;
    log(QCoreApplication::translate("rs4a", "尚未连接，先请求建立会话；连上后会打开投屏窗口…"));
    SessionBus::instance()->requestConnect();
    updateLaunchEnabled();
}

void MirrorPage::prepareNotificationDisplay(const QString& serial, const QString& package,
                                            const QString& title, QObject* owner, NotificationTargetReady ready)
{
    auto* request = new QObject(owner);
    auto* poll = new QTimer(request);
    auto* timeout = new QTimer(request);
    timeout->setSingleShot(true);
    struct State { bool done=false, connecting=false, querying=false, created=false; QPointer<MirrorSession> session; };
    auto state = std::make_shared<State>();
    auto finish = [request, state, ready](int id, const QString& error) {
        if (state->done) return;
        state->done=true;
        if (id < 0 && state->created && state->session) state->session->stop();
        ready(id,error);
        request->deleteLater();
    };
    connect(request,&QObject::destroyed,this,[state] {
        if (!state->done && state->created && state->session) state->session->stop();
    });
    connect(timeout,&QTimer::timeout,request,[finish] { finish(-1,QCoreApplication::translate("rs4a","等待通知投屏超时")); });
    connect(this,&QObject::destroyed,request,[finish] { finish(-1,QStringLiteral("Mirroring closed")); });
    connect(poll,&QTimer::timeout,request,[this,serial,package,title,request,state,finish] {
        if (state->done) return;
        if (SessionBus::instance()->selectedSerial()!=serial) { finish(-1,QStringLiteral("Device selection changed")); return; }
        auto* conn=SessionBus::instance()->connection();
        if (!SessionBus::instance()->deviceConnected()) {
            if (!state->connecting) { state->connecting=true; SessionBus::instance()->requestConnect(); }
            return;
        }
        if (!conn || conn->serial()!=serial) { finish(-1,QStringLiteral("Device connection changed")); return; }
        if (!Scrcpy::hasVideoDecoder()) { finish(-1,QStringLiteral("Video decoder unavailable")); return; }
        if (m_deviceSize.isEmpty() || m_deviceSizeSerial!=serial) {
            if (!state->querying) {
                state->querying=true;
                auto* query=new AdbCommand(request);
                connect(query,&AdbCommand::finished,request,[this,serial,state,finish,query](bool ok,const QString& output,const QString& error) {
                    query->deleteLater();
                    if (state->done) return;
                    const QSize size=Utils::parseWmSize(output);
                    if (!ok || size.isEmpty()) { finish(-1,error.isEmpty()?QStringLiteral("Cannot read display size"):error); return; }
                    if (SessionBus::instance()->selectedSerial()!=serial) { finish(-1,QStringLiteral("Device selection changed")); return; }
                    m_deviceSize=size; m_deviceSizeSerial=serial;
                });
                query->start({QStringLiteral("-s"),serial,QStringLiteral("shell"),QStringLiteral("wm"),QStringLiteral("size")});
            }
            return;
        }
        ensureSmallWindowIdentity(serial);
        if (!m_smallWindowIdentityLoaded) return;
        const QString key=displayKey(package,{});
        if (!state->session) {
            state->session=appDisplayFor(key);
            if (!state->session) {
                if (state->created) { finish(-1,QStringLiteral("Notification mirror ended")); return; }
                if (!startAppDisplaySession(package,{},title,title,0,false,0,{},true)) { finish(-1,QStringLiteral("Cannot create notification mirror")); return; }
                state->created=true; state->session=appDisplayFor(key);
            }
        }
        for (const auto& display:std::as_const(m_appDisplays)) {
            if (display.session!=state->session || display.displayId<0 || !display.videoReady) continue;
            if (auto* window=state->session->mirrorWindow()) {
                if (window->isMinimized()) window->showNormal();
                else window->show();
                window->raise();window->activateWindow();
            }
            finish(display.displayId,{}); return;
        }
    });
    timeout->start(30000); poll->start(50);
}

void MirrorPage::launchAppInVirtualDisplay(const DeviceApp& app)
{
    if (!Scrcpy::hasVideoDecoder())
    {
        const QString hint = QCoreApplication::translate("rs4a", 
            "未找到 FFmpeg 解码库，无法显示画面。\n"
            "Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，"
            "再以 -DFFMPEG_ROOT=<msys2>/ucrt64 重新 configure。");
        notifyError(this, QCoreApplication::translate("rs4a", "画面解码不可用"), hint);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "启动 %1 失败：%2").arg(app.name, hint));
        return;
    }

    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn || !SessionBus::instance()->deviceConnected())
    {
        m_pendingAppAction = PendingAppAction::Launch;
        m_pendingAppActionApp = app;
        m_pendingAppActionShortcut = {};
        log(QCoreApplication::translate("rs4a", "尚未连接，先请求建立会话；连上后会为 %1 打开虚拟屏…").arg(app.name));
        SessionBus::instance()->requestConnect();
        return;
    }

    if (m_deviceSize.isEmpty() || m_deviceSizeSerial != conn->serial())
    {
        // 分辨率还不知道：先查 `wm size`，回来再继续。缓存一次即可 —— 一次连接里不会变。
        //
        // serial 取**当前这条会话**的，而不是扫描时记下的 m_appSerial：设备可能已经换过，
        // 拿旧序列号去查会问到另一台（或者干脆查不到）。
        m_pendingAppPackage = app.package;
        m_pendingAppTitle = app.name;
        m_pendingAppIntent.clear(); // “启动”不用 adb intent，走 START_APP
        m_pendingAppLabel.clear();
        m_wmSizeRequestSerial = conn->serial();
        log(QCoreApplication::translate("rs4a", "正在查询设备分辨率…"));
        m_appWmSize->start(QStringList{QStringLiteral("-s"),
                                       conn->serial(),
                                       QStringLiteral("shell"),
                                       QStringLiteral("wm"),
                                       QStringLiteral("size")});
        return;
    }

    findMainTaskThenLaunch(app.package, app.name, app.name);
}

void MirrorPage::findMainTaskThenLaunch(const QString& package,
                                        const QString& label,
                                        const QString& title)
{
    // 这一步只是“先看看有没有现成的”，失败也按普通启动走 —— 多开一个任务
    // 总比点了没反应好。
    m_stackListPackage = package;
    m_stackListLabel = label;
    m_stackListTitle = title;

    log(QCoreApplication::translate("rs4a", "正在检查 %1 是否在主屏运行…").arg(package));
    m_appStackList->start(QStringList{QStringLiteral("-s"),
                                      appAdbSerial(),
                                      QStringLiteral("shell"),
                                      QStringLiteral("am"),
                                      QStringLiteral("stack"),
                                      QStringLiteral("list")});
}

void MirrorPage::onAppStackListFinished(bool ok, const QString& output, const QString& errorMessage)
{
    const QString package = m_stackListPackage;
    const QString label = m_stackListLabel;
    const QString title = m_stackListTitle;
    m_stackListPackage.clear();
    m_stackListLabel.clear();
    m_stackListTitle.clear();

    if (package.isEmpty())
    {
        return;
    }

    int rootTaskId = 0;
    if (ok)
    {
        // 仅处理主屏（display 0）：若应用已在虚拟屏中，应直接激活已有窗口，而非跨虚拟屏迁移
        rootTaskId = Utils::findRootTaskForPackage(output, package, 0);
    }
    else
    {
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "查找主屏任务失败（%1），按常规启动流程处理").arg(errorMessage));
    }

    if (rootTaskId > 0)
    {
        log(QCoreApplication::translate("rs4a", "检测到 %1 正在主屏运行（根任务 ID：%2），正在迁移至虚拟屏")
                .arg(package)
                .arg(rootTaskId));
    }

    startAppDisplaySession(package, {}, label, title, rootTaskId);
}

void MirrorPage::onAppMoveTaskFinished(bool ok, const QString& output, const QString& errorMessage)
{
    MirrorSession* session = m_moveSession.data();
    const QString package = m_movePackage;
    const QString label = m_moveLabel;
    const int movedTask = m_moveTaskId;
    m_moveSession = nullptr;
    m_movePackage.clear();
    m_moveLabel.clear();
    m_moveTaskId = 0;

    // 任务迁移结束（无论成功或失败）后释放该任务的在途锁定状态
    const bool forkedMove = m_forkingTasks.contains(movedTask);
    if (movedTask > 0)
    {
        m_forkingTasks.remove(movedTask);
    }

    // am 的失败判定：退出码非 0，或输出中包含 Exception / Error
    const bool failed = !ok
                        || output.contains(QLatin1String("Exception"))
                        || output.contains(QLatin1String("Error:"));
    if (!failed)
    {
        log(QCoreApplication::translate("rs4a", "已将应用 %1 迁移至虚拟屏").arg(package));
        startNextTaskMove();
        return;
    }

    QString reason = errorMessage.trimmed();
    if (reason.isEmpty())
    {
        reason = output.trimmed();
    }
    if (reason.isEmpty())
    {
        reason = QCoreApplication::translate("rs4a", "am display move-stack 没有返回原因");
    }

    log(LogLevel::Error, QCoreApplication::translate("rs4a", "搬移 %1 失败：%2").arg(package, reason));
    if (forkedMove && movedTask > 0)
    {
        m_forkIgnoredTasks.insert(movedTask);
    }
    notifyError(this, QCoreApplication::translate("rs4a", "搬移失败"),
                QStringLiteral("%1：%2").arg(label.isEmpty() ? package : label, reason));

    // 空窗口没有意义：搬移失败就收掉，别留一块黑屏让用户猜。
    if (session)
    {
        session->stop();
    }
    startNextTaskMove();
}

bool MirrorPage::startAppDisplaySession(const QString& package,
                                        const QStringList& intentArgs,
                                        const QString& label,
                                        const QString& title,
                                        int moveRootTaskId,
                                        bool forked,
                                        int sourceDisplayId, const QString& shortcutId, bool externalAction)
{
    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn || package.isEmpty())
    {
        return false;
    }

    // 虚拟屏尺寸遵循设备主屏实际分辨率，未知时需先查询确认
    if (m_deviceSize.isEmpty() || m_deviceSizeSerial != conn->serial())
    {
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "尚未获取设备分辨率，无法创建虚拟屏"));
        return false;
    }

    // 防止 newDisplay 为空导致服务端尺寸解析异常。
    // 如果该应用窗口已在运行，直接激活至前台，避免重复创建。
    QString key = displayKey(package, intentArgs);
    if (forked)
    {
        key += QStringLiteral("\n#task:%1").arg(moveRootTaskId);
    }
    if (MirrorSession* existing = appDisplayFor(key))
    {
        log(QCoreApplication::translate("rs4a", "虚拟屏窗口已存在，已激活至前台"));
        if (MirrorWindow* window = existing->mirrorWindow())
        {
            window->raise();
            window->activateWindow();
        }
        return true;
    }

    const QString serial = conn->serial();
    ensureSmallWindowIdentity(serial);
    if (moveRootTaskId <= 0 && !m_smallWindowIdentityLoaded)
    {
        // 规则决定虚拟屏 server 的启动模式，必须在创建会话前拿到设备身份；
        // 探针回来后会再走一遍这里，保证首次启动就带上正确模式。
        m_pendingDisplayLaunches.append(PendingDisplayLaunch{
            package, intentArgs, label, title, moveRootTaskId, forked, sourceDisplayId, shortcutId});
        return true;
    }
    const bool smallWindowCompat = smallWindowMatchesForSerial(serial);

    // ⚠️ 这里必须**自建 server**，不能像“桌面”那样 attach 那条常驻连接：
    //    new_display= 是**启动参数**，那条常驻连接投的是主屏，改不了。
    //    代价是设备上会同时有两个 scrcpy server。
    Scrcpy::ServerParams params = conn->params();
    // 用主屏分辨率确定初始窗口比例，实际建屏尺寸由窗口客户区决定。
    // Android DPI 基准是 160；桌面 1.75× 缩放对应 280dpi。
    const qreal dpr = QGuiApplication::primaryScreen()
                          ? QGuiApplication::primaryScreen()->devicePixelRatio()
                          : 1.0;
    const int virtualDpi = qBound(120, qRound(160.0 * dpr), 640);
    const QJsonArray restoreCandidates = (forked || externalAction) ? QJsonArray() : m_backgroundTasks.value(key);
    const QSize displaySize = m_deviceSize;
    params.newDisplay = QStringLiteral("%1x%2/%3")
                            .arg(displaySize.width())
                            .arg(displaySize.height())
                            .arg(virtualDpi);
    // 窗口尺寸同步：应用窗口的 flex 虚拟屏跟随窗口大小（含 DPI 同步），
    // 上一轮只撤回了服务端“超出编码器能力时保持比例”的约束，这里保持不变。
    params.flexDisplay = true;
    // 应用窗口不自己采音频：设备音频由常驻连接统一采集（它带 audio=true，采集由
    // AUDIO_ENABLE/DISABLE 门控），多开一路只会重复抓、还可能重复静音。
    params.audio = conn->hasNativeAudio();
    // 虚拟屏的输入法：系统默认把 IME 放到主屏（fallback），这块屏上点输入框看不到
    // 键盘。传 local 让 IME 出现在这块虚拟屏上（服务端会在退出时还原策略）。
    params.displayImePolicy = QStringLiteral("local");
    // UiAutomation 一台设备只能注册一个：ime_bridge 只由常驻连接开，这里必须关掉，
    // 否则第二路 server 注册失败（应用窗口的画面照常，但 IME 桥接会报错）。
    params.imeBridge = false;
    // 命中设备的应用直接以 freeform 小窗方式启动，后续 task watch 负责铺满屏幕。
    params.launchWindowingMode = smallWindowCompat ? SmallWindowCompat::kFreeformWindowingMode : 0;

    auto* session = new MirrorSession(this);
    const QString windowTitle = title.isEmpty() ? (label.isEmpty() ? package : label) : title;
    session->setWindowTitleText(windowTitle);
    session->setTaskbarAppPackage(package);
    if (m_appSerial == conn->serial())
    {
        session->setWindowIcon(m_appWindowIcons.value(package));
    }
    session->setWindowMemoryIdentity(conn->serial(), key);
    connect(session, &MirrorSession::logMessage, this, [](const QString& line) { log(line); });
    connect(session, &MirrorSession::finished, this, [this, session](const QString& reason) {
        onAppSessionFinished(session, reason);
    });
    // 虚拟屏 id 到手才能把欠着的那条 intent 送进这块屏（“启动”不需要）。
    connect(session, &MirrorSession::virtualDisplayIdChanged, this,
            [this, session](int displayId) { onAppDisplayIdReady(session, displayId); });
    connect(session, &MirrorSession::videoSessionReady, this,
            [this, session]() { onAppVideoReady(session); });

    if (moveRootTaskId > 0)
    {
        // 搬移：不发 START_APP，任务由 am display move-stack 搬进来。
        // 生命周期目标仍由 session 接管：应用退出时自动关闭对应窗口
        session->setVirtualBackTarget(package);
        log(QCoreApplication::translate("rs4a", "正在将 %1（根任务 ID：%2）迁移至虚拟屏（%3）…")
                .arg(package)
                .arg(moveRootTaskId)
                .arg(params.newDisplay));
    }
    else if (!restoreCandidates.isEmpty())
    {
        session->setVirtualBackTarget(backTargetPackage(package, intentArgs));
        log(QCoreApplication::translate("rs4a", "正在恢复 %1 的后台任务…").arg(windowTitle));
    }
    else if (intentArgs.isEmpty() && !externalAction)
    {
        // 常规启动：由 scrcpy 协议启动应用
        session->setStartApp(package);
        log(QCoreApplication::translate("rs4a", "在虚拟屏 %1 上打开 %2…").arg(params.newDisplay, package));
    }
    else
    {
        log(QCoreApplication::translate("rs4a", "正在为 %1 创建虚拟屏（%2）…")
                .arg(package, params.newDisplay));
    }

    m_appDisplays.append(AppDisplay{session, key, package, label, windowTitle, -1, intentArgs,
                                    moveRootTaskId, moveRootTaskId > 0 ? moveRootTaskId : -1,
                                    sourceDisplayId});
    m_appDisplays.last().shortcutId = shortcutId;
    m_appDisplays.last().restoreCandidates = restoreCandidates;
    ensureSmallWindowIdentity(serial);
    m_appDisplays.last().smallWindowCompat = smallWindowCompat;
    m_appDisplays.last().launchWindowingMode = params.launchWindowingMode;
    connect(session, &MirrorSession::backgroundRequested, this,
            [this, session] { backgroundAppSession(session); });
    // 音频定向：应用窗口只抓这个应用的音频，主屏其他应用的声音不会被带过来。
    session->setAudioTargetPackage(package);
    if (externalAction) session->setVirtualBackTarget(package);
    session->start(conn->serial(), params);

    if (moveRootTaskId > 0)
    {
        QTimer::singleShot(30000, session, [this, session]() {
            for (const AppDisplay& display : std::as_const(m_appDisplays))
            {
                if (display.session == session && display.moveRootTaskId > 0
                    && (display.displayId <= 0 || !display.videoReady))
                {
                    log(LogLevel::Warn, QCoreApplication::translate("rs4a", "等待虚拟屏和编码器超时，取消搬移 task %1")
                                            .arg(display.moveRootTaskId));
                    session->stop();
                    return;
                }
            }
        });
    }

    // start() 是异步的，失败会在之后经 finished 回来，这里不预判成败。
    return true;
}

void MirrorPage::forceStopApp(const DeviceApp& app)
{
    const QString serial = appAdbSerial();
    if (serial.isEmpty())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "没有已知的设备，无法强行终止 %1").arg(app.package));
        return;
    }

    log(QCoreApplication::translate("rs4a", "强行终止 %1").arg(app.package));
    m_appForceStop->start(QStringList{QStringLiteral("-s"),
                                      serial,
                                      QStringLiteral("shell"),
                                      QStringLiteral("am"),
                                      QStringLiteral("force-stop"),
                                      app.package});

    // 正开着这个应用的虚拟屏窗口：内容已经被杀掉了，窗口留着只会是一片黑。
    // 顺手收掉，免得看起来像"终止没生效"。
    //
    // 只关**"看这个应用"那一个**（key 就是包名）：它的设置页窗口、别的应用的窗口
    // 都照旧开着（多路并存，见 m_appDisplays 的说明）。
    // 先把指针取出来再 stop()：stop() 会同步经 onAppSessionFinished 改 m_appDisplays，
    // 拿着指向列表元素的引用去跨越那次调用是自找麻烦。
    if (MirrorSession* target = appDisplayFor(app.package))
    {
        log(QCoreApplication::translate("rs4a", "应用正在虚拟屏中显示，正在关闭对应投屏窗口…"));
        target->stop(); // teardown 会经由 onAppSessionFinished 从显示列表中移除
    }
}

void MirrorPage::openAppSettings(const DeviceApp& app)
{
    if (!Scrcpy::hasVideoDecoder())
    {
        const QString hint = QCoreApplication::translate("rs4a", 
            "未找到 FFmpeg 解码库，无法显示画面。\n"
            "Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，"
            "再以 -DFFMPEG_ROOT=<msys2>/ucrt64 重新 configure。");
        notifyError(this, QCoreApplication::translate("rs4a", "画面解码不可用"), hint);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "打开 %1 的应用设置失败：%2").arg(app.name, hint));
        return;
    }

    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn || !SessionBus::instance()->deviceConnected())
    {
        m_pendingAppAction = PendingAppAction::Settings;
        m_pendingAppActionApp = app;
        m_pendingAppActionShortcut = {};
        log(QCoreApplication::translate("rs4a", "尚未连接，先请求建立会话；连上后会打开 %1 的应用设置…").arg(app.name));
        SessionBus::instance()->requestConnect();
        return;
    }

    // 详情页是**任意 intent**，START_APP 送不进去（它只认应用包名，只会拉起应用自己的
    // 入口 Activity）。所以为它单开一路虚拟屏，等 id 到手再用 am start --display 送进去
    // （见 onAppDisplayIdReady）。
    //
    // 单开而不是借用应用自己那个窗口：借的话会把应用从它自己的屏上顶掉
    // （同一块屏上两套界面打架），而且用户看应用和看设置本来就是两种意图。
    const QStringList intent{
        QStringLiteral("-f"),
        QStringLiteral("0x10000000"),
        QStringLiteral("-n"),
        QStringLiteral("com.android.settings/.applications.InstalledAppDetails"),
        QStringLiteral("-d"),
        QStringLiteral("package:%1").arg(app.package)};

    if (m_deviceSize.isEmpty() || m_deviceSizeSerial != conn->serial())
    {
        // 与“启动”同一条路：分辨率还不知道就先查，回来再继续。
        m_pendingAppPackage = app.package;
        m_pendingAppIntent = intent;
        m_pendingShortcutId.clear();
        m_pendingAppLabel = QCoreApplication::translate("rs4a", "应用设置");
        m_pendingAppTitle = app.name;
        m_wmSizeRequestSerial = conn->serial();
        log(QCoreApplication::translate("rs4a", "正在查询设备分辨率…"));
        m_appWmSize->start(QStringList{QStringLiteral("-s"),
                                       conn->serial(),
                                       QStringLiteral("shell"),
                                       QStringLiteral("wm"),
                                       QStringLiteral("size")});
        return;
    }

    startAppDisplaySession(app.package, intent, QCoreApplication::translate("rs4a", "应用设置"), app.name);
}

void MirrorPage::openShortcut(const DeviceApp& app, const AppShortcut& shortcut)
{
    if (!Scrcpy::hasVideoDecoder())
    {
        const QString hint = QCoreApplication::translate("rs4a", 
            "未找到 FFmpeg 解码库，无法显示画面。\n"
            "Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，"
            "再以 -DFFMPEG_ROOT=<msys2>/ucrt64 重新 configure。");
        notifyError(this, QCoreApplication::translate("rs4a", "画面解码不可用"), hint);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "打开 %1 失败：%2").arg(shortcut.label, hint));
        return;
    }

    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn || !SessionBus::instance()->deviceConnected())
    {
        m_pendingAppAction = PendingAppAction::Shortcut;
        m_pendingAppActionApp = app;
        m_pendingAppActionShortcut = shortcut;
        log(QCoreApplication::translate("rs4a", "尚未连接，先请求建立会话；连上后会打开 %1 的“%2”…")
                .arg(app.name, shortcut.label));
        SessionBus::instance()->requestConnect();
        return;
    }

    if (m_deviceSize.isEmpty() || m_deviceSizeSerial != conn->serial())
    {
        m_pendingAppPackage = app.package;
        m_pendingAppIntent = shortcut.intentArgs;
        m_pendingShortcutId = shortcut.id;
        m_pendingAppLabel = shortcut.label;
        m_pendingAppTitle = app.name;
        m_wmSizeRequestSerial = conn->serial();
        log(QCoreApplication::translate("rs4a", "正在查询设备分辨率…"));
        m_appWmSize->start(QStringList{QStringLiteral("-s"),
                                       conn->serial(),
                                       QStringLiteral("shell"),
                                       QStringLiteral("wm"),
                                       QStringLiteral("size")});
        return;
    }

    startAppDisplaySession(app.package, shortcut.intentArgs, shortcut.label, app.name, 0, false, 0, shortcut.id);
}

void MirrorPage::onAppsWmSizeFinished(bool ok, const QString& output, const QString& errorMessage)
{
    const QString package = m_pendingAppPackage;
    const QString title = m_pendingAppTitle;
    const QStringList intent = m_pendingAppIntent;
    const QString shortcutId = std::exchange(m_pendingShortcutId, QString());
    const QString label = m_pendingAppLabel;
    const QString serial = m_wmSizeRequestSerial;
    m_wmSizeRequestSerial.clear();
    m_pendingAppPackage.clear();
    m_pendingAppTitle.clear();
    m_pendingAppIntent.clear();
    m_pendingAppLabel.clear();

    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn || !SessionBus::instance()->deviceConnected() || conn->serial() != serial)
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "设备已切换，忽略旧设备的分辨率查询结果"));
        return;
    }

    if (!ok)
    {
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "查询设备分辨率失败：%1").arg(errorMessage));
        return;
    }

    m_deviceSize = Utils::parseWmSize(output);
    m_deviceSizeSerial = serial;
    if (m_deviceSize.isEmpty())
    {
        log(LogLevel::Error,
            QCoreApplication::translate("rs4a", "没能从 wm size 的输出里认出分辨率：%1").arg(output.trimmed()));
        return;
    }

    log(QCoreApplication::translate("rs4a", "设备分辨率 %1x%2").arg(m_deviceSize.width()).arg(m_deviceSize.height()));

    if (!package.isEmpty())
    {
        // intent 为空 = 当初是“启动”触发的查询；非空 = “应用设置”/快捷项这类。
        if (intent.isEmpty())
        {
            // “启动”先看主屏有没有现成任务：有就搬，没有才新建。
            findMainTaskThenLaunch(package, label, title);
        }
        else
        {
            startAppDisplaySession(package, intent, label, title, 0, false, 0, shortcutId);
        }
    }
}

void MirrorPage::showAppMenu(const DeviceApp& app, ElaPushButton* opener)
{
    // 顺序照约定的最终形态：
    //   启动（虚拟屏） / 在主屏幕启动 / 强行终止 / 应用设置 / ------ / 应用注册的别的选项
    //
    // “启动”与行内那颗 ▶ 是同一件事（同一个函数），列在这里只是让人不必去猜
    // 行内那颗按钮到底做了什么。
    auto* menu = new ElaMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    m_appMenu = menu;

    // 按钮可能在菜单还开着的时候被删（刷新应用列表会重建所有行），
    // 所以这里只留一个会自己变空的引用，下面所有访问都走它。
    const QPointer<ElaPushButton> openerGuard(opener);

    // 菜单关掉了。这里要不要**主动取消勾选**，取决于它是**怎么**关的 —— 一刀切一定错一半：
    //
    //   按下按钮关掉（"再点击消失"）：松开那一下**还会漏到按钮上**，Qt 会把它从
    //       checked=true 翻成 false。我们若抢先在这儿取消勾选，松开就会从 false
    //       翻成 **true** —— 菜单立刻重弹（这就是先前那个 bug 的根源）。
    //       => 什么都别动，让它自然翻过去。
    //
    //   Esc / 点到别处关掉：没有漏过来的事件，不主动取消的话按钮就停在勾选态，
    //       用户得白点一下才能回到未勾选（"esc 收回菜单后要多点一下"）。
    //       => 主动取消勾选。
    //
    // 判据用两个信号合起来，都是确定性的、没有时间闸门：
    //   · aboutToHide 时的 mouseButtons != 0  -> 这次关闭是被**一次鼠标按下**引起的
    //     （实测：按下关掉时是 0x1，Esc 关掉时是 0x0）
    //   · 那一刻光标是否落在这颗按钮里   -> 那次按下是不是按在**本按钮**上
    //     （按在别处也会让菜单关，但漏过来的事件不会打到我们按钮上）
    connect(menu, &QMenu::aboutToHide, this, [this, openerGuard, menu]() {
        // 用 QPointer 取：应用列表刷新会 rebuildAppRows() 把整行删掉，而菜单可能还开着
        // （或它的 aboutToHide 还没发到）。裸指针到这里就是野指针 —— 2026-11-25 那次
        // 崩溃（QAbstractButton::setChecked 的 this 指向已释放内存）就是它。
        ElaPushButton* opener = openerGuard.data();
        const bool closedByPress = (QApplication::mouseButtons() != Qt::NoButton);
        const bool pressWasOnOpener =
            closedByPress && opener != nullptr
            && opener->rect().contains(opener->mapFromGlobal(QCursor::pos()));

        // 顺序要紧：**先**把 m_appMenu 清掉，下面 setChecked() 会同步发 toggled(false)，
        // 那条分支看到 m_appMenu 还是自己就会再 close() 一次。
        if (m_appMenu == menu)
        {
            m_appMenu = nullptr;
        }

        if (opener && opener->isChecked() && !pressWasOnOpener)
        {
            opener->setChecked(false); // 发 toggled(false) -> 那里把底色也还原
        }
    });

    // 菜单项的图标。字体与颜色都在**这里**取，不用缓存也不用监听主题变化 ——
    // 菜单本来就是每次点击重新 new 一个（见 rebuildAppRows 里那颗按钮），
    // 所以每次弹出都自然跟随当前主题。
    //
    // 字体里没有某个码位时 glyphIcon() 返回空 QIcon，这里就**不设** ——
    // 设了会画成豆腐块，比没图标难看。
    const QString iconFamily = pickIconFamily();
    const QColor iconColor = ElaThemeColor(eTheme->getThemeMode(), BasicText);
    const auto setGlyph = [&iconFamily, &iconColor](QAction* action, ushort codePoint) {
        const QIcon icon = Utils::glyphIcon(iconFamily, codePoint, iconColor, kMenuIconPx);
        if (!icon.isNull())
        {
            action->setIcon(icon);
        }
    };

    QAction* actLaunchVirtual = menu->addAction(QCoreApplication::translate("rs4a", "启动"));
    actLaunchVirtual->setToolTip(
        QCoreApplication::translate("rs4a", "在独立的虚拟屏里打开；主屏上已经开着的话，把那个任务整体搬过去，不重启"));
    setGlyph(actLaunchVirtual, kGlyphPlay);
    connect(actLaunchVirtual, &QAction::triggered, this,
            [this, app]() { launchAppInVirtualDisplay(app); });

    QAction* actLaunchMain = menu->addAction(QCoreApplication::translate("rs4a", "在主屏幕启动"));
    actLaunchMain->setToolTip(QCoreApplication::translate("rs4a", "直接在主屏幕上把应用切到前台"));
    setGlyph(actLaunchMain, kGlyphLaunchOnMain);
    connect(actLaunchMain, &QAction::triggered, this,
            [this, app]() { launchAppOnMainDisplay(app); });

    QAction* actForceStop = menu->addAction(QCoreApplication::translate("rs4a", "强行终止"));
    actForceStop->setToolTip(QCoreApplication::translate("rs4a", "杀掉应用进程（am force-stop），不重新启动"));
    setGlyph(actForceStop, kGlyphForceStop);
    connect(actForceStop, &QAction::triggered, this, [this, app]() { forceStopApp(app); });

    QAction* actSettings = menu->addAction(QCoreApplication::translate("rs4a", "应用设置"));
    actSettings->setToolTip(
        QCoreApplication::translate("rs4a", "在它自己的一块虚拟屏窗口里打开应用详情页（权限、存储、通知…）"));
    setGlyph(actSettings, kGlyphAppSettings);
    connect(actSettings, &QAction::triggered, this, [this, app]() { openAppSettings(app); });

    QAction* separator = menu->addSeparator();

    // 应用**自己注册**的入口 —— 长按桌面图标时系统列出来的那些（扫一扫、新建日程…）。
    //
    // 来源是 dumpsys shortcut（见 Utils::parseShortcuts）：那里连 intent 一起给了，
    // 所以能原样重建出 am start。点一项就为它单开一路虚拟屏，把 intent 用
    // `am start --display <id>` 送进去 —— 与“应用设置”同一条路。
    //
    // ⚠️ 其中一部分**必然打不开**：目标界面若没有导出（non-exported），系统会拒绝，
    //    连 adb shell 都没这个权限（详见 Utils::amStartFailureReason）。所以这里
    //    **照列不误**，拉不起来时由 onAppIntentFinished 弹窗说清原因 ——
    //    筛掉它们反而会变成"为什么我这里没有扫一扫"这种更难查的困惑。
    const QList<AppShortcut> shortcuts = m_shortcuts.value(app.package);
    if (shortcuts.isEmpty())
    {
        // 没有快捷项就把它自己加的那条分隔线撤掉，别留一条悬空的横线。
        // 按指针撤而不是 actions().last()：后者依赖"它恰好是最后一个"，脆。
        menu->removeAction(separator);
    }
    for (const AppShortcut& shortcut : shortcuts)
    {
        QAction* act = menu->addAction(shortcut.label);
        act->setToolTip(QCoreApplication::translate("rs4a", "在它自己的虚拟屏窗口里打开这个入口"));
        connect(act, &QAction::triggered, this,
                [this, app, shortcut]() { openShortcut(app, shortcut); });
    }

    // 非阻塞弹出。**刻意不用 exec()**：
    //
    //   · exec() 跑嵌套事件循环，"菜单关了"只能靠它返回来得知 —— 而返回之前那段
    //     重入窗口正是这次 bug 的现场（日志里 17:32:50 那次：菜单在按下时关掉，
    //     松开漏到按钮上又开一个）。
    //   · popup() 立刻返回，菜单生命周期由 aboutToHide 统一收尾，没有嵌套循环，
    //     也就没有那类重入。
    if (!openerGuard)
    {
        // 唯一会走到这里的可能：调用方传了空/已销毁的按钮。弹出位置无从谈起，收掉。
        menu->deleteLater();
        m_appMenu = nullptr;
        return;
    }
    menu->popup(openerGuard->mapToGlobal(QPoint(0, openerGuard->height())));
}

namespace {
QString taskOperationError(const QString& error)
{
    if (error.contains(QStringLiteral("Task is excluded from recent apps")))
        return QCoreApplication::translate("rs4a", "该任务排除了最近任务。请使用新版重新打开；应用自身排除最近任务时无法切到后台。");
    if (error.contains(QStringLiteral("Task is not present in Android recent apps")))
        return QCoreApplication::translate("rs4a", "系统未将该任务纳入最近任务列表。");
    if (error.contains(QStringLiteral("No tasks on the virtual display")))
        return QCoreApplication::translate("rs4a", "当前虚拟屏没有可以转入后台的任务。");
    if (error.contains(QStringLiteral("SecurityException")))
        return QCoreApplication::translate("rs4a", "当前 Shell 身份没有执行该任务操作所需的系统权限。");
    if (error.contains(QStringLiteral("ClassNotFoundException: android.window")))
        return QCoreApplication::translate("rs4a", "此功能需要 Android 11 及以上的任务事务接口。");
    return QCoreApplication::translate("rs4a", "任务操作未完成，具体原因已记录到程序日志。");
}
using TaskOperationDone = std::function<void(bool, QJsonObject, QString)>;
void runTaskOperation(QObject* owner, const QString& serial, const QString& operation, int display,
                      const QJsonArray& candidates, TaskOperationDone done)
{
    auto* command = new AdbCommand(owner);
    QObject::connect(command, &AdbCommand::finished, owner,
                     [command, done = std::move(done)](bool ok, const QString& output, const QString& error) {
        command->deleteLater();
        const QString marker = QStringLiteral("RSA_TASK_RESULT ");
        const int start = output.lastIndexOf(marker);
        const QJsonObject result = start >= 0
            ? QJsonDocument::fromJson(output.mid(start + marker.size()).trimmed().toUtf8()).object()
            : QJsonObject();
        const bool completed = ok && !result.isEmpty();
        done(completed, result, completed ? QString() : error.isEmpty() ? output.trimmed() : error);
    });
    QString shell = QStringLiteral("CLASSPATH=/data/local/tmp/rs4a-launch.jar app_process / com.genymobile.scrcpy.TaskLifecycle ")
        + AppLaunch::quote(operation) + QLatin1Char(' ') + QString::number(display);
    if (operation == QStringLiteral("restore"))
        shell += QLatin1Char(' ') + AppLaunch::quote(QString::fromUtf8(QJsonDocument(candidates).toJson(QJsonDocument::Compact)));
    command->start({QStringLiteral("-s"), serial, QStringLiteral("shell"), shell}, 15000);
}
}

void MirrorPage::backgroundAppSession(MirrorSession* session)
{
    for (AppDisplay& display : m_appDisplays) {
        if (display.session != session) continue;
        if (display.backgrounding || display.restoring || display.displayId <= 0 || !display.videoReady
            || display.moveRootTaskId > 0 || m_moveSession == session) return;
        display.backgrounding = true;
        ++m_taskWatchGeneration;
        const int id = display.displayId;
        const QString label = display.label.isEmpty() ? display.package : display.label;
        const QString key = display.key.section(QStringLiteral("\n#task:"), 0, 0);
        const QPointer<MirrorSession> guarded(session);
        session->setBackgroundTransition(true, true);
        log(QCoreApplication::translate("rs4a", "正在将 %1 切到 Android 后台…").arg(label));
        runTaskOperation(this, session->serial(), QStringLiteral("background"), id, {},
            [this, guarded, key, label](bool ok, QJsonObject result, const QString& error) {
                if (ok) {
                    result.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
                    QJsonArray records;
                    records.append(result);
                    for (const QJsonValue& old : m_backgroundTasks.value(key)) records.append(old);
                    m_backgroundTasks.insert(key, records);
                    log(QCoreApplication::translate("rs4a", "%1 已切到 Android 后台；再次打开将恢复原任务。").arg(label));
                    if (guarded) guarded->finishBackground();
                    return;
                }
                if (guarded) {
                    guarded->setBackgroundTransition(false);
                    for (AppDisplay& display : m_appDisplays)
                        if (display.session == guarded) display.backgrounding = false;
                }
                log(LogLevel::Error, QCoreApplication::translate("rs4a", "切到后台失败：%1").arg(error));
                notifyError(this, QCoreApplication::translate("rs4a", "切到后台失败"), taskOperationError(error));
            });
        return;
    }
}

void MirrorPage::restoreAppSession(MirrorSession* session, int displayId)
{
    for (const AppDisplay& display : std::as_const(m_appDisplays)) {
        if (display.session != session) continue;
        const QString key = display.key;
        const QPointer<MirrorSession> guarded(session);
        session->setBackgroundTransition(true);
        runTaskOperation(this, session->serial(), QStringLiteral("restore"), displayId, display.restoreCandidates,
            [this, guarded, key, displayId](bool ok, const QJsonObject& result, const QString& error) {
                if (!guarded) return;
                AppDisplay* target = nullptr;
                for (AppDisplay& display : m_appDisplays) if (display.session == guarded) { target = &display; break; }
                if (!target) return;
                target->restoring = false;
                target->restoreCandidates = {};
                if (!ok) {
                    target->pendingIntent.clear();
                    target->moveRootTaskId = 0;
                    guarded->setBackgroundTransition(false);
                    notifyError(this, QCoreApplication::translate("rs4a", "恢复后台任务失败"), taskOperationError(error));
                    log(LogLevel::Error, QCoreApplication::translate("rs4a", "恢复后台任务失败：%1").arg(error));
                    return;
                }
                const bool restored = result.value(QStringLiteral("restored")).toBool();
                QJsonArray remaining;
                for (const QJsonValue& value : m_backgroundTasks.value(key)) {
                    const auto record = value.toObject();
                    const bool sameDevice = record.value(QStringLiteral("identity")) == result.value(QStringLiteral("identity"));
                    const bool sameBoot = record.value(QStringLiteral("boot")) == result.value(QStringLiteral("boot"));
                    if (sameDevice && (!sameBoot || !restored || record.value(QStringLiteral("id")) == result.value(QStringLiteral("id")))) continue;
                    remaining.append(value);
                }
                if (remaining.isEmpty()) m_backgroundTasks.remove(key); else m_backgroundTasks.insert(key, remaining);
                if (restored) {
                    target->pendingIntent.clear();
                    target->moveRootTaskId = 0;
                    guarded->setVirtualBackTarget(result.value(QStringLiteral("package")).toString(target->package));
                    guarded->setBackgroundTransition(false);
                    ++m_taskWatchGeneration;
                    m_taskWatch.remove(displayId);
                    log(QCoreApplication::translate("rs4a", "已恢复 %1 的原任务。").arg(target->label));
                    updateTaskWatch();
                    return;
                }
                guarded->setBackgroundTransition(false);
                log(QCoreApplication::translate("rs4a", "原后台任务已不存在，按当前请求重新打开。"));
                if (target->moveRootTaskId <= 0 && target->pendingIntent.isEmpty()) guarded->setStartApp(target->package);
                onAppDisplayIdReady(guarded, displayId);
            });
        return;
    }
}
