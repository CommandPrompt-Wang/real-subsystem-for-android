// =============================================================================
//  ElaWidgetTools 接入冒烟测试
//  目的：证明“子模块 + 非侵入补丁 + 主工程链接”这条链路在 Qt 6.11 上可用。
//  做法：读主题色、用 ElaWindow 搭一个真实应用壳、离屏渲染成 PNG，全程无需人工交互。
// =============================================================================
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QThread>
#include <QTemporaryDir>
#include <QTextStream>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include "ElaApplication.h"
#include "ElaTheme.h"
#include "ElaWindow.h"
#include "ElaDrawerArea.h"
#include "ElaText.h"
#include "ElaPushButton.h"
#include "ElaCheckBox.h"
#include "ElaToggleSwitch.h"
#include "ElaRadioButton.h"
#include "ElaLineEdit.h"
#include "ElaComboBox.h"
#include "ElaSlider.h"
#include "ElaProgressBar.h"
#include "ElaProgressRing.h"
#include "ElaIconButton.h"
#include "utils.h"
#include "appconfig.h"
#include "logbus.h"


/// 让动画跑完再抓图：Ela 的展开/收起都是 300ms 的 QPropertyAnimation，
/// 不转事件循环的话抓到的还是动画第一帧。
static void pumpFor(int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

/// ElaDrawerArea 的实例，给 main() 里做展开抓图用。
static ElaDrawerArea *g_drawer = nullptr;

/// “屏幕”抽屉 —— 与 mirrorpage.ui 里的 drawerScreen 同一套结构。
///
/// 关键用法（也正是在这里被验证的东西）：ElaDrawerArea 构造函数里已经自建了布局，
/// 所以 header / 内容区**只能**用 setDrawerHeader() 与 addDrawer() 交付，
/// 不能在 .ui 里给它套 layout —— 那样 uic 会再造一个布局，Qt 会警告
/// "already has a layout" 并把界面搞乱。
static ElaDrawerArea *buildScreenDrawer()
{
    auto *drawer = new ElaDrawerArea;

    auto *header = new QWidget;
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(9, 9, 0, 9);
    headerLayout->addWidget(new ElaText(QStringLiteral("屏幕"), 15));
    headerLayout->addStretch();

    auto *body = new QWidget;
    auto *bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(9, 9, 9, 9);
    bodyLayout->addStretch();
    bodyLayout->addWidget(new ElaText(QStringLiteral("保持物理屏幕熄灭"), 15));
    bodyLayout->addWidget(new ElaToggleSwitch);
    bodyLayout->addWidget(new ElaPushButton(QStringLiteral("亮屏")));
    bodyLayout->addWidget(new ElaPushButton(QStringLiteral("熄屏")));

    drawer->setDrawerHeader(header);
    drawer->addDrawer(body);
    return drawer;
}

static QWidget *buildPage()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 28, 28, 28);
    lay->setSpacing(14);

    lay->addWidget(new ElaText(QStringLiteral("ElaWidgetTools 挂载成功"), 22));

    // “屏幕”抽屉：折叠态只是一行，展开后露出里面的控件。
    g_drawer = buildScreenDrawer();
    lay->addWidget(g_drawer);
    {
        auto *below = new ElaText(QStringLiteral("抽屉下方的固定内容（用来确认展开时是把它顶下去，"
                                                "而不是盖住它）"), 13);
        below->setWordWrap(true);
        lay->addWidget(below);
    }

    auto *row1 = new QHBoxLayout;
    row1->addWidget(new ElaPushButton(QStringLiteral("标准按钮")));
    auto *accent = new ElaPushButton(QStringLiteral("强调按钮"));
    accent->setDefault(true);
    row1->addWidget(accent);
    row1->addWidget(new ElaPushButton(QStringLiteral("禁用")));
    auto *disabled = new ElaPushButton(QStringLiteral("禁用态"));
    disabled->setEnabled(false);
    row1->addWidget(disabled);
    row1->addWidget(new ElaIconButton(ElaIconType::Star, 18));
    row1->addStretch();
    lay->addLayout(row1);

    auto *row2 = new QHBoxLayout;
    row2->addWidget(new ElaCheckBox(QStringLiteral("复选")));
    auto *checked = new ElaCheckBox(QStringLiteral("已选"));
    checked->setChecked(true);
    row2->addWidget(checked);
    auto *radio = new ElaRadioButton(QStringLiteral("单选"));
    radio->setChecked(true);
    row2->addWidget(radio);
    auto *toggle = new ElaToggleSwitch;
    toggle->setIsToggled(true);
    row2->addWidget(toggle);
    row2->addStretch();
    lay->addLayout(row2);

    auto *row3 = new QHBoxLayout;
    auto *edit = new ElaLineEdit;
    edit->setText(QStringLiteral("输入框文本"));
    row3->addWidget(edit);
    auto *combo = new ElaComboBox;
    combo->addItems({QStringLiteral("选项一"), QStringLiteral("选项二")});
    row3->addWidget(combo);
    lay->addLayout(row3);

    auto *slider = new ElaSlider(Qt::Horizontal);
    slider->setValue(45);
    lay->addWidget(slider);

    auto *bar = new ElaProgressBar;
    bar->setValue(65);
    lay->addWidget(bar);

    auto *ring = new ElaProgressRing;
    ring->setFixedSize(72, 72);
    ring->setIsDisplayValue(true);
    ring->setValue(72);
    lay->addWidget(ring, 0, Qt::AlignHCenter);

    lay->addStretch();
    return page;
}

