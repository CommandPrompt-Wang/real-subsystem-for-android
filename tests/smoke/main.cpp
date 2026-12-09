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

    // ---- 虚拟屏上的根任务快照 ----
    //
    // 实测样本（Xiaomi / Android 16）：Edge「将选项卡移动到新的窗口」会在**同一块**
    // 虚拟屏上再建一条同包根任务，旧的那条转成 visible=false。窗口同步就是靠
    // 两份快照的差集发现"多出来一个窗口"，所以这里的解析必须一条不漏。
    {
        const QString sample = QStringLiteral(
            "RootTask id=1911 bounds=[0,0][1280,1280] displayId=48 userId=0\n"
            " configuration={1.0 460mcc [zh_CN] winConfig={ mActivityType=standard } s.1}\n"
            "  taskId=1911: com.microsoft.emmx/org.chromium.chrome.browser.ChromeTabbedActivity"
            " bounds=[0,0][1280,1280] userId=0 visible=true topActivity=ComponentInfo{x}\n"
            "\n"
            "RootTask id=1910 bounds=[0,0][1280,1280] displayId=48 userId=0\n"
            " configuration={1.0 460mcc [zh_CN] winConfig={ mActivityType=standard } s.1}\n"
            "  taskId=1910: com.microsoft.emmx/com.microsoft.ruby.Main"
            " bounds=[0,0][1280,1280] userId=0 visible=false topActivity=ComponentInfo{y}\n"
            "\n"
            "RootTask id=1 bounds=[0,0][1280,2772] displayId=0 userId=0\n"
            " configuration={1.0 460mcc [zh_CN] winConfig={ mActivityType=home } s.1}\n"
            "  taskId=2: com.miui.home/com.miui.home.launcher.Launcher"
            " bounds=[0,0][1280,2772] userId=0 visible=true\n"
            "\n"
            "RootTask id=3 bounds=[0,0][1280,2772] displayId=0 userId=0\n"
            " configuration={1.0 460mcc [zh_CN] winConfig={ mActivityType=undefined } s.1}\n"
            "  taskId=4: unknown bounds=[0,0][1280,2772] userId=0 visible=false\n");

        const QList<DisplayTask> virtualDisplay = Utils::parseDisplayTasks(sample, 48);
        check(virtualDisplay.size() == 2, QStringLiteral("虚拟屏上解析出 2 条同包根任务"));
        check(virtualDisplay.value(0).id == 1911 && virtualDisplay.value(1).id == 1910,
              QStringLiteral("顺序与输出一致（自上而下），id 不串号"));
        check(virtualDisplay.value(0).visible && !virtualDisplay.value(1).visible,
              QStringLiteral("visible 逐条记录（新窗口可见、旧窗口不可见）"));
        check(virtualDisplay.value(0).package == QStringLiteral("com.microsoft.emmx")
                  && virtualDisplay.value(1).package == QStringLiteral("com.microsoft.emmx"),
              QStringLiteral("包名取自 task 行，不受顶层 Activity 名影响"));

        const QList<DisplayTask> mainDisplay = Utils::parseDisplayTasks(sample, 0);
        check(mainDisplay.isEmpty(),
              QStringLiteral("桌面任务与 unknown 占位任务都被跳过"));

        check(Utils::parseDisplayTasks(sample, 99).isEmpty(),
              QStringLiteral("不存在的 display 返回空列表"));

        // 一条根任务底下多个 task（分屏/文档模式）：搬移以根任务为单位，只产出 1 条。
        const QString split = QStringLiteral(
            "RootTask id=77 bounds=[0,0][1280,1280] displayId=5 userId=0\n"
            " configuration={1.0 460mcc winConfig={ mActivityType=standard }}\n"
            "  taskId=77: com.example.a/A bounds=[0,0][1280,640] userId=0 visible=false\n"
            "  taskId=78: com.example.a/B bounds=[0,640][1280,1280] userId=0 visible=true\n");
        const QList<DisplayTask> merged = Utils::parseDisplayTasks(split, 5);
        check(merged.size() == 1 && merged.value(0).id == 77 && merged.value(0).visible,
              QStringLiteral("同根任务的多个 task 合并为一条，visible 取或"));
        check(merged.value(0).visibilityKnown,
              QStringLiteral("同根任务有可见子任务时可见性明确"));

        const QString uncertain = QStringLiteral(
            "RootTask id=80 displayId=5\n"
            "  taskId=80: com.example.a/A visible=false\n"
            "  taskId=81: com.example.a/B\n");
        const QList<DisplayTask> uncertainTasks = Utils::parseDisplayTasks(uncertain, 5);
        check(uncertainTasks.size() == 1 && !uncertainTasks.first().visibilityKnown,
              QStringLiteral("子任务可见性缺失时不能认作隐藏"));
        const QList<DisplayTask> partlyVisible =
            Utils::parseDisplayTasks(uncertain + QStringLiteral(
                "  taskId=82: com.example.a/C visible=true\n"), 5);
        check(partlyVisible.size() == 1 && partlyVisible.first().visibilityKnown
                  && partlyVisible.first().visible,
              QStringLiteral("子任务可见性部分缺失但另有可见子任务时仍可判断"));

        bool valid = false;
        const QList<DisplayTask> emptyDisplay = Utils::parseDisplayTasks(sample, 99, &valid);
        check(valid && emptyDisplay.isEmpty(), QStringLiteral("可识别的空屏快照有效"));
        Utils::parseDisplayTasks(QStringLiteral("error: device offline"), 5, &valid);
        check(!valid, QStringLiteral("错误输出不能当作空任务快照"));
        Utils::parseDisplayTasks(split + QStringLiteral("RootTask id=bad displayId=5\n"), 5, &valid);
        check(!valid, QStringLiteral("不完整的根任务输出不能当作有效快照"));
        const QString mixed = split
            + QStringLiteral("  taskId=79: com.example.other/C visible=true\n");
        const QList<DisplayTask> mixedTasks = Utils::parseDisplayTasks(mixed, 5, &valid);
        check(valid && mixedTasks.size() == 1 && mixedTasks.first().package.isEmpty(),
              QStringLiteral("跨包根任务不能归属于第一个包"));

        DisplayTaskSnapshot snapshot;
        const DisplayTaskChanges first = snapshot.update(QSet<int>{10, 11});
        check(first.baseline && first.added.isEmpty() && first.removed.isEmpty(),
              QStringLiteral("首次快照只建立基线"));
        const DisplayTaskChanges replacement = snapshot.update(QSet<int>{11, 12});
        check(!replacement.baseline && replacement.added == QSet<int>{12}
                  && replacement.removed == QSet<int>{10},
              QStringLiteral("数量不变时仍可检测任务替换"));
        const DisplayTaskChanges cleared = snapshot.update({});
        check(cleared.added.isEmpty() && cleared.removed == QSet<int>{11, 12},
              QStringLiteral("有效空快照记录任务消失"));

        DisplayTaskSnapshot visibilitySnapshot;
        const DisplayTaskChanges visibleBaseline =
            visibilitySnapshot.update(QSet<int>{10, 11}, {{10, true}, {11, false}});
        check(visibleBaseline.baseline && visibleBaseline.becameVisible.isEmpty()
                 && visibleBaseline.becameHidden.isEmpty(),
              QStringLiteral("初始可见状态只建立基线"));
        const DisplayTaskChanges switched =
            visibilitySnapshot.update(QSet<int>{10, 11, 12}, {{10, false}, {11, true}, {12, true}});
        check(switched.becameHidden == QSet<int>{10} && switched.becameVisible == QSet<int>{11}
                 && switched.added == QSet<int>{12},
              QStringLiteral("已有任务可见性切换与新增任务分别记录"));
        visibilitySnapshot.update(QSet<int>{10, 11}, {{10, false}});
        const DisplayTaskChanges restored =
            visibilitySnapshot.update(QSet<int>{10, 11}, {{10, false}, {11, false}});
        check(restored.becameHidden.isEmpty() && restored.becameVisible.isEmpty(),
              QStringLiteral("可见性缺失后恢复不会推测期间状态"));

        DisplayTaskSnapshot wechat;
        wechat.update(QSet<int>{21}, {{21, true}});
        const DisplayTaskChanges opened = wechat.update(QSet<int>{21, 22}, {{21, false}, {22, true}});
        check(windowCandidates(opened, wechat)
                  == QList<WindowCandidate>{{22, WindowCandidate::Kind::Created}},
              QStringLiteral("新增非自有任务是新建候选"));
        const DisplayTaskChanges back = wechat.update(QSet<int>{21, 22}, {{21, true}, {22, false}});
        check(windowCandidates(back, wechat).isEmpty(),
              QStringLiteral("自有任务重新可见不是候选"));
        const DisplayTaskChanges reopened =
            wechat.update(QSet<int>{21, 22}, {{21, false}, {22, true}});
        check(windowCandidates(reopened, wechat)
                  == QList<WindowCandidate>{{22, WindowCandidate::Kind::Reactivated}},
              QStringLiteral("复用的隐藏任务重新可见是重新激活候选"));
        check(windowCandidates(reopened, wechat, QSet<int>{22}).isEmpty(),
              QStringLiteral("已认领任务不再报告"));

        DisplayTaskSnapshot moveOut;
        moveOut.update(QSet<int>{30}, {{30, true}});
        const DisplayTaskChanges handover = moveOut.update(QSet<int>{31}, {{31, true}});
        check(windowCandidates(handover, moveOut).isEmpty(),
              QStringLiteral("自有任务被替换时归属转移，不算新窗口"));
        check(windowCandidates(first, snapshot).isEmpty(), QStringLiteral("基线没有候选"));
    }

    {
        const QList<DisplayTask> tasks{{41, QStringLiteral("com.example"), true, true},
                                       {42, QStringLiteral("com.example"), false, true},
                                       {43, QStringLiteral("com.example"), false, false}};
        check(canMoveDisplayTask(tasks, 41, QStringLiteral("com.example"), true),
              QStringLiteral("来源屏可见任务可以搬移"));
        check(!canMoveDisplayTask(tasks, 42, QStringLiteral("com.example"), true),
              QStringLiteral("自动补窗不搬移已隐藏的任务"));
        check(canMoveDisplayTask(tasks, 42, QStringLiteral("com.example"), false),
              QStringLiteral("手动搬移可使用来源屏的隐藏任务"));
        check(canMoveDisplayTask(tasks, 43, QStringLiteral("com.example"), true),
              QStringLiteral("可见性未知时保留候选"));
        check(!canMoveDisplayTask(tasks, 41, QStringLiteral("other.package"), true)
                  && !canMoveDisplayTask(tasks, 44, QStringLiteral("com.example"), true),
              QStringLiteral("任务或包名不匹配时取消搬移"));
    }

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
