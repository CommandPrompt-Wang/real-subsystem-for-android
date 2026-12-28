#include "app/notificationwatcher.h"
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mainwindow.h"
#include <QCoreApplication>
#include <QShortcut>
#include <QAbstractScrollArea>
#include <QScrollBar>
#include "ElaDrawerArea.h"
#include "uistyle.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QResizeEvent>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaContentDialog.h"
#include "ElaText.h"
#include "devicewatcher.h"
#include "filesystemmount.h"
#include "homepage.h"
#include "logpage.h"
#include "mirrorpage.h"
#include "mirrorsession.h"
#include "notify.h"
#include "sessionbus.h"
#include "settingspage.h"
#include "taskbus.h"
#include "taskcenter.h"

MainWindow::MainWindow(QWidget *parent)
    : ElaWindow(parent)
{
    initWindow();
    initNavigation();
    initCloseDialog();
    initTaskCenter();

    // ADB 设备状态变化后刷新设备列表。
    DeviceWatcher::instance()->start();
    connect(DeviceWatcher::instance(), &DeviceWatcher::devicesChanged, this, [this]() {
        if (m_homePage)
        {
            m_homePage->refreshDeviceList();
        }
    });

    // 设备断开：全程序**唯一**的提示出口。
    //
    // 为什么挂在主窗口而不是发现它的那一页：
    //   · 断开常常发生在用户正看着别的页（甚至投屏子窗口）的时候，提示要落在
    //     一个"哪一页都看得见"的地方；
    //   · Toast 同一窗口只留一条，HomePage / MirrorPage 各弹一次会互相顶掉 ——
    //     这里只认 SessionBus 去重后的那一条信号。
    connect(SessionBus::instance(), &SessionBus::deviceLost, this,
            [this](const QString& serial, const QString& reason) {
                QString text = reason;
                if (!serial.isEmpty())
                {
                    text = reason.isEmpty() ? serial
                                            : QStringLiteral("%1：%2").arg(serial, reason);
                }
                if (text.isEmpty())
                {
                    text = QCoreApplication::translate("rs4a", "连接已中断。");
                }
                notifyWarning(this, QCoreApplication::translate("rs4a", "设备已断开"), text);
            });

    // 标题栏的 × ：
    //   没有投屏窗口 → 直接退出；
    //   还有投屏窗口 → 先问一句（"仍有投屏窗口，是否全部关闭并退出"）。
    //
    // 判据是**打开的投屏窗口数**，不是连接状态：
    //   · 常驻连接会一直保持着（“断开连接”按钮也已去掉），按连接判会让对话框永远弹；
    //   · 用户真正能感知的是"还有几块屏在投"，只有真有窗口时才值得确认。
    //
    // setIsDefaultClosed(false) 关掉 ELA 自己的默认关闭，把这件事完全交给这里。
    setIsDefaultClosed(false);
    connect(this, &MainWindow::closeButtonClicked, this, [this]() {
        if (MirrorSession::openWindowCount() == 0)
        {
            close();
            return;
        }
        m_closeDialog->exec();
    });
}

MainWindow::~MainWindow()
{
    if (!m_shuttingDown)
    {
        DeviceWatcher::instance()->stop();
    }
}

void MainWindow::initTaskCenter()
{
    m_taskCenter = new TaskCenter(this);
    m_taskCenter->move(16, height() - m_taskCenter->height() - 16);
    m_taskCenter->raise();

    // 启动顺序：应用列表&图标 → 手机磁盘 → 电脑磁盘。
    //
    // 以前三件事几乎同时开始（各自被设备切换的信号点着），全都压在同一条 adb 上，
    // 日志里互相穿插，任何一步超时都会连累另外两步。这里用一个 250ms 的轮询
    // 逐级推进：当前这一级没有任务在跑就进入下一级。每级另有超时兜底 ——
    // 设备不在、开关关着的时候压根不会产生任务，不能干等。
    setProperty("startupStage", 0);
    setProperty("startupStageAt", QDateTime::currentMSecsSinceEpoch());
    m_startupPoll = new QTimer(this);
    m_startupPoll->setInterval(250);
    connect(m_startupPoll, &QTimer::timeout, this, &MainWindow::advanceStartup);
    m_startupPoll->start();
    advanceStartup();
}