int main(int argc, char **argv)
{
    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--fake-adb-hang")) {
        QThread::sleep(15);
        return 0;
    }
    QApplication app(argc, argv);
    eApp->init();

    QFile logFile(QDir::currentPath() + QStringLiteral("/smoke.log"));
    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "无法创建 smoke.log:" << logFile.errorString();
        return 1;
    }
    QTextStream out(&logFile);

    out << "ElaWidgetTools smoke test" << Qt::endl;
    out << "  Qt            = " << qVersion() << Qt::endl;
    out << "  platform      = " << QGuiApplication::platformName() << Qt::endl;
    out << "  widget style  = " << app.style()->metaObject()->className() << Qt::endl;

    out << "  theme colors:" << Qt::endl;
    for (auto mode : {ElaThemeType::Light, ElaThemeType::Dark}) {
        const bool dark = (mode == ElaThemeType::Dark);
        out << "    " << (dark ? "dark " : "light")
            << "  PrimaryNormal=" << eTheme->getThemeColor(mode, ElaThemeType::PrimaryNormal).name()
            << "  WindowBase=" << eTheme->getThemeColor(mode, ElaThemeType::WindowBase).name()
            << "  BasicText=" << eTheme->getThemeColor(mode, ElaThemeType::BasicText).name()
            << Qt::endl;
    }

    // 用 ElaWindow 搭真实应用壳，验证导航窗口也能工作
    eTheme->setThemeMode(ElaThemeType::Light);
    auto *window = new ElaWindow;
    window->setWindowTitle(QStringLiteral("Real Subsystem for Android — ELA smoke"));
    window->setUserInfoCardVisible(false);
    window->resize(900, 620);
    window->addPageNode(QStringLiteral("控件示例"), buildPage(), ElaIconType::Star);

    window->setAttribute(Qt::WA_DontShowOnScreen, true);
    window->show();
    QApplication::processEvents();

    const QImage light = window->grab().toImage();
    const QString lightPath = QDir::currentPath() + QStringLiteral("/smoke_light.png");
    out << "  light grab    = " << light.width() << "x" << light.height()
        << "  saved=" << (light.save(lightPath) ? "yes" : "no") << Qt::endl;

    // ---- 抽屉：折叠 → 展开 → 再折叠 ----
    //
    // 这里顺手把高度量出来，而不是只靠肉眼 —— ElaDrawerContainer::doDrawerAnimation()
    // 是在 setVisible(true) **之后立刻**读一次 height()，再用 setFixedHeight() 把它钉死
    // （ElaDrawerContainer.cpp:63-73）。那一刻若布局还没重算，读到的就是 0，
    // 抽屉便永远展不开。所以展开前后各记一次：应当从"只有 header"涨到"header + 内容"。
    //
    // 断言而不是只打印：这条链路（ElaDrawerArea 自建布局 + setDrawerHeader/addDrawer）
    // 一旦被 Ela 上游改动或我们误在 .ui 里给它套 layout，症状就是"控件不见了"，
    // 没有报错、没有崩溃，只有数字能抓住它。
    int failures = 0;
    auto check = [&](bool ok, const QString& what) {
        out << "  " << (ok ? "ok  " : "FAIL") << "  " << what << Qt::endl;
        if (!ok) {
            ++failures;
        }
    };

    const int collapsedHeight = g_drawer->height();
    g_drawer->expand();
    pumpFor(700); // 展开动画 300ms，留足余量
    const int expandedHeight = g_drawer->height();
    const QImage opened = window->grab().toImage();
    const QString openedPath = QDir::currentPath() + QStringLiteral("/smoke_drawer_expanded.png");
    const bool openedSaved = opened.save(openedPath);

    out << "  drawer        = h " << collapsedHeight << " -> " << expandedHeight
        << "   saved=" << (openedSaved ? "yes" : "no") << Qt::endl;
    // 折叠态就是 header 一行 —— ElaDrawerHeader 写死 75，与 ElaScrollPageArea 卡片等高。
    check(collapsedHeight == 75, QStringLiteral("折叠态高度 = 75（实为 %1）").arg(collapsedHeight));
    check(g_drawer->getIsExpand(), QStringLiteral("getIsExpand() 为 true"));
    // 涨出来的部分就是内容区。56 = 38（ElaPushButton 行高）+ 9 + 9（上下边距）。
    check(expandedHeight > collapsedHeight,
          QStringLiteral("展开后变高（%1 -> %2）").arg(collapsedHeight).arg(expandedHeight));
    check(expandedHeight - collapsedHeight >= 40,
          QStringLiteral("展开多出的高度装得下控件（多出 %1 px）")
              .arg(expandedHeight - collapsedHeight));
    check(openedSaved, QStringLiteral("展开态截图已保存"));

    // 再折叠回去：ElaDrawerContainer 的动画结束时会把内容 widget 重新隐藏，
    // 若这一步不还原，抽屉就只会单向展开。
    g_drawer->collapse();
    pumpFor(700);
    const int recollapsedHeight = g_drawer->height();
    check(!g_drawer->getIsExpand(), QStringLiteral("collapse() 后 getIsExpand() 为 false"));
    check(recollapsedHeight == collapsedHeight,
          QStringLiteral("折叠回原高度（%1 -> %2）").arg(expandedHeight).arg(recollapsedHeight));

    // ---- 设置里“指定 adb”的路径规则化 ----
    //
    // 规则：去空白/引号 -> 归一分隔符 -> 裸文件名原样（交给 PATH）-> 其余转绝对路径
    // -> 是文件夹就补 adb.exe。这里逐条钉住，避免"填了文件夹却连不上"这种回归。
    const QString here = QDir::toNativeSeparators(QDir::currentPath());
    check(Utils::resolveAdbExecutable(QStringLiteral("adb.exe")) == QStringLiteral("adb.exe"),
          QStringLiteral("裸文件名保持原样（走 PATH）"));
    check(Utils::resolveAdbExecutable(QStringLiteral("  \"adb.exe\"  ")) == QStringLiteral("adb.exe"),
          QStringLiteral("去掉首尾空白与成对引号"));
    check(Utils::resolveAdbExecutable(QString()) == QString(),
          QStringLiteral("空输入返回空串"));
    check(Utils::resolveAdbExecutable(here)
              == QDir::toNativeSeparators(QDir(here).filePath(QStringLiteral("adb.exe"))),
          QStringLiteral("填文件夹时补上 adb.exe"));
    check(Utils::resolveAdbExecutable(here + QStringLiteral("\\"))
              == QDir::toNativeSeparators(QDir(here).filePath(QStringLiteral("adb.exe"))),
          QStringLiteral("文件夹带尾部分隔符也认"));
    {
        const QString exePath = QDir(here).filePath(QStringLiteral("no-such-dir/adb.exe"));
        const QString resolved = Utils::resolveAdbExecutable(exePath);
        check(QDir::fromNativeSeparators(resolved) == QDir::fromNativeSeparators(exePath),
              QStringLiteral("不存在的文件路径原样保留（由随后的测试去报错）"));
    }

    // ---- adb 守护进程起不来时的建议 ----
    {
        const QString sample = QStringLiteral(
            "* daemon not running; starting now at tcp:5037\n"
            "F adb : main.cpp:55 cannot open C:\\Users\\X\\AppData\\Local\\Temp\\adb.log: Permission denied\n"
            "could not read ok from ADB Server\n"
            "* failed to start daemon\n"
            "adb.exe: failed to check server version: cannot connect to daemon");
        const QString advice = Utils::adbFailureHint(sample);
        check(!advice.isEmpty(), QStringLiteral("守护进程起不来时给出建议"));
        check(advice.contains(QStringLiteral("重启 adb 服务")),
              QStringLiteral("建议里点名“重启 adb 服务”"));
        check(advice.contains(QStringLiteral("指定 adb")),
              QStringLiteral("建议里提到可以换 adb"));
    }
    check(Utils::adbFailureHint(QStringLiteral("error: no such device '1.2.3.4:1'")).isEmpty(),
          QStringLiteral("无关错误不给建议"));

    {
        const QString savedAdb = AppConfig::adbPath;
        AppConfig::adbPath = QCoreApplication::applicationFilePath();
        AdbCommand command;
        int replies = 0;
        QObject::connect(&command, &AdbCommand::finished, &command,
                         [&replies](bool, const QString&, const QString&) { ++replies; });
        command.start({QStringLiteral("--fake-adb-hang")});
        auto* child = command.findChild<QProcess*>();
        check(child && child->waitForStarted(3000), QStringLiteral("挂起的模拟 adb 子进程已启动"));
        command.cancel();
        check(child && child->state() == QProcess::NotRunning,
              QStringLiteral("取消返回前已回收 adb 子进程"));
        check(!command.isRunning() && replies == 0, QStringLiteral("主动取消不发完成回调"));
        AppConfig::adbPath = savedAdb;
    }

    {
        QTemporaryDir directory;
        QFile file(directory.filePath(QStringLiteral("sync.log")));
        check(directory.isValid() && file.open(QIODevice::WriteOnly), QStringLiteral("创建已有日志文件"));
        file.write("existing\n");
        file.close();
        auto* bus = LogBus::instance();
        bus->append(QStringLiteral("buffered"));
        check(bus->startFileSync(file.fileName()).isEmpty(), QStringLiteral("同步日志缓冲区"));
        bus->append(QStringLiteral("live"));
        bus->stopFileSync();
        bus->append(QStringLiteral("paused"));
        check(bus->startFileSync(file.fileName()).isEmpty(), QStringLiteral("恢复同步日志"));
        bus->clear();
        bus->append(QStringLiteral("after-clear"));
        bus->stopFileSync();
        check(file.open(QIODevice::ReadOnly), QStringLiteral("读取已同步的日志"));
        const QByteArray content = file.readAll();
        check(content.startsWith("existing\n") && content.count("buffered") == 1 &&
                  content.count("live") == 1 && content.count("paused") == 1 &&
                  content.count("after-clear") == 1,
              QStringLiteral("追加日志并补写暂停期间的缓冲区，每条只写一次"));
    }

    eTheme->setThemeMode(ElaThemeType::Dark);
    QApplication::processEvents();
    const QImage dark = window->grab().toImage();
    const QString darkPath = QDir::currentPath() + QStringLiteral("/smoke_dark.png");
    out << "  dark  grab    = " << dark.width() << "x" << dark.height()
        << "  saved=" << (dark.save(darkPath) ? "yes" : "no") << Qt::endl;

    out << (failures == 0 ? "RESULT=OK" : "RESULT=FAIL") << Qt::endl;
    out.flush();
    logFile.close();
    return failures == 0 ? 0 : 1;
}