void MainWindow::advanceStartup()
{
    const TaskBus* bus = TaskBus::instance();
    static constexpr qint64 kWaitForScanMs = 3000;      // 等应用扫描"开始"
    static constexpr qint64 kAppsTimeoutMs = 60000;     // 扫描 + 图标最多等这么久
    static constexpr qint64 kPhoneDiskTimeoutMs = 90000;

    auto stage = static_cast<StartupStage>(property("startupStage").toInt());
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed = now - property("startupStageAt").toLongLong();
    const auto enter = [this, now](StartupStage next) {
        setProperty("startupStage", static_cast<int>(next));
        setProperty("startupStageAt", now);
    };

    const bool busy = bus->hasRunning();
    switch (stage)
    {
    case StartupStage::Apps:
        if (bus->isEmpty() && elapsed < kWaitForScanMs)
        {
            return; // 扫描还没开始（设备刚切过来），给它一点时间
        }
        if (busy && elapsed < kAppsTimeoutMs)
        {
            return;
        }
        enter(StartupStage::PhoneDisk);
        if (m_filesystemMount)
        {
            m_filesystemMount->refresh();
        }
        return;
    case StartupStage::PhoneDisk:
        if (busy && elapsed < kPhoneDiskTimeoutMs)
        {
            return;
        }
        enter(StartupStage::PcDisk);
        if (m_homePage)
        {
            m_homePage->allowAutoStorage();
        }
        return;
    case StartupStage::PcDisk:
        if (m_startupPoll)
        {
            m_startupPoll->stop();
        }
        return;
    }
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    ElaWindow::resizeEvent(event);
    if (m_taskCenter)
    {
        // 左下角留 16px 边距，压在导航栏上方。
        m_taskCenter->move(16, height() - m_taskCenter->height() - 16);
        m_taskCenter->raise();
    }
}

void MainWindow::closeEvent(QCloseEvent* event){
    ElaWindow::closeEvent(event);
    if (event->isAccepted() && !m_shuttingDown)
    {
        m_shuttingDown = true;
        DeviceWatcher::instance()->stop();
        SessionBus::instance()->requestShutdown();
    }
}

void MainWindow::initCloseDialog()
{
    m_closeDialog = new ElaContentDialog(this);

    // 换掉默认那套文案 —— 它写的是"确定要退出程序吗"，这里要说清楚还有连接。
    auto* body = new QWidget(m_closeDialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(15, 25, 15, 10);
    auto* title = new ElaText(QCoreApplication::translate("rs4a", "退出"), UiStyle::FontDialogTitle, body);
    title->setWordWrap(false);
    auto* subTitle = new ElaText(QCoreApplication::translate("rs4a", "仍有投屏窗口，是否全部关闭并退出？"), UiStyle::FontItemTitle, body);

    // ⚠️ 必须关掉折行，否则文字会被裁掉一半。
    //
    // ElaText 构造函数里写死了 setWordWrap(true)，而**折行** QLabel 的 minimumSizeHint
    // 只按“最长的那个词”算、不是整行文本 —— 于是本对话框的最小高度撑不出第二行，
    // 文案一长就被裁。关掉折行后最小宽度等于整行文本宽度，对话框会自己加宽到放得下。
    // （同一个坑 homepage.cpp 的状态标签那儿也踩过，那里也是这么解的。）
    subTitle->setWordWrap(false);

    layout->addWidget(title);
    layout->addSpacing(2);
    layout->addWidget(subTitle);
    layout->addStretch();
    m_closeDialog->setCentralWidget(body);

    m_closeDialog->setLeftButtonText(QCoreApplication::translate("rs4a", "取消"));
    m_closeDialog->setMiddleButtonText(QCoreApplication::translate("rs4a", "最小化"));
    m_closeDialog->setRightButtonText(QCoreApplication::translate("rs4a", "全部关闭并退出"));

    // 取消：什么都不做，对话框自己会关（ElaContentDialog 左键带关闭动画）。
    // 最小化：它不像左右键那样自动关，得自己关掉再最小化。
    connect(m_closeDialog, &ElaContentDialog::middleButtonClicked, this, [this]() {
        m_closeDialog->close();
        showMinimized();
    });

    // 所有关闭入口统一由 closeEvent 收尾。
    connect(m_closeDialog, &ElaContentDialog::rightButtonClicked, this, [this]() {
        close();
    });
}

void MainWindow::initWindow()
{
    // 产品名（带 ™）：标题栏（ElaAppBar 画的）、任务栏、Alt-Tab 读的都是这个。
    setWindowTitle("Real Subsystem for Android™");
    resize(1200, 760);

    // 标题栏右侧多给一个“主题切换”按钮（浅色 / 深色）
    setWindowButtonFlag(ElaAppBarType::ThemeChangeButtonHint);

    // 导航栏顶部那块“头像 + 标题 + 副标题”的卡片整个关掉：
    //   · 头像是 ElaWidgetTools 写死的 Cirno，跟本程序没关系；
    //   · 标题/副标题和窗口标题重复，还白占 84px 高度。
    // 关掉后 _userCardLayout 的边距会一并归零、两个控件都隐藏（占 0 高），
    // 导航项自然顶到导航栏最上面，不需要另外挪坐标。
    setUserInfoCardVisible(false);
}

void MainWindow::initNavigation()
{
    // 第一个 addPageNode() 会成为启动时显示的页面。
    m_homePage = new HomePage(this);
    addPageNode(QCoreApplication::translate("rs4a", "连接到设备"), m_homePage, ElaIconType::House);

    // 投屏单独一页：连接与"把画面显示出来"是两件事，
    // 而且投屏可以开多路（每路一个窗口），不该挤在连接页里。
    // 设备上的桌面应用列表（MAIN/LAUNCHER）也在这一页的“应用”区。
    auto* mirrorPage = new MirrorPage(this);
    m_homePage->notificationWatcher()->setTargetResolver(
        [mirrorPage](const QString& serial,const QString& package,const QString& title,QObject* owner,NotificationWatcher::TargetReady ready) {
            mirrorPage->prepareNotificationDisplay(serial,package,title,owner,std::move(ready));
        });
    addPageNode(QCoreApplication::translate("rs4a", "投屏"), mirrorPage, ElaIconType::MobileScreen);

    // 设置页的 key 要留一份：功能完整性抽屉里的“设置”链接靠它跳转。
    // Ela 的页面 key 是随机生成的，addPageNode 不返回；但它会写到页面控件的
    // ElaPageKey 动态属性上（ElaWindow::navigation(pageKey) 就认这个 key）。
    auto* settingsPage = new SettingsPage(this);
    auto* filesystemMount = new FilesystemMount(this);
    m_filesystemMount = filesystemMount;
    connect(m_homePage, &HomePage::filesystemMountRequested,
            filesystemMount, &FilesystemMount::toggleMount);
    connect(filesystemMount, &FilesystemMount::buttonStateChanged,
            m_homePage, &HomePage::setFilesystemMountButton);
    connect(filesystemMount, &FilesystemMount::mountSucceeded, this,
            [this](const QString& drive, bool rootMount) {
                if (rootMount) {
                    notifyWarning(this, QCoreApplication::translate("rs4a", "Root 挂载成功（%1）").arg(drive),
                                  QCoreApplication::translate("rs4a", "Root 权限可访问敏感系统文件。写入时请注意换行格式等兼容性问题，误改可能导致系统异常，请先备份。"));
                    return;
                }
                notifySuccess(this, QCoreApplication::translate("rs4a", "文件系统已挂载"),
                              QCoreApplication::translate("rs4a", "可在资源管理器中打开 %1。").arg(drive));
            });
    connect(filesystemMount, &FilesystemMount::mountFailed, this, [this](const QString& reason) {
        notifyWarning(this, QCoreApplication::translate("rs4a", "文件系统挂载失败"), reason);
    });
    // 这里**不再**立刻 refresh()：启动顺序是 应用列表&图标 → 手机磁盘 → 电脑磁盘，
    // 由 advanceStartup() 在合适的时机推进一步（三件重活同时开会互相抢 adb）。
    connect(settingsPage, &SettingsPage::pcSmbCredentialsChanged,
            m_homePage, &HomePage::stopPcSmbForCredentialChanges);
    connect(settingsPage, &SettingsPage::pcStorageNodesChanged,
            m_homePage, &HomePage::stopPcDiskForNodeChanges);
    connect(settingsPage, &SettingsPage::filesystemPreferencesChanged,
            filesystemMount, &FilesystemMount::refresh);
    connect(settingsPage, &SettingsPage::filesystemPreferencesChanged,
            m_homePage, &HomePage::syncFilesystemPreferences);
    connect(m_homePage, &HomePage::filesystemPreferencesChanged,
            filesystemMount, &FilesystemMount::refresh);
    connect(m_homePage, &HomePage::filesystemPreferencesChanged,
            settingsPage, &SettingsPage::syncFilesystemPreferences);
    addPageNode(QCoreApplication::translate("rs4a", "设置"), settingsPage, ElaIconType::GearComplex);
    m_settingsPageKey = settingsPage->property("ElaPageKey").toString();

    // 功能完整性里点“设置” → 跳到设置页。
    connect(m_homePage, &HomePage::openSettingsRequested, this, [this]() {
        if (!m_settingsPageKey.isEmpty())
        {
            navigation(m_settingsPageKey);
        }
    });

    // 日志独立成一页：主页只留一条当前状态，完整过程在这里。
    // 日志攒在 LogBus 单例里，所以本页没被打开过也不影响内容完整性。
    auto* logPage = new LogPage(this);
    addPageNode(QCoreApplication::translate("rs4a", "运行状况"), logPage, ElaIconType::FileLines);

    const QStringList pageKeys{m_homePage->property("ElaPageKey").toString(),
                               mirrorPage->property("ElaPageKey").toString(),
                               m_settingsPageKey, logPage->property("ElaPageKey").toString()};
    const QList<QWidget*> pages{m_homePage, mirrorPage, settingsPage, logPage};
    for (QWidget* page : pages) page->setProperty("focusFirstDrawerOnShow", true);
    const auto focusPage = [this, pages, pageKeys](const QString& key) {
        const int index = pageKeys.indexOf(key);
        if (index < 0) return;
        QTimer::singleShot(0, this, [pages, index]() {
            QWidget* page = pages[index];
            if (!page->isVisible()) return;
            QWidget* first = nullptr;
            for (auto* child : page->findChildren<QWidget*>()) {
                if (child->isVisible() && child->isEnabled() &&
                    (child->focusPolicy() & Qt::TabFocus) && !child->focusProxy()) {
                    if (qobject_cast<QAbstractScrollArea*>(child) ||
                        qobject_cast<QScrollBar*>(child)) continue;
                    const QPoint pos = child->mapTo(page, QPoint());
                    const QPoint best = first ? first->mapTo(page, QPoint()) : QPoint();
                    if (!first || pos.y() < best.y() ||
                        (pos.y() == best.y() && pos.x() < best.x())) first = child;
                }
            }
            if (first) first->setFocus(Qt::TabFocusReason);
        });
    };
    setProperty("keyboardPageKey", pageKeys.first());
    connect(this, &ElaWindow::navigationNodeClicked, this,
            [this, pageKeys, focusPage](ElaNavigationType::NavigationNodeType, const QString& key) {
                if (pageKeys.contains(key)) {
                    setProperty("keyboardPageKey", key);
                    focusPage(key);
                }
            });
    const auto cyclePage = [this, pageKeys, focusPage](int direction) {
        const int current = pageKeys.indexOf(property("keyboardPageKey").toString());
        const int next = (qMax(0, current) + direction + pageKeys.size()) % pageKeys.size();
        setProperty("keyboardPageKey", pageKeys[next]);
        navigation(pageKeys[next]);
        focusPage(pageKeys[next]);
    };
    auto* nextPage = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Tab")), this);
    connect(nextPage, &QShortcut::activated, this, [cyclePage]() { cyclePage(1); });
    auto* previousPage = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Tab")), this);
    connect(previousPage, &QShortcut::activated, this, [cyclePage]() { cyclePage(-1); });

    // TODO: 后续按功能页面逐个挂载，例如
    //     addExpanderNode("开发者", key, ElaIconType::Code);
    //     addPageNode("ADB 控制台", page, key, ElaIconType::Terminal);
    //
    // 页面约定（重要）：
    //   1) 页面类派生自 ElaScrollPage；
    //   2) .ui 根节点保持普通 QWidget —— ElaScrollPage 自带布局，
    //      直接把它当 .ui 根会在 setupUi() 时多套一层 layout，
    //      控件被压成一条；正确做法是 new QWidget 承载 setupUi()，
    //      再 addCentralWidget() 挂进去；
    //   3) addCentralWidget() 用 centralWidget->windowTitle() 生成面包屑，
    //      所以 .ui 里要设 windowTitle；
    //   4) .ui 里引用 Ela 属性时**不要**写 p 前缀：
    //      不写 stdset 时 uic 生成 set<属性名>()，所以该写 TextPixelSize
    //      （写成 pTextPixelSize 会生成不存在的 setPTextPixelSize，编译报错）；
    //      只有显式写 stdset="0" 时才用元对象里的名字 pXxx。
    //      详见 local/ela-promotion-table.md 第六节。
}
