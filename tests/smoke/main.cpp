// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  ElaWidgetTools 接入冒烟测试
//  目的：证明“子模块 + 非侵入补丁 + 主工程链接”这条链路在 Qt 6.11 上可用。
//  做法：读主题色、用 ElaWindow 搭一个真实应用壳、离屏渲染成 PNG，全程无需人工交互。
// =============================================================================
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSpinBox>
#include <QStandardPaths>
#include <QPointer>
#include <QTimer>
#include "ElaAppBar.h"
#include "ElaContentDialog.h"
#include "ElaMenu.h"
#include "ElaToolButton.h"
#include "mirrorwindow.h"
#include "keymapeditor.h"
#include "keymapoverlay.h"
#include "keymapprofile.h"
#include "mirror/keymapmapper.h"
#include "pinyinsearch.h"
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGraphicsOpacityEffect>
#include <QImage>
#include <QInputMethodEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QProcess>
#include <QPropertyAnimation>
#include <QThread>
#include <QTemporaryDir>
#include <QTextStream>
#include <QVBoxLayout>
#include <QWindow>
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
#include "ui/widgets/toast.h"
#include "ui/widgets/taskcenter.h"
#include "elateachingtip.h"
#include "taskbus.h"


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

/// 提示条是否到点自行消失 —— 回归测试。
///
/// 用户报的现象：界面上连着弹两条提示（"设备可用" + "文件系统挂载失败"），
/// 等了几分钟都没消失。这里用离屏窗口把同一串调用重放一遍：命中就说明是
/// 提示条自己的计时/动画问题，而不是界面线程被别的东西卡住。
static int runToastStackCase(const char *name, const QList<int> &offsetsMs, QTextStream &out)
{
    auto *window = new QWidget;
    window->setObjectName(QStringLiteral("ToastTestWindow"));
    window->resize(900, 620);
    window->show();
    pumpFor(300);

    QElapsedTimer clock;
    clock.start();
    int spawned = 0;
    int peak = 0;
    QStringList samples;

    while (clock.elapsed() < 9000) {
        if (spawned < offsetsMs.size() && clock.elapsed() >= offsetsMs.at(spawned)) {
            Toast::show(window, spawned == 0 ? Toast::Success : Toast::Warning,
                        QStringLiteral("提示 #%1").arg(spawned + 1),
                        QStringLiteral("测试设备：fake · 设备在线，可以继续做后续操作"));
            ++spawned;
        }
        pumpFor(20);
        const int alive = window->findChildren<Toast *>().size();
        peak = qMax(peak, alive);
        if (clock.elapsed() / 1000 != (clock.elapsed() - 20) / 1000) {
            samples << QStringLiteral("%1s:%2").arg(clock.elapsed() / 1000).arg(alive);
        }
    }

    const QList<Toast *> remaining = window->findChildren<Toast *>();
    out << "  [" << name << "] 弹出的条数=" << spawned << " 峰值=" << peak
        << " 存活采样=" << samples.join(QLatin1Char(' ')) << Qt::endl;
    for (Toast *toast : remaining) {
        const QGraphicsOpacityEffect *opacity =
            qobject_cast<QGraphicsOpacityEffect *>(toast->graphicsEffect());
        out << "    残留: closing=" << toast->property("toastClosing").toBool()
            << " visible=" << toast->isVisible()
            << " pos=" << toast->pos().x() << "," << toast->pos().y()
            << " 透明度=" << (opacity ? opacity->opacity() : -1.0) << Qt::endl;
    }
    window->hide();
    delete window;
    return remaining.isEmpty() ? 0 : 1;
}

/// 界面线程被同步 adb 调用卡住之后再恢复 —— 用户现场就长这样：
/// adb 卡在超时里连续返回，事件循环长时间停摆，提示条的动画和定时器都推进不了。
/// 恢复之后提示条必须自己走完淡出，而不是永远挂在屏幕上。
static int runToastStallCase(const char *name, int stallMs, bool minimized, QTextStream &out)
{
    auto *window = new QWidget;
    window->resize(900, 620);
    window->show();
    if (minimized) {
        window->setWindowState(Qt::WindowMinimized);
    }
    pumpFor(300);

    Toast::show(window, Toast::Success, QStringLiteral("设备可用"),
                QStringLiteral("测试设备：fake · 2510ERA8BC"));
    Toast::show(window, Toast::Warning, QStringLiteral("文件系统挂载失败"),
                QStringLiteral("Android cleanup unavailable: ADB shell failed (exit 1)."));
    pumpFor(120);

    if (stallMs > 0) {
        QThread::msleep(stallMs); // 等价于同步 waitForFinished 把界面线程卡死
    }

    const int beforeResume = window->findChildren<Toast *>().size();
    pumpFor(6000);

    const QList<Toast *> remaining = window->findChildren<Toast *>();
    out << "  [" << name << "] 恢复前=" << beforeResume << " 恢复后 6s 残留="
        << remaining.size() << Qt::endl;
    for (Toast *toast : remaining) {
        const QGraphicsOpacityEffect *opacity =
            qobject_cast<QGraphicsOpacityEffect *>(toast->graphicsEffect());
        out << "    残留: closing=" << toast->property("toastClosing").toBool()
            << " visible=" << toast->isVisible()
            << " pos=" << toast->pos().x() << "," << toast->pos().y()
            << " 透明度=" << (opacity ? opacity->opacity() : -1.0) << Qt::endl;
    }
    window->hide();
    delete window;
    return remaining.isEmpty() ? 0 : 1;
}

/// 宿主换成 ElaWindow —— 主程序里的提示条就挂在这种窗口上。
/// 如果只在普通 QWidget 上验证，就漏掉了 Ela 对子控件的处理（阴影助手、
/// 标题栏、页面切换等）。
static int runToastElaWindowCase(QTextStream &out)
{
    auto *window = new ElaWindow;
    window->setUserInfoCardVisible(false);
    window->resize(1200, 760);
    window->show();
    pumpFor(600);

    Toast::show(window, Toast::Success, QStringLiteral("设备可用"),
                QStringLiteral("测试设备：fake · 2510ERA8BC"));
    Toast::show(window, Toast::Warning, QStringLiteral("文件系统挂载失败"),
                QStringLiteral("Android cleanup unavailable: ADB shell failed (exit 1)."));

    QStringList samples;
    for (int i = 0; i < 10; ++i) {
        pumpFor(1000);
        samples << QString::number(window->findChildren<Toast *>().size());
    }

    const QList<Toast *> remaining = window->findChildren<Toast *>();
    out << "  [ElaWindow 宿主] 每秒存活=" << samples.join(QLatin1Char(' ')) << Qt::endl;
    for (Toast *toast : remaining) {
        const QGraphicsOpacityEffect *opacity =
            qobject_cast<QGraphicsOpacityEffect *>(toast->graphicsEffect());
        out << "    残留: closing=" << toast->property("toastClosing").toBool()
            << " visible=" << toast->isVisible()
            << " pos=" << toast->pos().x() << "," << toast->pos().y()
            << " 透明度=" << (opacity ? opacity->opacity() : -1.0) << Qt::endl;
    }
    window->hide();
    delete window;
    return remaining.isEmpty() ? 0 : 1;
}

/// 抽屉分割线只画在**可见**子项之间 —— 回归测试。
///
/// Ela 的 ElaDrawerContainer::paintEvent() 累加的是每个子项的 height()。
/// 子项一旦被 hide()，布局就不再给它几何，但 height() 会留着隐藏前的值，
/// 于是累加出来的位置和真实布局对不上：分割线被画到别的行里去（现场表现
/// 就是"自动清理挂载点"和它下面那行说明之间凭空多出一条线）。
static int runDrawerDividerCase(QTextStream &out)
{
    constexpr int kHeaderHeight = 54;
    QWidget host;
    host.resize(420, 460);
    auto *layout = new QVBoxLayout(&host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *drawer = new ElaDrawerArea(&host);
    drawer->setHeaderHeight(kHeaderHeight);
    auto *header = new QWidget;
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->addWidget(new ElaText(QStringLiteral("分割线测试"), 15, header));
    drawer->setDrawerHeader(header);
    layout->addWidget(drawer);

    const auto makeItem = [](int height) {
        auto *item = new QWidget;
        item->setFixedHeight(height);
        return item;
    };
    drawer->addDrawer(makeItem(100)); // 1
    drawer->addDrawer(makeItem(80));  // 2
    QWidget *hiddenItem = makeItem(80);
    drawer->addDrawer(hiddenItem);    // 3 —— 露过一次之后隐藏
    drawer->addDrawer(makeItem(120)); // 4

    host.show();
    pumpFor(100);
    drawer->expand();
    pumpFor(700);
    hiddenItem->hide();
    pumpFor(300);

    const QImage image = drawer->grab().toImage().convertToFormat(QImage::Format_RGB32);
    QList<int> lines;
    int runStart = -1;
    const auto flushRun = [&lines, &runStart](int endRow) {
        if (runStart < 0) {
            return;
        }
        // 一条 1px 的线可能落在半像素上，被抗锯齿画成相邻两三行：按连续块合并，
        // 取块中心当这条线的位置。
        lines << qRound((runStart + endRow) / 2.0);
        runStart = -1;
    };
    for (int y = kHeaderHeight + 1; y < image.height() - 2; ++y) {
        bool uniform = true;
        const QRgb first = image.pixel(40, y);
        for (int x = 40; x < image.width() - 40; x += 4) {
            if (image.pixel(x, y) != first) {
                uniform = false;
                break;
            }
        }
        // 分割线是浅灰的一条，既不是底色（近白）也不是内容
        if (uniform && qGray(first) < 235) {
            if (runStart < 0) {
                runStart = y;
            }
        } else {
            flushRun(y - 1);
        }
    }
    flushRun(image.height() - 3);

    // 可见子项：100 + 80 + 120，分隔线只应出现在容器顶端 +100 和 +180
    // （抓的是整块抽屉，所以还要加上表头高度）。
    const QList<int> expected{kHeaderHeight + 100, kHeaderHeight + 180};
    QStringList detected;
    for (int y : lines) {
        detected << QString::number(y);
    }
    out << "  抽屉分割线 y=" << detected.join(QLatin1Char(',')) << "（期望 " << expected.at(0)
        << "," << expected.at(1) << "）" << Qt::endl;
    bool ok = lines.size() == expected.size();
    for (int i = 0; ok && i < lines.size(); ++i) {
        ok = qAbs(lines.at(i) - expected.at(i)) <= 1;
    }
    if (!ok) {
        out << "    不符合期望：隐藏子项把分割线画歪了" << Qt::endl;
        return 1;
    }
    return 0;
}

/// 任务中心按钮：图标必须**居中**，三种状态各有各的字形。
///
/// 这条回归是冲着踩过的坑来的：QIcon::pixmap(20,20) 在高 DPI 下返回的是 1.75 倍
/// 物理位图，直接拿 width()/2 算偏移，图标就会明显偏向一角。
static int runTaskCenterCase(QTextStream &out)
{
    QWidget host;
    host.resize(200, 120);
    auto *center = new TaskCenter(&host);
    center->move(20, 20);
    host.show();
    pumpFor(200);

    const auto iconBounds = [center](const QImage &image) {
        QRect bounds;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QRgb pixel = image.pixel(x, y);
                // 背景是透明/极浅的悬停底，图标本身有明显对比度。
                if (qAlpha(pixel) > 0 && qGray(pixel) < 200) {
                    bounds = bounds.isNull() ? QRect(x, y, 1, 1) : bounds.united(QRect(x, y, 1, 1));
                }
            }
        }
        return bounds;
    };

    int failures = 0;
    const auto checkCentered = [&](const char *label, const QImage &image) {
        const QRect bounds = iconBounds(image);
        const qreal dpr = image.devicePixelRatio();
        const qreal cx = (bounds.center().x() + 0.5) / dpr;
        const qreal cy = (bounds.center().y() + 0.5) / dpr;
        const qreal dx = cx - center->width() / 2.0;
        const qreal dy = cy - center->height() / 2.0;
        out << "  [" << label << "] 图标包围盒=" << bounds.width() / dpr << "x"
            << bounds.height() / dpr << " 偏移=(" << dx << "," << dy << ")" << Qt::endl;
        if (bounds.isNull() || qAbs(dx) > 1.0 || qAbs(dy) > 1.0) {
            out << "    不符合期望：图标没有居中" << Qt::endl;
            ++failures;
        }
    };

    TaskBus::instance()->clearFinished();
    pumpFor(100);
    checkCentered("空闲（无色环）", center->grab().toImage());

    TaskBus::instance()->start(QStringLiteral("t1"), QStringLiteral("扫描应用列表"));
    pumpFor(200);
    checkCentered("进行中（转圈）", center->grab().toImage());

    TaskBus::instance()->finish(QStringLiteral("t1"), true);
    pumpFor(200);
    checkCentered("完成", center->grab().toImage());

    TaskBus::instance()->start(QStringLiteral("t2"), QStringLiteral("挂载模拟磁盘"));
    TaskBus::instance()->finish(QStringLiteral("t2"), false, QStringLiteral("设备离线"));
    pumpFor(200);
    checkCentered("失败", center->grab().toImage());

    // 面板：点开 / 再点关。这里用 API 直接驱动，等价于点按钮
    // （按钮上的点击由 ElaTeachingTip 自己的过滤器转成 toggle）。
    TaskBus::instance()->start(QStringLiteral("t3"), QStringLiteral("挂载手机文件系统"));
    pumpFor(100);
    center->openPanel();
    pumpFor(500);
    if (!center->isPanelOpen()) {
        out << "    不符合期望：点开后没有打开面板" << Qt::endl;
        ++failures;
    }
    TaskBus::instance()->start(QStringLiteral("t4"), QStringLiteral("更新中的任务"));
    pumpFor(200);
    if (auto *tip = center->findChild<ElaTeachingTip *>()) {
        const auto rows = tip->findChildren<QWidget *>(QStringLiteral("TaskCenterRow"));
        if (rows.size() != TaskBus::instance()->tasks().size()) {
            ++failures;
        }
        for (auto *row : rows) {
            if (!row->isVisible() || row->height() < 32) {
                out << "    不符合期望：任务条目隐藏或高度不足" << Qt::endl;
                ++failures;
            }
        }
        const QImage panel = tip->grab().toImage();
        out << "  [面板] 尺寸=" << panel.width() << "x" << panel.height() << Qt::endl;
        for (auto *label : tip->findChildren<ElaText *>()) {
            out << "    ElaText \"" << label->text() << "\" geom=" << label->geometry().x() << ","
                << label->geometry().y() << " " << label->width() << "x" << label->height()
                << " visible=" << label->isVisible() << Qt::endl;
        }
        if (panel.isNull() || panel.width() <= 200 || panel.height() <= 40) {
            out << "    不符合期望：面板没有内容" << Qt::endl;
            ++failures;
        }
        panel.save(QStringLiteral("taskcenter_panel.png"));
    }
    // 回归：真实点击。同一个物理点击会先以 QWindow 为接收者过一遍应用级过滤器，
    // 再分发到控件上；只看 watched 的父子关系会把 QWindow 那一趟一律当成"点外面"，
    // 于是点面板内部、点按钮本身都会先关一次再被 toggle 打开，表现为闪烁。
    if (auto *tip = center->findChild<ElaTeachingTip *>()) {
        const auto sendPress = [](QObject *receiver, const QPoint &globalPos) {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(2, 2), QPointF(globalPos),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(receiver, &press);
        };

        const QPoint panelCenter = tip->mapToGlobal(QPoint(tip->width() / 2, tip->height() / 2));
        sendPress(tip->windowHandle(), panelCenter);
        pumpFor(100);
        if (!center->isPanelOpen()) {
            out << "    不符合期望：点面板内部把面板关掉了" << Qt::endl;
            ++failures;
        }

        const QPoint targetCenter =
            center->mapToGlobal(QPoint(center->width() / 2, center->height() / 2));
        sendPress(center->windowHandle(), targetCenter);
        pumpFor(100);
        if (!center->isPanelOpen()) {
            out << "    不符合期望：点按钮时 QWindow 那一趟把面板先关掉了" << Qt::endl;
            ++failures;
        }
        sendPress(center, targetCenter);
        pumpFor(200);
        if (center->isPanelOpen()) {
            out << "    不符合期望：点按钮没有收起面板" << Qt::endl;
            ++failures;
        }

        center->openPanel();
        pumpFor(400);
        sendPress(&host, panelCenter + QPoint(0, 1000));
        pumpFor(200);
        if (center->isPanelOpen()) {
            out << "    不符合期望：点面板外部没有关掉面板" << Qt::endl;
            ++failures;
        }
        center->openPanel();
        pumpFor(400);
        sendPress(tip, tip->mapToGlobal(QPoint(1, 1)));
        if (center->isPanelOpen()) {
            out << "    不符合期望：透明阴影区域被当作内容" << Qt::endl;
            ++failures;
        }
    }

    center->closePanel();
    pumpFor(400);
    if (center->isPanelOpen()) {
        out << "    不符合期望：再点一次没有收起" << Qt::endl;
        ++failures;
    }

    center->openPanel();
    pumpFor(60);
    center->closePanel();
    if (auto *tip = center->findChild<ElaTeachingTip *>()) {
        for (auto *animation : tip->findChildren<QPropertyAnimation *>()) {
            if (animation->state() == QAbstractAnimation::Running) {
                out << "    不符合期望：关闭后弹出动画仍在运行" << Qt::endl;
                ++failures;
            }
        }
    }
    center->openPanel();
    pumpFor(400);
    if (!center->isPanelOpen()) {
        ++failures;
    }
    center->closePanel();
    TaskBus::instance()->clearFinished();
    host.hide();
    return failures;
}
int main(int argc, char **argv)
{
    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--fake-adb-hang")) {
        QThread::sleep(15);
        return 0;
    }
    QApplication app(argc, argv);
    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--pinyin-search")) {
        const auto matches = PinyinSearch::matches;
        return matches(QStringLiteral("微信"), QStringLiteral("weixin")) &&
               matches(QStringLiteral("微信"), QStringLiteral("wei")) &&
               matches(QStringLiteral("微信"), QStringLiteral("wx")) &&
               matches(QStringLiteral("重庆"), QStringLiteral("chongq")) &&
               matches(QStringLiteral("微信"), QStringLiteral("WX")) &&
               !matches(QStringLiteral("微信"), QStringLiteral("weiz")) &&
               !matches(QStringLiteral("微信"), QStringLiteral("")) ? 0 : 1;
    }
    eApp->init();

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--native-combo-font")) {
        static int warnings = 0;
        static QtMessageHandler previous = nullptr;
        previous = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& message) {
            if (message.contains(QStringLiteral("QFont::setPointSize"))) ++warnings;
            if (previous) previous(type, context, message);
        });
        bool validGeometry = true;
        for (int pixels : {12, 16, 20}) {
            for (bool editable : {false, true}) {
                ElaComboBox combo;
                QFont font = combo.font(); font.setPixelSize(pixels); combo.setFont(font);
                combo.setEditable(editable);
                combo.addItems({QStringLiteral("Percent"), QStringLiteral("Pixels")});
                const auto preferred = combo.sizeHint();
                validGeometry &= preferred.width() > 0 && preferred.height() > 0;
                combo.resize(200, 40);
                QImage image(combo.size(), QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                combo.render(&image);
            }
        }
        qInstallMessageHandler(previous);
        qInfo() << "Native combo font warnings:" << warnings;
        return warnings == 0 && validGeometry ? 0 : 1;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-editor")) {
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(KeymapProfile::databasePath());
        QDir(KeymapProfile::directoryPath()).removeRecursively();

        // CPU 路径：最近一帧 QImage 快照。
        MirrorWindow cpuWindow(nullptr, false);
        QImage frame(320, 200, QImage::Format_RGB32);
        frame.fill(QColor(12, 120, 220));
        cpuWindow.resize(480, 320);
        cpuWindow.presentFrame(frame);
        const QImage cpuSnapshot = cpuWindow.captureSnapshot(160);
        if (cpuSnapshot.isNull() || cpuSnapshot.size() != QSize(160, 100)) return 2;
        if (cpuSnapshot.pixelColor(10, 10) != QColor(12, 120, 220)) return 3;

        // 本机输入法组字状态：preedit 非空开始组字、提交结束；关闭输入法时强制复位。
        {
            cpuWindow.setLocalImeEnabled(true);
            QList<bool> composing;
            QObject::connect(&cpuWindow, &MirrorWindow::localImeComposingChanged, &cpuWindow,
                             [&](bool active) { composing.append(active); });
            QInputMethodEvent preedit(QStringLiteral("ni"),
                                      QList<QInputMethodEvent::Attribute>());
            QApplication::sendEvent(&cpuWindow, &preedit);
            QApplication::sendEvent(&cpuWindow, &preedit);
            if (composing != QList<bool>{true}) return 300;
            QInputMethodEvent commit(QString{}, QList<QInputMethodEvent::Attribute>{});
            commit.setCommitString(QStringLiteral("你"));
            QApplication::sendEvent(&cpuWindow, &commit);
            if (composing != QList<bool>({true, false})) return 301;
            QApplication::sendEvent(&cpuWindow, &preedit);
            cpuWindow.setLocalImeEnabled(false);
            if (composing != QList<bool>({true, false, true, false})) return 302;
        }

        // GPU 路径：NV12 最近帧直接转换，不依赖 GL 上下文。
        MirrorWindow gpuWindow(nullptr, true);
        Scrcpy::VideoFrame yuv;
        yuv.size = QSize(320, 200);
        yuv.strideY = 320;
        yuv.strideUV = 320;
        yuv.data = QByteArray(yuv.strideY * yuv.size.height()
                              + yuv.strideUV * ((yuv.size.height() + 1) / 2), 0);
        auto* raw = reinterpret_cast<uchar*>(yuv.data.data());
        std::memset(raw, 16, size_t(yuv.strideY * yuv.size.height()));
        std::memset(raw + yuv.strideY * yuv.size.height(), 128,
                    size_t(yuv.strideUV * ((yuv.size.height() + 1) / 2)));
        gpuWindow.presentFrameYuv(yuv);
        const QImage gpuSnapshot = gpuWindow.captureSnapshot(160);
        if (gpuSnapshot.isNull() || gpuSnapshot.size() != QSize(160, 100)) return 4;
        const QColor black = gpuSnapshot.pixelColor(10, 10);
        if (black.red() > 4 || black.green() > 4 || black.blue() > 4) return 5;
        if (!cpuWindow.captureSnapshot().isNull()
            && cpuWindow.captureSnapshot().size() != QSize(320, 200)) return 6;

        // WSA-Next 未知字段/控件保留。
        const QByteArray importedJson = R"JSON({
            "package": "com.example.game",
            "toggle": "F12",
            "freeCursor": "LAlt",
            "hints": true,
            "heroX": 1.25,
            "controls": [
                {"type": "tap", "x": 0.25, "y": 0.75, "key": "F", "duration": 50},
                {"type": "skill", "x": 0.80, "y": 0.80, "key": "Q", "range": 0.12}
            ]
        })JSON";
        QJsonParseError parseError{};
        const QJsonObject imported = QJsonDocument::fromJson(importedJson, &parseError).object();
        if (parseError.error != QJsonParseError::NoError) return 7;
        const KeymapProfile importedProfile = KeymapProfile::fromJson(imported);
        if (importedProfile.controls.size() != 1 || importedProfile.preservedControls.size() != 1)
            return 8;
        const QJsonObject roundTrip = importedProfile.toJson();
        if (roundTrip.value("heroX").toDouble() != 1.25) return 9;
        if (roundTrip.value("controls").toArray().size() != 2) return 10;
        if (roundTrip.value("controls").toArray().at(1).toObject().value("type").toString()
            != QStringLiteral("skill")) return 11;

        KeymapProfile seededProfile = KeymapProfile::fromJson(imported);
        seededProfile.package = QStringLiteral("com.example.game");
        if (!seededProfile.save(QStringLiteral("com.example.game"))) return 12;

        KeymapEditorWindow editor(QStringLiteral("com.example.game"), cpuSnapshot,
                                  QStringLiteral("com.example.window"));
        editor.resize(1000, 760);
        editor.show();
        QApplication::processEvents();
        if (!editor.isWindow() || editor.parentWidget() != nullptr) return 13;
        KeymapCanvas* canvas = editor.canvas();
        if (!canvas) return 14;
        if (canvas->snapshot().size() != cpuSnapshot.size()) return 15;
        if (canvas->profile().controls.size() != 1) return 16;
        auto* propertyPanel = editor.findChild<QWidget*>(QStringLiteral("PropertyPanel"));
        if (!propertyPanel) return 56;
        auto* propX = editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropXSpin"));
        auto* propY = editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropYSpin"));
        auto* propToX = editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropToXSpin"));
        auto* propToY = editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropToYSpin"));
        auto* propRadius = editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropRadiusSpin"));
        auto* propSensitivity =
            editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropSensitivitySpin"));
        auto* propDuration = editor.findChild<QSpinBox*>(QStringLiteral("PropDurationSpin"));
        auto* propKeyEdit = editor.findChild<QLineEdit*>(QStringLiteral("PropKeyEdit"));
        auto* propBindButton =
            editor.findChild<ElaPushButton*>(QStringLiteral("PropBindKeyButton"));
        if (!propX || !propY || !propToX || !propToY || !propRadius || !propSensitivity
            || !propDuration || !propKeyEdit || !propBindButton) return 57;
        if (propBindButton->text() != QStringLiteral("绑定...")) return 135;
        if (propertyPanel->mapTo(&editor, QPoint()).x()
            <= canvas->mapTo(&editor, QPoint()).x()) return 58;

        auto sendMouse = [canvas](QEvent::Type type, const QPointF& pos,
                                  Qt::MouseButton button, Qt::MouseButtons buttons) {
            QMouseEvent event(type, pos, canvas->mapToGlobal(pos), button, buttons, Qt::NoModifier);
            QApplication::sendEvent(canvas, &event);
            QApplication::processEvents();
        };
        const double frameWidth = canvas->snapshotRect().width();
        const double frameHeight = canvas->snapshotRect().height();
        if (frameWidth <= 0.0 || frameHeight <= 0.0) return 91;

        // 右侧属性输入框 + 单位下拉应铺满面板宽度（Ela 的 spinbox 默认固定 115px 宽）。
        const QWidget* xUnitWidget = editor.findChild<QWidget*>(QStringLiteral("PropXUnitCombo"));
        const int spinRight = propX->mapTo(propertyPanel, QPoint(propX->width(), 0)).x();
        const int fieldRight = xUnitWidget
            ? xUnitWidget->mapTo(propertyPanel, QPoint(xUnitWidget->width(), 0)).x()
            : spinRight;
        if (propX->width() < 90 || fieldRight < propertyPanel->width() - 24) return 92;

        // 拖动到中线附近应吸附到 0.5/0.5。
        QPointF from = canvas->frameToWidget(0.25, 0.75);
        QPointF to = canvas->frameToWidget(0.503, 0.502);
        sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
        if (canvas->selectedIndex() != 0) return 17;
        if (qAbs(canvas->profile().controls[0].x - 0.5) > 0.001
            || qAbs(canvas->profile().controls[0].y - 0.5) > 0.001) return 18;

        // 拖到边缘应落在 0.98 的安全边缘内，再拖到 0.4/0.6。
        from = canvas->frameToWidget(canvas->profile().controls[0].x,
                                     canvas->profile().controls[0].y);
        to = canvas->frameToWidget(0.995, 0.995);
        sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
        if (qAbs(canvas->profile().controls[0].x - 0.98) > 0.001
            || qAbs(canvas->profile().controls[0].y - 0.98) > 0.001) return 19;
        from = canvas->frameToWidget(canvas->profile().controls[0].x,
                                     canvas->profile().controls[0].y);
        to = canvas->frameToWidget(0.40, 0.60);
        sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
        if (qAbs(canvas->profile().controls[0].x - 0.40) > 0.002
            || qAbs(canvas->profile().controls[0].y - 0.60) > 0.002) return 20;

        // 双击绑定；短按 Esc（按下后松开）应能绑定 Escape 本身。
        from = canvas->frameToWidget(canvas->profile().controls[0].x,
                                     canvas->profile().controls[0].y);
        sendMouse(QEvent::MouseButtonDblClick, from, Qt::LeftButton, Qt::LeftButton);
        if (!canvas->isCapturingKey()) return 21;
        {
            QKeyEvent key(QEvent::KeyPress, Qt::Key_K, Qt::NoModifier);
            QApplication::sendEvent(canvas, &key);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("K")) return 22;
        if (canvas->isCapturingKey()) return 23;

        canvas->beginKeyCapture(0);
        {
            QKeyEvent modifier(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
            QApplication::sendEvent(canvas, &modifier);
            if (!canvas->isCapturingKey()) return 24;
            QKeyEvent escapePress(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(canvas, &escapePress);
            if (!canvas->isCapturingKey()) return 25;
            QKeyEvent escapeRelease(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(canvas, &escapeRelease);
            if (canvas->isCapturingKey()) return 25;
        }
        if (canvas->profile().controls[0].key != QStringLiteral("Escape")) return 26;

        // 组合键、单独修饰键、鼠标左右侧键与滚轮捕获（WSA-Next 命名）。
        canvas->beginKeyCapture(0);
        {
            QKeyEvent combo(QEvent::KeyPress, Qt::Key_Q,
                            Qt::ControlModifier | Qt::ShiftModifier);
            QApplication::sendEvent(canvas, &combo);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("Ctrl+Shift+Q")) return 341;
        if (canvas->isCapturingKey()) return 342;

        canvas->beginKeyCapture(0);
        {
            QKeyEvent modifier(QEvent::KeyPress, Qt::Key_Control, Qt::ControlModifier);
            QApplication::sendEvent(canvas, &modifier);
            if (!canvas->isCapturingKey()) return 343;
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_Control, Qt::NoModifier);
            QApplication::sendEvent(canvas, &release);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("Ctrl")) return 344;
        if (canvas->isCapturingKey()) return 345;

        canvas->beginKeyCapture(0);
        {
            QMouseEvent right(QEvent::MouseButtonPress, from, canvas->mapToGlobal(from),
                              Qt::RightButton, Qt::RightButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &right);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("RButton")) return 346;
        if (canvas->isCapturingKey()) return 347;

        canvas->beginKeyCapture(0);
        {
            QMouseEvent side(QEvent::MouseButtonPress, from, canvas->mapToGlobal(from),
                             Qt::BackButton, Qt::BackButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &side);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("XButton1")) return 348;
        if (canvas->isCapturingKey()) return 349;

        canvas->beginKeyCapture(0);
        {
            QWheelEvent wheel(from, canvas->mapToGlobal(from), QPoint(), QPoint(0, 120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &wheel);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("WheelUp")) return 350;
        if (canvas->isCapturingKey()) return 351;

        // 右侧属性面板：当前选中点按，显示 40% / 60%，可精确输入坐标和按键名。
        if (qAbs(propX->value() - 40.0) > 0.01 || qAbs(propY->value() - 60.0) > 0.01)
            return 59;
        if (!propX->isEnabled() || !propRadius->isVisible() || propToX->isVisible())
            return 60;
        if (qAbs(propRadius->value() - 4.5) > 0.01) return 93;
        propRadius->setValue(6.0);
        if (qAbs(canvas->profile().controls[0].radius - 0.06) > 0.0001) return 94;
        propX->setValue(12.34);
        propY->setValue(87.65);
        if (qAbs(canvas->profile().controls[0].x - 0.1234) > 0.0001
            || qAbs(canvas->profile().controls[0].y - 0.8765) > 0.0001) return 61;
        propKeyEdit->setText(QStringLiteral("Space"));
        QMetaObject::invokeMethod(propKeyEdit, "editingFinished", Qt::DirectConnection);
        if (canvas->profile().controls[0].key != QStringLiteral("Space")) return 62;
        propBindButton->click();
        QApplication::processEvents();
        if (!canvas->isCapturingKey()) return 63;
        {
            QKeyEvent escapePress(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(canvas, &escapePress);
        }
        if (!canvas->isCapturingKey()) return 64;
        pumpFor(750);
        if (canvas->isCapturingKey()) return 136;
        if (canvas->profile().controls[0].key != QStringLiteral("Space")) return 137;
        {
            QKeyEvent escapeRelease(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(canvas, &escapeRelease);
        }

        // 通过属性面板“绑定...”按钮直接捕获键盘修饰键+鼠标侧键/滚轮组合（捕获期间抓取鼠标）。
        propBindButton->click();
        QApplication::processEvents();
        if (!canvas->isCapturingKey()) return 352;
        {
            QMouseEvent side(QEvent::MouseButtonPress, from, canvas->mapToGlobal(from),
                             Qt::ForwardButton, Qt::ForwardButton, Qt::ControlModifier);
            QApplication::sendEvent(canvas, &side);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("Ctrl+XButton2")) return 353;
        if (canvas->isCapturingKey()) return 354;
        propBindButton->click();
        QApplication::processEvents();
        if (!canvas->isCapturingKey()) return 355;
        {
            // 真实场景：点完“绑定...”后光标还停在按钮上；滚轮事件目标不是画布，也必须被录制。
            QWheelEvent wheel(from, propBindButton->mapToGlobal(QPointF(propBindButton->rect().center())),
                              QPoint(), QPoint(0, -120),
                              Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(propBindButton, &wheel);
        }
        if (canvas->profile().controls[0].key != QStringLiteral("Shift+WheelDown")) return 356;
        if (canvas->isCapturingKey()) return 357;
        propKeyEdit->setText(QStringLiteral("Ctrl+LButton"));
        QMetaObject::invokeMethod(propKeyEdit, "editingFinished", Qt::DirectConnection);
        if (canvas->profile().controls[0].key != QStringLiteral("Ctrl+LButton")) return 358;
        propKeyEdit->setText(QStringLiteral("Space"));
        QMetaObject::invokeMethod(propKeyEdit, "editingFinished", Qt::DirectConnection);
        if (canvas->profile().controls[0].key != QStringLiteral("Space")) return 359;

        // 添加滑动并拖终点。
        auto* addSwipe = editor.findChild<ElaPushButton*>(QStringLiteral("AddSwipeButton"));
        if (!addSwipe) return 27;
        addSwipe->click();
        QApplication::processEvents();
        if (canvas->profile().controls.size() != 2 || canvas->selectedIndex() != 1) return 28;
        if (canvas->profile().controls[1].type != KeymapControl::Type::Swipe) return 29;
        const QPointF swipeEnd = canvas->frameToWidget(0.60, 0.55);
        const QPointF swipeTarget = canvas->frameToWidget(0.70, 0.60);
        sendMouse(QEvent::MouseButtonPress, swipeEnd, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, swipeTarget, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, swipeTarget, Qt::LeftButton, Qt::NoButton);
        if (qAbs(canvas->profile().controls[1].toX - 0.70) > 0.002
            || qAbs(canvas->profile().controls[1].toY - 0.60) > 0.002) return 30;
        if (qAbs(canvas->profile().controls[1].x - 0.40) > 0.002
            || qAbs(canvas->profile().controls[1].y - 0.55) > 0.002) return 31;

        // 滑动属性：显示终点与持续时间，可精确调整；半径/灵敏度隐藏。
        if (!propToX->isVisible() || !propToY->isVisible() || !propDuration->isVisible()
            || propRadius->isVisible() || propSensitivity->isVisible()) return 65;
        if (qAbs(propToX->value() - 70.0) > 0.01 || qAbs(propToY->value() - 60.0) > 0.01)
            return 66;
        propToX->setValue(75.50);
        propToY->setValue(42.25);
        propDuration->setValue(250);
        if (qAbs(canvas->profile().controls[1].toX - 0.755) > 0.0001
            || qAbs(canvas->profile().controls[1].toY - 0.4225) > 0.0001
            || canvas->profile().controls[1].duration != 250) return 67;

        // 滑动选中框右侧手柄：只拉伸终点 X，起点和终点 Y 不变。
        double expectedSwipeToX = 0.755;
        {
            const QRectF swipeBounds = canvas->controlBounds(1);
            if (swipeBounds.width() <= 0.0) return 95;
            const QPointF handle(swipeBounds.right(), swipeBounds.center().y());
            const QPointF target = handle + QPointF(20.0, 0.0);
            sendMouse(QEvent::MouseButtonPress, handle, Qt::LeftButton, Qt::LeftButton);
            sendMouse(QEvent::MouseMove, target, Qt::NoButton, Qt::LeftButton);
            sendMouse(QEvent::MouseButtonRelease, target, Qt::LeftButton, Qt::NoButton);
            expectedSwipeToX = 0.755 + 20.0 / frameWidth;
            const KeymapControl& resized = canvas->profile().controls[1];
            if (qAbs(resized.toX - expectedSwipeToX) > 0.004) return 96;
            if (qAbs(resized.x - 0.40) > 0.001 || qAbs(resized.y - 0.55) > 0.001) return 97;
            if (qAbs(resized.toY - 0.4225) > 0.001) return 98;
            if (canvas->selectedIndex() != 1) return 99;
        }

        // 摇杆：四个键依次绑定。
        auto* addJoystick = editor.findChild<ElaPushButton*>(QStringLiteral("AddJoystickButton"));
        if (!addJoystick) return 32;
        addJoystick->click();
        QApplication::processEvents();
        if (canvas->profile().controls.size() != 3) return 33;
        const int joystickIndex = canvas->profile().controls.size() - 1;
        if (canvas->profile().controls[joystickIndex].keys
            != QStringList({QStringLiteral("W"), QStringLiteral("A"),
                            QStringLiteral("S"), QStringLiteral("D")})) return 34;
        // 选中摇杆显示 8 个缩放手柄；拖动右侧手柄调整半径，中心保持不变。
        {
            const QRectF joystickBounds = canvas->controlBounds(joystickIndex);
            if (joystickBounds.width() <= 0.0) return 100;
            const double beforeRadius = canvas->profile().controls[joystickIndex].radius;
            const QPointF handle(joystickBounds.right(), joystickBounds.center().y());
            const QPointF target = handle + QPointF(24.0, 0.0);
            sendMouse(QEvent::MouseButtonPress, handle, Qt::LeftButton, Qt::LeftButton);
            sendMouse(QEvent::MouseMove, target, Qt::NoButton, Qt::LeftButton);
            sendMouse(QEvent::MouseButtonRelease, target, Qt::LeftButton, Qt::NoButton);
            const KeymapControl& resized = canvas->profile().controls[joystickIndex];
            if (qAbs(resized.radius - (beforeRadius + 24.0 / frameHeight)) > 0.004) return 101;
            if (qAbs(resized.x - 0.18) > 0.001 || qAbs(resized.y - 0.76) > 0.001) return 102;
            if (canvas->selectedIndex() != joystickIndex) return 103;
        }
        canvas->beginKeyCapture(joystickIndex);
        for (int key : {Qt::Key_I, Qt::Key_J, Qt::Key_K, Qt::Key_L}) {
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
            QApplication::sendEvent(canvas, &event);
        }
        if (canvas->profile().controls[joystickIndex].keys
            != QStringList({QStringLiteral("I"), QStringLiteral("J"),
                            QStringLiteral("K"), QStringLiteral("L")})) return 35;
        if (!propRadius->isVisible() || propSensitivity->isVisible()
            || propToX->isVisible() || propKeyEdit->text() != QStringLiteral("I J K L")) return 68;
        propRadius->setValue(16.5);
        if (qAbs(canvas->profile().controls[joystickIndex].radius - 0.165) > 0.0001)
            return 69;
        propKeyEdit->setText(QStringLiteral("1 2"));
        QMetaObject::invokeMethod(propKeyEdit, "editingFinished", Qt::DirectConnection);
        if (canvas->profile().controls[joystickIndex].keys
            != QStringList({QStringLiteral("I"), QStringLiteral("J"),
                            QStringLiteral("K"), QStringLiteral("L")})) return 70;
        propKeyEdit->setText(QStringLiteral("1 2 3 4"));
        QMetaObject::invokeMethod(propKeyEdit, "editingFinished", Qt::DirectConnection);
        if (canvas->profile().controls[joystickIndex].keys
            != QStringList({QStringLiteral("1"), QStringLiteral("2"),
                            QStringLiteral("3"), QStringLiteral("4")})) return 71;

        // 视角控件：可调半径与灵敏度，再删除。
        auto* addLook = editor.findChild<ElaPushButton*>(QStringLiteral("AddLookButton"));
        if (!addLook) return 36;
        addLook->click();
        QApplication::processEvents();
        if (canvas->profile().controls.size() != 4
            || canvas->profile().controls.last().type != KeymapControl::Type::Look) return 37;
        if (!propSensitivity->isVisible() || !propRadius->isVisible()
            || propToX->isVisible()) return 72;
        propSensitivity->setValue(2.5);
        propRadius->setValue(20.0);
        if (qAbs(canvas->profile().controls.last().sensitivity - 2.5) > 0.001
            || qAbs(canvas->profile().controls.last().radius - 0.20) > 0.0001) return 73;
        // 视角选中框右下角手柄等比放大半径，不改变灵敏度与中心。
        {
            const int lookIndex = canvas->profile().controls.size() - 1;
            const QRectF lookBounds = canvas->controlBounds(lookIndex);
            if (lookBounds.width() <= 0.0) return 104;
            const QPointF handle = lookBounds.bottomRight();
            const QPointF target = handle + QPointF(20.0, 20.0);
            sendMouse(QEvent::MouseButtonPress, handle, Qt::LeftButton, Qt::LeftButton);
            sendMouse(QEvent::MouseMove, target, Qt::NoButton, Qt::LeftButton);
            sendMouse(QEvent::MouseButtonRelease, target, Qt::LeftButton, Qt::NoButton);
            const KeymapControl& resized = canvas->profile().controls.at(lookIndex);
            if (qAbs(resized.radius - (0.20 + 20.0 / frameHeight)) > 0.004) return 105;
            if (qAbs(resized.sensitivity - 2.5) > 0.001) return 106;
            if (qAbs(resized.x - 0.72) > 0.001 || qAbs(resized.y - 0.42) > 0.001) return 107;
        }
        auto* deleteButton =
            editor.findChild<ElaPushButton*>(QStringLiteral("DeleteControlButton"));
        if (!deleteButton || !deleteButton->isEnabled()) return 38;
        deleteButton->click();
        QApplication::processEvents();
        if (canvas->profile().controls.size() != 3) return 39;
        if (propX->isEnabled() || propKeyEdit->isEnabled()) return 74;

        // 快照叠加渲染应得到非空图像。
        const QImage rendered = canvas->grab().toImage();
        if (rendered.isNull() || rendered.width() < 100) return 40;

        // 保存并重新读取：WSA 未知控件/字段仍在。
        auto* saveButton = editor.findChild<ElaPushButton*>(QStringLiteral("SaveProfileButton"));
        if (!saveButton) return 41;
        saveButton->click();
        QApplication::processEvents();
        if (!KeymapProfile::exists(QStringLiteral("com.example.game"))) return 42;
        const KeymapProfile saved = KeymapProfile::load(QStringLiteral("com.example.game"));
        if (saved.package != QStringLiteral("com.example.game")
            || saved.controls.size() != 3 || saved.preservedControls.size() != 1) return 43;
        if (saved.controls.at(0).key != QStringLiteral("Space")
            || qAbs(saved.controls.at(0).x - 0.1234) > 0.0001
            || qAbs(saved.controls.at(0).y - 0.8765) > 0.0001
            || qAbs(saved.controls.at(0).radius - 0.06) > 0.0001) return 44;
        if (saved.controls.at(1).type != KeymapControl::Type::Swipe
            || qAbs(saved.controls.at(1).toX - expectedSwipeToX) > 0.004
            || qAbs(saved.controls.at(1).toY - 0.4225) > 0.0001
            || saved.controls.at(1).duration != 250) return 45;
        if (qAbs(saved.controls.at(2).radius - 0.165) > 0.0001
            || saved.controls.at(2).keys != QStringList({QStringLiteral("1"), QStringLiteral("2"),
                                                          QStringLiteral("3"), QStringLiteral("4")}))
            return 46;
        if (saved.extraFields.value("heroX").toDouble() != 1.25) return 47;
        const QJsonObject savedJson =
            KeymapProfile::load(QStringLiteral("com.example.game")).toJson();
        const QJsonArray savedControls = savedJson.value("controls").toArray();
        if (savedControls.size() != 4) return 48;
        if (savedControls.at(3).toObject().value("type").toString() != QStringLiteral("skill"))
            return 49;

        // 顶部配置栏：启用、配置下拉、导入/导出/保存/另存为与全局提示开关。
        auto* enabledCheck = editor.findChild<QCheckBox*>(QStringLiteral("ProfileEnabledCheck"));
        auto* profileCombo = editor.findChild<QComboBox*>(QStringLiteral("ProfileCombo"));
        auto* importButton = editor.findChild<ElaPushButton*>(QStringLiteral("ImportProfileButton"));
        auto* exportButton = editor.findChild<ElaPushButton*>(QStringLiteral("ExportProfileButton"));
        auto* saveAsButton = editor.findChild<ElaPushButton*>(QStringLiteral("SaveAsProfileButton"));
        auto* globalHintsCheck =
            editor.findChild<QCheckBox*>(QStringLiteral("ProfileShowHintsCheck"));
        auto* saveProfileButton =
            editor.findChild<ElaPushButton*>(QStringLiteral("SaveProfileButton"));
        auto* deleteProfileButton =
            editor.findChild<ElaPushButton*>(QStringLiteral("DeleteProfileButton"));
        if (!enabledCheck || !profileCombo || !importButton || !exportButton
            || !saveAsButton || !globalHintsCheck || !saveProfileButton || !deleteProfileButton)
            return 138;
        // “启用”属于窗口绑定：切换后立即生效、不弄脏配置内容；导出 JSON 不携带 enabled。
        if (enabledCheck->isChecked() || !globalHintsCheck->isChecked()) return 139;
        if (profileCombo->currentText() != QStringLiteral("com.example.game")) return 140;
        int enabledSignals = 0;
        QObject::connect(&editor, &KeymapEditorWindow::profileActivated, &editor,
                         [&](const QString&, const QString&) { ++enabledSignals; });
        enabledCheck->setChecked(true);
        QApplication::processEvents();
        const KeymapBinding enabledBinding =
            KeymapProfile::bindingForTarget(QStringLiteral("com.example.window"));
        if (!enabledBinding.enabled
            || enabledBinding.profileKey != QStringLiteral("com.example.game")
            || enabledSignals != 1) return 318;
        if (canvas->profile().enabled
            || profileCombo->currentText().endsWith(QStringLiteral(" *"))) return 319;
        const QString exportPath = temp.filePath("exported-profile.json");
        if (!editor.exportProfileFile(exportPath)) return 141;
        const KeymapProfile exportedProfile = KeymapProfile::loadFromFile(exportPath);
        if (exportedProfile.controls.size() != 3 || exportedProfile.enabled) return 142;
        if (QJsonDocument::fromJson([&] {
                QFile file(exportPath);
                return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
            }()).object().contains(QStringLiteral("enabled"))) return 320;
        enabledCheck->setChecked(false);
        QApplication::processEvents();
        if (KeymapProfile::bindingForTarget(QStringLiteral("com.example.window")).enabled
            || enabledSignals != 2) return 321;
        globalHintsCheck->setChecked(false);
        if (canvas->profile().hints || canvas->profile().enabled) return 143;
        if (!profileCombo->currentText().endsWith(QStringLiteral(" *"))) return 144;
        globalHintsCheck->setChecked(true);

        // 选中单个控件时的透明度与反转显示状态设置。
        auto* propOpacity = editor.findChild<QDoubleSpinBox*>(QStringLiteral("PropOpacitySpin"));
        auto* propShowHint = editor.findChild<QCheckBox*>(QStringLiteral("PropShowHintCheck"));
        if (!propOpacity || !propShowHint) return 108;
        if (propShowHint->text() != QStringLiteral("反转显示状态")) return 145;
        canvas->setSelectedIndex(0);
        QApplication::processEvents();
        if (qAbs(propOpacity->value() - 100.0) > 0.01
            || propShowHint->checkState() != Qt::Unchecked) return 109;
        propOpacity->setValue(35.0);
        propShowHint->setCheckState(Qt::Checked);
        if (qAbs(canvas->profile().controls[0].opacity - 0.35) > 0.0001
            || canvas->profile().controls[0].showHint) return 110;
        if (!editor.save()) return 111;
        const KeymapProfile reloaded = KeymapProfile::load(QStringLiteral("com.example.game"));
        if (reloaded.controls.size() != 3
            || qAbs(reloaded.controls.at(0).opacity - 0.35) > 0.0001
            || reloaded.controls.at(0).showHint) return 112;
        const KeymapProfile importedFromFile = [&]() {
            KeymapProfile result;
            if (editor.importProfileFile(exportPath)) result = editor.canvas()->profile();
            return result;
        }();
        if (importedFromFile.enabled || importedFromFile.controls.size() != 3) return 146;

        // 单位下拉：% 默认兼容 WSA-Next；px；负坐标从右/下边缘计算；半径支持 %/px。
        auto* xUnitCombo = editor.findChild<QComboBox*>(QStringLiteral("PropXUnitCombo"));
        auto* radiusUnitCombo =
            editor.findChild<QComboBox*>(QStringLiteral("PropRadiusUnitCombo"));
        if (!xUnitCombo || !radiusUnitCombo) return 161;
        canvas->setSelectedIndex(0);
        QApplication::processEvents();
        if (xUnitCombo->currentText() != QStringLiteral("%")) return 162;
        xUnitCombo->setCurrentIndex(1);
        QMetaObject::invokeMethod(xUnitCombo, "activated", Q_ARG(int, 1));
        QApplication::processEvents();
        if (qAbs(canvas->profile().controls[0].x - 0.1234) > 0.001) return 163;
        if (qAbs(propX->value() - 0.1234 * 160.0) > 0.3) return 164;
        if (canvas->profile().controls[0].xMetric.unit != KeymapMetric::Unit::Pixel) return 165;
        propX->setValue(-20.0);
        QApplication::processEvents();
        if (qAbs(canvas->profile().controls[0].x - 0.875) > 0.001) return 166;
        xUnitCombo->setCurrentIndex(0);
        QMetaObject::invokeMethod(xUnitCombo, "activated", Q_ARG(int, 0));
        QApplication::processEvents();
        if (qAbs(propX->value() - (-12.5)) > 0.3) return 167;
        if (qAbs(canvas->profile().controls[0].x - 0.875) > 0.001) return 168;
        canvas->setSelectedIndex(2);
        QApplication::processEvents();
        if (!radiusUnitCombo->isEnabled() || radiusUnitCombo->currentText() != QStringLiteral("%"))
            return 169;
        radiusUnitCombo->setCurrentIndex(1);
        QMetaObject::invokeMethod(radiusUnitCombo, "activated", Q_ARG(int, 1));
        QApplication::processEvents();
        if (canvas->profile().controls[2].radiusMetric.unit != KeymapMetric::Unit::Pixel)
            return 170;
        if (qAbs(canvas->profile().controls[2].radius - 0.165) > 0.0001) return 171;
        if (qAbs(propRadius->value() - 16.5) > 0.5) return 172;
        if (!editor.save()) return 173;
        const KeymapProfile unitReloaded = KeymapProfile::load(QStringLiteral("com.example.game"));
        if (unitReloaded.controls.at(0).xMetric.unit != KeymapMetric::Unit::Percent
            || qAbs(unitReloaded.controls.at(0).xMetric.value - (-12.5)) > 0.001
            || qAbs(unitReloaded.controls.at(0).x - 0.875) > 0.001
            || unitReloaded.controls.at(2).radiusMetric.unit != KeymapMetric::Unit::Pixel)
            return 174;

        // 删除当前配置：移除文件并把编辑器重置为空配置。
        if (deleteProfileButton->text() != QStringLiteral("删除配置")) return 175;
        if (!editor.deleteCurrentProfile()) return 176;
        if (KeymapProfile::exists(QStringLiteral("com.example.game"))) return 177;
        if (!editor.canvas()->profile().controls.isEmpty()) return 178;
        if (profileCombo->currentIndex() != -1) return 179;
        editor.close();
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        // 空白处拖动框选：只选完整包围的控件；碰到边框不算。
        {
            KeymapProfile marqueeSeed;
            marqueeSeed.package = QStringLiteral("com.example.marquee");
            if (!marqueeSeed.save(QStringLiteral("com.example.marquee"))) return 134;
            KeymapEditorWindow marqueeEditor(QStringLiteral("com.example.marquee"), cpuSnapshot);
            marqueeEditor.resize(1000, 760);
            marqueeEditor.show();
            QApplication::processEvents();
            KeymapCanvas* mc = marqueeEditor.canvas();
            if (!mc) return 113;
            auto send = [mc](QEvent::Type type, const QPointF& pos,
                             Qt::MouseButton button, Qt::MouseButtons buttons) {
                QMouseEvent event(type, pos, mc->mapToGlobal(pos), button, buttons,
                                  Qt::NoModifier);
                QApplication::sendEvent(mc, &event);
                QApplication::processEvents();
            };
            auto addTapAt = [mc](double x, double y, const QString& key) {
                const int index = mc->addControl(KeymapControl::Type::Tap);
                KeymapControl control = mc->profile().controls.at(index);
                control.x = x;
                control.y = y;
                control.radius = 0.06;
                control.key = key;
                mc->setControl(index, control);
                return index;
            };
            const int idxA = addTapAt(0.20, 0.20, QStringLiteral("A"));
            const int idxB = addTapAt(0.50, 0.20, QStringLiteral("B"));
            const int idxC = addTapAt(0.80, 0.80, QStringLiteral("C"));
            mc->setSelectedIndex(-1);
            QApplication::processEvents();

            // 起点落在空白处应显示叠加层提示，并处于框选状态。
            const QPointF start = mc->frameToWidget(0.05, 0.05);
            send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
            if (!mc->isMarqueeActive()) return 114;
            if (mc->overlayHintText() != QStringLiteral("选中: 0")) return 115;

            // 只碰到 A 的一部分，不完整包含 -> 不选中。
            const QPointF partialEnd = mc->frameToWidget(0.225, 0.230);
            send(QEvent::MouseMove, partialEnd, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, partialEnd, Qt::LeftButton, Qt::NoButton);
            if (!mc->selectedIndices().isEmpty()) return 116;
            if (mc->overlayHintText() != QStringLiteral("选中: 0")) return 117;

            // 完整包围 A、B，但不碰 C -> 应同时选中 A、B。
            const QPointF fullStart = mc->frameToWidget(0.05, 0.05);
            const QPointF fullEnd = mc->frameToWidget(0.70, 0.40);
            send(QEvent::MouseButtonPress, fullStart, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, fullEnd, Qt::NoButton, Qt::LeftButton);
            if (mc->overlayHintText() != QStringLiteral("选中: 2")) return 118;
            send(QEvent::MouseButtonRelease, fullEnd, Qt::LeftButton, Qt::NoButton);
            if (mc->overlayHintText() != QStringLiteral("选中: 2")) return 134;
            if (mc->selectedIndices() != QList<int>({idxA, idxB})) return 119;
            if (mc->selectedIndex() != -1) return 120;
            auto* propType = marqueeEditor.findChild<ElaText*>(QStringLiteral("PropTypeLabel"));
            auto* mPropX = marqueeEditor.findChild<QDoubleSpinBox*>(QStringLiteral("PropXSpin"));
            auto* mPropY = marqueeEditor.findChild<QDoubleSpinBox*>(QStringLiteral("PropYSpin"));
            auto* mPropOpacity =
                marqueeEditor.findChild<QDoubleSpinBox*>(QStringLiteral("PropOpacitySpin"));
            auto* mPropKeyEdit =
                marqueeEditor.findChild<QLineEdit*>(QStringLiteral("PropKeyEdit"));
            auto* mPropInvert =
                marqueeEditor.findChild<QCheckBox*>(QStringLiteral("PropShowHintCheck"));
            if (!propType || !mPropX || !mPropY || !mPropOpacity || !mPropKeyEdit || !mPropInvert)
                return 121;
            if (!propType->text().contains(QStringLiteral("2 个控件"))) return 122;
            if (!mPropX->isEnabled() || !mPropOpacity->isEnabled() || !mPropInvert->isEnabled())
                return 123;
            const auto spinText = [](QDoubleSpinBox* spin) {
                const QLineEdit* edit = spin ? spin->findChild<QLineEdit*>() : nullptr;
                return edit ? edit->text() : QString();
            };
            // 多选时不一致的数值/文本显示 [多个值...]，一致的值正常显示。
            if (spinText(mPropX) != QStringLiteral("[多个值...]")) return 147;
            if (qAbs(mPropY->value() - 20.0) > 0.01) return 148;
            if (mPropKeyEdit->text() != QStringLiteral("[多个值...]")) return 149;
            if (mPropInvert->checkState() != Qt::Unchecked) return 150;

            // 布尔开关的三态：A 显示、B 反转 -> 半选；改选后共享调整到全部。
            KeymapControl toggleB = mc->profile().controls.at(idxB);
            toggleB.showHint = false;
            mc->setControl(idxB, toggleB);
            QApplication::processEvents();
            if (mPropInvert->checkState() != Qt::PartiallyChecked) return 151;
            mPropInvert->setCheckState(Qt::Checked);
            QApplication::processEvents();
            if (mc->profile().controls.at(idxA).showHint
                || mc->profile().controls.at(idxB).showHint) return 152;
            // 修改布尔值不应把显示为 [多个值...] 的 X 覆盖成第一个控件的值。
            if (qAbs(mc->profile().controls.at(idxA).x - 0.20) > 0.001
                || qAbs(mc->profile().controls.at(idxB).x - 0.50) > 0.001) return 153;
            mPropInvert->setCheckState(Qt::Unchecked);
            QApplication::processEvents();
            if (!mc->profile().controls.at(idxA).showHint
                || !mc->profile().controls.at(idxB).showHint) return 154;

            // 多选整体拖动：A、B 相对位置不变，C 不动。
            const double beforeAx = mc->profile().controls.at(idxA).x;
            const double beforeBx = mc->profile().controls.at(idxB).x;
            const double beforeCx = mc->profile().controls.at(idxC).x;
            const QPointF grab = mc->frameToWidget(0.20, 0.20);
            const QPointF moveTo = mc->frameToWidget(0.25, 0.25);
            send(QEvent::MouseButtonPress, grab, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, moveTo, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, moveTo, Qt::LeftButton, Qt::NoButton);
            if (qAbs(mc->profile().controls.at(idxA).x - (beforeAx + 0.05)) > 0.002
                || qAbs(mc->profile().controls.at(idxB).x - (beforeBx + 0.05)) > 0.002)
                return 124;
            if (qAbs(qAbs(mc->profile().controls.at(idxA).x - mc->profile().controls.at(idxB).x)
                     - qAbs(beforeAx - beforeBx)) > 0.002) return 125;
            if (qAbs(mc->profile().controls.at(idxC).x - beforeCx) > 0.0001) return 126;
            if (mc->selectedIndices().size() != 2) return 127;

            // 共享调整：编辑多选中的 X 覆盖所有选中项；Y 仍相同，其他混合字段保持。
            if (spinText(mPropX) != QStringLiteral("[多个值...]")) return 155;
            mPropX->setValue(26.0);
            QApplication::processEvents();
            if (qAbs(mc->profile().controls.at(idxA).x - 0.26) > 0.001
                || qAbs(mc->profile().controls.at(idxB).x - 0.26) > 0.001) return 156;
            if (qAbs(mc->profile().controls.at(idxA).y - 0.25) > 0.002
                || qAbs(mc->profile().controls.at(idxB).y - 0.25) > 0.002) return 157;
            if (spinText(mPropX) == QStringLiteral("[多个值...]")) return 158;

            // 多选删除一次删掉全部选中项，未选中的 C 保留。
            if (!mc->removeSelected()) return 128;
            if (mc->profile().controls.size() != 1
                || mc->profile().controls.at(0).key != QStringLiteral("C")) return 129;
            if (mc->selectedIndices().size() != 0) return 130;

            // 透明度与提示开关渲染：透明度 20% 与 100% 的抓图应不同。
            KeymapControl solo = mc->profile().controls.at(0);
            solo.x = 0.5;
            solo.y = 0.5;
            solo.radius = 0.20;
            solo.opacity = 1.0;
            solo.showHint = true;
            mc->setControl(0, solo);
            mc->setSelectedIndex(0);
            QApplication::processEvents();
            const QColor opaquePixel =
                mc->grab().toImage().pixelColor(mc->frameToWidget(0.5, 0.5).toPoint());
            solo.opacity = 0.2;
            solo.showHint = false;
            mc->setControl(0, solo);
            QApplication::processEvents();
            const QColor fadedPixel =
                mc->grab().toImage().pixelColor(mc->frameToWidget(0.5, 0.5).toPoint());
            if (opaquePixel == fadedPixel) return 131;
            if (!marqueeEditor.save()) return 132;
            const KeymapProfile marqueeSaved =
                KeymapProfile::load(QStringLiteral("com.example.marquee"));
            if (marqueeSaved.controls.size() != 1
                || qAbs(marqueeSaved.controls.at(0).opacity - 0.2) > 0.0001
                || marqueeSaved.controls.at(0).showHint) return 133;
            marqueeEditor.close();
            QApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }

        // 独立窗口复用：同一投屏目标再次打开应激活已有实例。
        KeymapEditorWindow* first =
            KeymapEditorWindow::openForProfile(QStringLiteral("com.example.reuse"), cpuSnapshot);
        if (!first) return 50;
        QApplication::processEvents();
        KeymapEditorWindow* second =
            KeymapEditorWindow::openForProfile(QStringLiteral("com.example.reuse"), cpuSnapshot);
        if (second != first) return 51;
        first->close();
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        // 投屏窗口菜单“按键映射……”打开独立顶层窗口并带入快照。
        MirrorWindow menuWindow(nullptr, false);
        menuWindow.setKeymapProfileKey(QStringLiteral("com.example.menu"));
        menuWindow.presentFrame(frame);
        menuWindow.show();
        QApplication::processEvents();
        auto* menuButton =
            menuWindow.findChild<ElaToolButton*>(QStringLiteral("WindowMenuButton"));
        if (!menuButton) return 52;
        const QPointF menuPos = QRectF(menuButton->rect()).center();
        QMouseEvent menuPress(QEvent::MouseButtonPress, menuPos,
                              menuButton->mapToGlobal(menuPos), Qt::LeftButton,
                              Qt::LeftButton, Qt::NoModifier);
        QMouseEvent menuRelease(QEvent::MouseButtonRelease, menuPos,
                                menuButton->mapToGlobal(menuPos), Qt::LeftButton,
                                Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(menuButton, &menuPress);
        QApplication::sendEvent(menuButton, &menuRelease);
        QApplication::processEvents();
        auto* menu = menuWindow.findChild<ElaMenu*>(QStringLiteral("MirrorWindowMenu"));
        if (!menu || menu->actions().size() < 2) return 53;
        menu->actions().at(1)->trigger();
        menu->close();
        QApplication::processEvents();
        KeymapEditorWindow* opened = nullptr;
        for (QWidget* topLevel : QApplication::topLevelWidgets()) {
            auto* candidate = qobject_cast<KeymapEditorWindow*>(topLevel);
            if (candidate && candidate->profileKey() == QStringLiteral("com.example.menu")) {
                opened = candidate;
                break;
            }
        }
        if (!opened || opened->parentWidget() != nullptr || !opened->isWindow()) return 54;
        if (!opened->canvas() || opened->canvas()->snapshot().isNull()) return 55;
        if (!menuWindow.findChild<QWidget*>(QStringLiteral("KeymapOverlay"))) return 140;
        opened->close();
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        // 投屏窗口上的透明叠加层：按配置绘制提示；关闭提示或调低透明度应反映到画面。
        {
            KeymapOverlay overlay;
            overlay.resize(320, 200);
            overlay.setFrameSize(QSize(320, 200));
            KeymapProfile overlayProfile;
            overlayProfile.package = QStringLiteral("overlay.test");
            overlayProfile.enabled = true;
            KeymapControl control;
            control.type = KeymapControl::Type::Tap;
            control.x = 0.5;
            control.y = 0.5;
            control.radius = 0.15;
            control.key = QStringLiteral("F");
            control.opacity = 1.0;
            control.showHint = true;
            overlayProfile.controls.append(control);
            overlay.setProfile(overlayProfile);
            overlay.show();
            QApplication::processEvents();
            if (overlay.contentRect() != QRectF(0, 0, 320, 200)) return 141;
            const QColor opaqueCenter = overlay.grab().toImage().pixelColor(160, 100);
            if (opaqueCenter.alpha() == 0) return 142;
            control.opacity = 0.3;
            overlayProfile.controls[0] = control;
            overlay.setProfile(overlayProfile);
            QApplication::processEvents();
            const QColor fadedCenter = overlay.grab().toImage().pixelColor(160, 100);
            if (fadedCenter.alpha() >= opaqueCenter.alpha()) return 143;
            control.showHint = false;
            overlayProfile.controls[0] = control;
            overlay.setProfile(overlayProfile);
            QApplication::processEvents();
            const QColor hiddenCenter = overlay.grab().toImage().pixelColor(160, 100);
            if (hiddenCenter.alpha() != 0) return 144;
            control.showHint = true;
            overlayProfile.controls[0] = control;
            overlayProfile.enabled = false;
            overlay.setProfile(overlayProfile);
            QApplication::processEvents();
            if (overlay.grab().toImage().pixelColor(160, 100).alpha() != 0) return 159;
            overlayProfile.enabled = true;
            overlayProfile.hints = false;
            overlay.setProfile(overlayProfile);
            QApplication::processEvents();
            if (overlay.grab().toImage().pixelColor(160, 100).alpha() != 0) return 160;
            overlay.close();
        }

        // 配置绑定与窗口启用状态：立即生效、启用属于窗口而非配置内容、删除后回退。
        {
            if (KeymapProfile::normalizeTarget(QString()) != KeymapProfile::desktopTarget()
                || KeymapProfile::normalizeTarget(QStringLiteral("DESKTOP"))
                    != KeymapProfile::desktopTarget()) return 322;
            KeymapProfile targetProfile;
            targetProfile.package = QStringLiteral("com.example.bind");
            KeymapControl targetControl;
            targetControl.type = KeymapControl::Type::Tap;
            targetControl.x = 0.25;
            targetControl.y = 0.25;
            targetControl.key = QStringLiteral("H");
            targetProfile.controls.append(targetControl);
            if (!targetProfile.save(QStringLiteral("com.example.bind"))) return 303;
            KeymapProfile namedProfile;
            namedProfile.package = QStringLiteral("my-layout");
            KeymapControl namedControl;
            namedControl.type = KeymapControl::Type::Tap;
            namedControl.x = 0.5;
            namedControl.y = 0.5;
            namedControl.key = QStringLiteral("G");
            namedProfile.controls.append(namedControl);
            if (!namedProfile.save(QStringLiteral("my-layout"))) return 304;
            if (KeymapProfile::load(QStringLiteral("my-layout")).enabled) return 323;
            if (KeymapProfile::profileKeyForTarget(QStringLiteral("com.example.bind"))
                != QStringLiteral("com.example.bind")) return 305;

            MirrorWindow bindingWindow(nullptr, false);
            bindingWindow.setKeymapProfileKey(QStringLiteral("com.example.bind"));
            bindingWindow.presentFrame(frame);
            bindingWindow.show();
            QApplication::processEvents();
            auto* bindingOverlay = bindingWindow.findChild<KeymapOverlay*>();
            if (!bindingOverlay || bindingOverlay->profile().package != QStringLiteral("com.example.bind")
                || bindingOverlay->profile().enabled
                || bindingOverlay->profile().controls.size() != 1) return 324;
            auto* bindMenuButton =
                bindingWindow.findChild<ElaToolButton*>(QStringLiteral("WindowMenuButton"));
            if (!bindMenuButton) return 306;
            const QPointF bindMenuPos = QRectF(bindMenuButton->rect()).center();
            QMouseEvent bindPress(QEvent::MouseButtonPress, bindMenuPos,
                                  bindMenuButton->mapToGlobal(bindMenuPos), Qt::LeftButton,
                                  Qt::LeftButton, Qt::NoModifier);
            QMouseEvent bindRelease(QEvent::MouseButtonRelease, bindMenuPos,
                                    bindMenuButton->mapToGlobal(bindMenuPos), Qt::LeftButton,
                                    Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(bindMenuButton, &bindPress);
            QApplication::sendEvent(bindMenuButton, &bindRelease);
            QApplication::processEvents();
            auto* bindMenu = bindingWindow.findChild<ElaMenu*>(QStringLiteral("MirrorWindowMenu"));
            if (!bindMenu || bindMenu->actions().size() < 2) return 306;
            bindMenu->actions().at(1)->trigger();
            bindMenu->close();
            QApplication::processEvents();
            KeymapEditorWindow* bindEditor = nullptr;
            for (QWidget* topLevel : QApplication::topLevelWidgets()) {
                auto* candidate = qobject_cast<KeymapEditorWindow*>(topLevel);
                if (candidate && candidate->profileKey() == QStringLiteral("com.example.bind")) {
                    bindEditor = candidate;
                    break;
                }
            }
            if (!bindEditor) return 306;
            auto* bindCombo = bindEditor->findChild<QComboBox*>(QStringLiteral("ProfileCombo"));
            auto* bindEnabled =
                bindEditor->findChild<QCheckBox*>(QStringLiteral("ProfileEnabledCheck"));
            if (!bindCombo || !bindEnabled) return 307;
            int activatedCount = 0;
            QString activatedTarget;
            QString activatedKey = QStringLiteral("unset");
            QObject::connect(bindEditor, &KeymapEditorWindow::profileActivated, bindEditor,
                             [&](const QString& target, const QString& key) {
                                 ++activatedCount;
                                 activatedTarget = target;
                                 activatedKey = key;
                             });

            // 启用只改窗口绑定并立即刷新叠加层；不保存配置内容、不产生未保存标记。
            bindEnabled->setChecked(true);
            QApplication::processEvents();
            if (activatedCount != 1 || activatedTarget != QStringLiteral("com.example.bind")
                || activatedKey != QStringLiteral("com.example.bind")) return 325;
            KeymapBinding directBinding =
                KeymapProfile::bindingForTarget(QStringLiteral("com.example.bind"));
            if (!directBinding.enabled
                || directBinding.profileKey != QStringLiteral("com.example.bind")
                || KeymapProfile::load(QStringLiteral("com.example.bind")).enabled) return 326;
            if (!bindingOverlay->profile().enabled
                || bindCombo->currentText().endsWith(QStringLiteral(" *"))) return 327;

            const int namedIndex = bindCombo->findData(QStringLiteral("my-layout"));
            if (namedIndex < 0) return 308;
            bindCombo->setCurrentIndex(namedIndex);
            QMetaObject::invokeMethod(bindCombo, "activated", Q_ARG(int, namedIndex));
            QApplication::processEvents();
            if (bindEditor->profileKey() != QStringLiteral("my-layout")) return 309;
            if (activatedCount != 2 || activatedTarget != QStringLiteral("com.example.bind")
                || activatedKey != QStringLiteral("my-layout")) return 310;
            if (KeymapProfile::profileKeyForTarget(QStringLiteral("com.example.bind"))
                != QStringLiteral("my-layout")) return 311;
            const KeymapProfile bound = KeymapProfile::loadForTarget(QStringLiteral("com.example.bind"));
            if (!bound.enabled || bound.controls.size() != 1
                || bound.controls.at(0).key != QStringLiteral("G")) return 312;
            if (!bindingOverlay || bindingOverlay->profile().package != QStringLiteral("my-layout")
                || !bindingOverlay->profile().enabled
                || bindingOverlay->profile().controls.size() != 1) return 313;
            if (KeymapProfile::load(QStringLiteral("my-layout")).enabled) return 328;

            // 同一个配置绑定给第二个窗口：启用状态互不影响。
            if (!KeymapProfile::assignProfileToTarget(QStringLiteral("com.example.other"),
                                                      QStringLiteral("my-layout"))) return 329;
            const KeymapProfile otherProfile =
                KeymapProfile::loadForTarget(QStringLiteral("com.example.other"));
            if (otherProfile.enabled || otherProfile.controls.size() != 1) return 330;

            bindEnabled->setChecked(false);
            QApplication::processEvents();
            if (activatedCount != 3
                || KeymapProfile::bindingForTarget(QStringLiteral("com.example.bind")).enabled
                || bindingOverlay->profile().enabled) return 331;
            bindEnabled->setChecked(true);
            QApplication::processEvents();
            if (activatedCount != 4 || !bindingOverlay->profile().enabled) return 332;

            if (!bindEditor->deleteCurrentProfile()) return 314;
            QApplication::processEvents();
            if (KeymapProfile::exists(QStringLiteral("my-layout"))) return 333;
            if (KeymapProfile::profileKeyForTarget(QStringLiteral("com.example.bind"))
                != QStringLiteral("com.example.bind")) return 315;
            if (activatedCount != 5 || activatedKey != QStringLiteral("com.example.bind")) return 316;
            if (!bindingOverlay
                || bindingOverlay->profile().package != QStringLiteral("com.example.bind")
                || bindingOverlay->profile().enabled
                || bindingOverlay->profile().controls.size() != 1) return 317;
            const KeymapBinding otherAfterDelete =
                KeymapProfile::bindingForTarget(QStringLiteral("com.example.other"));
            if (otherAfterDelete.enabled
                || otherAfterDelete.profileKey != QStringLiteral("com.example.other")) return 334;
            if (bindEditor->profileKey() != QStringLiteral("com.example.bind")) return 335;

            bindEditor->close();
            QApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            bindingWindow.close();
            KeymapProfile::clearAll();
        }
        KeymapProfile::clearAll();
        QStandardPaths::setTestModeEnabled(false);
        menuWindow.close();
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--window-menu")) {
        MirrorWindow window(nullptr, false);
        window.setWindowTitle(QStringLiteral("window-menu probe"));
        window.show();
        QApplication::processEvents();

        auto* button = window.findChild<ElaToolButton*>(QStringLiteral("WindowMenuButton"));
        if (!button || !button->isVisible()) return 1;
        const QPointF buttonPos = QRectF(button->rect()).center();
        const QPointF buttonGlobal = button->mapToGlobal(buttonPos);
        QMouseEvent press(QEvent::MouseButtonPress, buttonPos, buttonGlobal,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, buttonPos, buttonGlobal,
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(button, &press);
        QApplication::sendEvent(button, &release);
        QApplication::processEvents();

        auto* menu = window.findChild<ElaMenu*>(QStringLiteral("MirrorWindowMenu"));
        if (!menu || !menu->isVisible()) return 2;
        const QStringList texts = [menu] {
            QStringList result;
            for (QAction* action : menu->actions()) result << action->text();
            return result;
        }();
        if (texts != QStringList{QStringLiteral("全屏\tF11"), QStringLiteral("按键映射……"),
                                 QStringLiteral("切换到后台"), QStringLiteral("关闭")}) return 3;
        if (menu->actions().at(2)->isEnabled()) return 4;

        menu->actions().at(0)->trigger();
        menu->close();
        QApplication::processEvents();
        auto* appBar = window.findChild<ElaAppBar*>();
        if (!window.isFullScreen() || (appBar && appBar->isVisible())) return 5;

        QKeyEvent f11(QEvent::KeyPress, Qt::Key_F11, Qt::NoModifier);
        QApplication::sendEvent(&window, &f11);
        QApplication::processEvents();
        if (!window.isFullScreen() || !appBar || appBar->isVisible()) return 6;

        const QPointF topLocal(window.width() / 2.0, 2.0);
        QMouseEvent hoverTop(QEvent::MouseMove, topLocal, window.mapToGlobal(topLocal),
                             Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &hoverTop);
        QApplication::processEvents();
        auto* backdrop =
            window.findChild<QWidget*>(QStringLiteral("FullScreenAppBarBackdrop"));
        if (!appBar->isVisible() || !backdrop || !backdrop->isVisible()) return 7;

        const QPointF contentLocal(window.width() / 2.0, 100.0);
        QMouseEvent hoverContent(QEvent::MouseMove, contentLocal, window.mapToGlobal(contentLocal),
                                 Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &hoverContent);
        QApplication::processEvents();
        if (appBar->isVisible() || backdrop->isVisible()) return 8;

        QApplication::sendEvent(&window, &f11);
        QApplication::processEvents();
        if (window.isFullScreen() || !appBar->isVisible()) return 9;

        window.setBackgroundAvailable(true);
        QApplication::sendEvent(button, &press);
        QApplication::sendEvent(button, &release);
        QApplication::processEvents();
        auto* reopened = window.findChild<ElaMenu*>(QStringLiteral("MirrorWindowMenu"));
        if (!reopened || !reopened->actions().at(2)->isEnabled()) return 10;
        reopened->close();
        window.close();
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-toggle")) {
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(KeymapProfile::databasePath());
        QDir(KeymapProfile::directoryPath()).removeRecursively();

        const QString target = QStringLiteral("com.example.toggle");
        KeymapProfile profile;
        profile.package = target;
        profile.toggle = QStringLiteral("F12");
        KeymapControl control;
        control.type = KeymapControl::Type::Tap;
        control.key = QStringLiteral("Space");
        profile.controls.append(control);
        if (!profile.save(target)) return 2;
        if (!KeymapProfile::assignProfileToTarget(target, target)) return 3;

        MirrorWindow window(nullptr, false);
        window.setKeymapProfileKey(target);
        window.show();
        QApplication::processEvents();
        auto* overlay = window.findChild<KeymapOverlay*>();
        if (!overlay || overlay->profile().enabled) return 4;
        int changes = 0;
        QObject::connect(&window, &MirrorWindow::keymapProfileChanged, &window,
                         [&](const QString&) { ++changes; });

        auto sendKey = [&window](QEvent::Type type, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                                 bool autoRepeat = false) {
            QKeyEvent event(type, Qt::Key_F12, modifiers, QString(), autoRepeat);
            QApplication::sendEvent(&window, &event);
            QApplication::processEvents();
        };
        auto pressF12 = [&sendKey]() {
            sendKey(QEvent::KeyPress);
            sendKey(QEvent::KeyRelease);
        };

        // 第一次只提示，第二次才切换；自动重复和带修饰键的 F12 不触发。
        pressF12();
        if (overlay->profile().enabled || changes != 0) return 5;
        sendKey(QEvent::KeyPress, Qt::NoModifier, true);
        if (overlay->profile().enabled || changes != 0) return 6;
        pressF12();
        if (!overlay->profile().enabled || changes != 1
            || !KeymapProfile::bindingForTarget(target).enabled
            || KeymapProfile::loadForTarget(target).controls.size() != 1) return 7;

        pressF12();
        if (!overlay->profile().enabled || changes != 1) return 8;
        pressF12();
        if (overlay->profile().enabled || changes != 2
            || KeymapProfile::bindingForTarget(target).enabled) return 9;

        sendKey(QEvent::KeyPress, Qt::ShiftModifier);
        sendKey(QEvent::KeyRelease, Qt::ShiftModifier);
        sendKey(QEvent::KeyPress, Qt::ShiftModifier);
        sendKey(QEvent::KeyRelease, Qt::ShiftModifier);
        if (overlay->profile().enabled || changes != 2) return 10;

        sendKey(QEvent::KeyPress, Qt::NoModifier, true);
        sendKey(QEvent::KeyPress, Qt::NoModifier, true);
        if (overlay->profile().enabled || changes != 2) return 11;

        // 未保存配置的目标按两次只给出失败提示，不改变启用状态。
        window.setKeymapProfileKey(QStringLiteral("com.example.missing"));
        QApplication::processEvents();
        const int beforeMissing = changes;
        pressF12();
        pressF12();
        if (changes != beforeMissing
            || KeymapProfile::bindingForTarget(QStringLiteral("com.example.missing")).enabled) return 12;

        window.close();
        KeymapProfile::clearAll();
        QStandardPaths::setTestModeEnabled(false);
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-close-prompt")) {
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(KeymapProfile::databasePath());
        QDir(KeymapProfile::directoryPath()).removeRecursively();

        const QString key = QStringLiteral("com.example.closeprompt");
        KeymapProfile seed;
        seed.package = key;
        if (!seed.save(key)) return 2;
        QImage snapshot(320, 200, QImage::Format_RGB32);
        snapshot.fill(Qt::black);

        auto scheduleDialogButton = [](const QString& text, bool* clicked) {
            QTimer::singleShot(0, [text, clicked]() {
                for (QWidget* widget : QApplication::topLevelWidgets()) {
                    auto* dialog = qobject_cast<ElaContentDialog*>(widget);
                    if (!dialog || !dialog->isVisible()) continue;
                    for (auto* button : dialog->findChildren<ElaPushButton*>()) {
                        if (button->text() == text) {
                            if (clicked) *clicked = true;
                            button->click();
                            return;
                        }
                    }
                }
            });
        };

        KeymapEditorWindow editor(key, snapshot);
        editor.resize(900, 700);
        editor.show();
        QApplication::processEvents();
        if (editor.windowTitle() != QStringLiteral("按键映射 - %1").arg(key)) return 3;
        editor.canvas()->addControl(KeymapControl::Type::Tap);
        QApplication::processEvents();
        if (!editor.windowTitle().endsWith(QStringLiteral(" *"))) return 4;

        // 取消：保留窗口和未保存内容。
        bool clicked = false;
        scheduleDialogButton(QStringLiteral("取消"), &clicked);
        editor.close();
        QApplication::processEvents();
        if (!clicked || !editor.isVisible()
            || !editor.windowTitle().endsWith(QStringLiteral(" *"))) return 5;

        // 不保存：直接关闭，不修改已保存的配置。
        clicked = false;
        scheduleDialogButton(QStringLiteral("不保存"), &clicked);
        editor.close();
        QApplication::processEvents();
        if (!clicked || editor.isVisible()) return 6;
        if (!KeymapProfile::load(key).controls.isEmpty()) return 7;

        // 保存：写入配置后关闭。
        KeymapEditorWindow saveEditor(key, snapshot);
        saveEditor.show();
        QApplication::processEvents();
        saveEditor.canvas()->addControl(KeymapControl::Type::Tap);
        QApplication::processEvents();
        if (!saveEditor.windowTitle().endsWith(QStringLiteral(" *"))) return 8;
        clicked = false;
        scheduleDialogButton(QStringLiteral("保存"), &clicked);
        saveEditor.close();
        QApplication::processEvents();
        if (!clicked || saveEditor.isVisible()) return 9;
        if (KeymapProfile::load(key).controls.size() != 1) return 10;

        // 无未保存更改时不弹提示。
        KeymapEditorWindow cleanEditor(key, snapshot);
        cleanEditor.show();
        QApplication::processEvents();
        bool unexpectedDialog = false;
        scheduleDialogButton(QStringLiteral("取消"), &unexpectedDialog);
        cleanEditor.close();
        QApplication::processEvents();
        if (unexpectedDialog || cleanEditor.isVisible()) return 11;

        KeymapProfile::clearAll();
        QStandardPaths::setTestModeEnabled(false);
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-pinch")) {
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(KeymapProfile::databasePath());
        QDir(KeymapProfile::directoryPath()).removeRecursively();

        const QString key = QStringLiteral("com.example.pinch");
        KeymapProfile seed;
        seed.package = key;
        if (!seed.save(key)) return 2;
        QImage snapshot(320, 200, QImage::Format_RGB32);
        snapshot.fill(Qt::black);

        KeymapEditorWindow editor(key, snapshot);
        editor.resize(1100, 760);
        editor.show();
        QApplication::processEvents();
        KeymapCanvas* canvas = editor.canvas();
        auto* addPinch = editor.findChild<ElaPushButton*>(QStringLiteral("AddPinchButton"));
        auto* dirCombo = editor.findChild<ElaComboBox*>(QStringLiteral("PropPinchDirectionCombo"));
        auto* deleteButton = editor.findChild<ElaPushButton*>(QStringLiteral("DeleteControlButton"));
        auto* propType = editor.findChild<ElaText*>(QStringLiteral("PropTypeLabel"));
        if (!canvas || !addPinch || !dirCombo || !deleteButton || !propType) return 3;
        if (editor.findChild<ElaPushButton*>(QStringLiteral("AddPinchInButton"))
            || editor.findChild<ElaPushButton*>(QStringLiteral("AddPinchOutButton")))
            return 3;

        const auto pairSpan = [](const KeymapControl& a, const KeymapControl& b, bool end) {
            const QSize frame(320, 200);
            const double ax = (end ? a.toX : a.x) * frame.width();
            const double ay = (end ? a.toY : a.y) * frame.height();
            const double bx = (end ? b.toX : b.x) * frame.width();
            const double by = (end ? b.toY : b.y) * frame.height();
            return QLineF(QPointF(ax, ay), QPointF(bx, by)).length();
        };
        const auto sendMouse = [canvas](QEvent::Type type, const QPointF& pos,
                                        Qt::MouseButton button, Qt::MouseButtons buttons) {
            QMouseEvent event(type, pos, canvas->mapToGlobal(pos), button, buttons, Qt::NoModifier);
            QApplication::sendEvent(canvas, &event);
        };

        // 双指预设：只多一个“+ 双指”按钮，一次生成两个普通 Swipe，默认内滑，同键、同组合标识、不同手指序号。
        addPinch->click();
        QApplication::processEvents();
        KeymapProfile profile = canvas->profile();
        if (profile.controls.size() != 2) return 4;
        const KeymapControl inLeft = profile.controls.at(0);
        const KeymapControl inRight = profile.controls.at(1);
        if (inLeft.type != KeymapControl::Type::Swipe || inRight.type != KeymapControl::Type::Swipe)
            return 5;
        if (inLeft.gesture.kind != QStringLiteral("pinch") || !inLeft.gesture.isValid()
            || !inLeft.gesture.sameGroup(inRight.gesture))
            return 6;
        if (inLeft.gesture.group == inRight.gesture.group && inLeft.gesture.group.isEmpty()) return 7;
        if (inLeft.gesture.finger != 0 || inRight.gesture.finger != 1) return 8;
        if (inLeft.key != inRight.key || inLeft.key != QStringLiteral("E")
            || inLeft.duration != inRight.duration)
            return 9;
        if (inLeft.x >= inLeft.toX || inRight.x <= inRight.toX) return 10;
        if (pairSpan(inLeft, inRight, true) >= pairSpan(inLeft, inRight, false) * 0.5) return 11;
        if (canvas->selectedIndices() != QList<int>({0, 1}) || canvas->selectedIndex() != -1) return 12;
        if (!propType->text().contains(QStringLiteral("双指内滑"))) return 13;
        if (!dirCombo->isVisible() || !dirCombo->isEnabled()
            || dirCombo->currentText() != QStringLiteral("内滑"))
            return 35;

        // 拖动任一手指的起点/箭身：整组平移，相对位置保持不变。
        const QPointF grab = canvas->frameToWidget((inLeft.x + inLeft.toX) * 0.5,
                                                   (inLeft.y + inLeft.toY) * 0.5);
        const QPointF moved = canvas->frameToWidget((inLeft.x + inLeft.toX) * 0.5 + 0.05,
                                                    (inLeft.y + inLeft.toY) * 0.5 + 0.05);
        sendMouse(QEvent::MouseButtonPress, grab, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, moved, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, moved, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        profile = canvas->profile();
        const KeymapControl movedLeft = profile.controls.at(0);
        const KeymapControl movedRight = profile.controls.at(1);
        if (qAbs((movedLeft.x - inLeft.x) - 0.05) > 0.003
            || qAbs((movedLeft.y - inLeft.y) - 0.05) > 0.003
            || qAbs((movedRight.x - inRight.x) - 0.05) > 0.003
            || qAbs((movedRight.y - inRight.y) - 0.05) > 0.003)
            return 14;
        if (qAbs((movedLeft.toX - movedLeft.x) - (inLeft.toX - inLeft.x)) > 1e-6
            || qAbs((movedRight.toX - movedRight.x) - (inRight.toX - inRight.x)) > 1e-6)
            return 15;

        // 单独拖动一个终点箭头：只调整该手指的轨迹，另一指与组合元数据不变。
        const QPointF endPos = canvas->frameToWidget(movedLeft.toX, movedLeft.toY);
        const QPointF endTarget = canvas->frameToWidget(movedLeft.toX + 0.07, movedLeft.toY);
        sendMouse(QEvent::MouseButtonPress, endPos, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, endTarget, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, endTarget, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        profile = canvas->profile();
        const KeymapControl bentLeft = profile.controls.at(0);
        const KeymapControl bentRight = profile.controls.at(1);
        if (qAbs((bentLeft.toX - movedLeft.toX) - 0.07) > 0.003
            || qAbs(bentLeft.toY - movedLeft.toY) > 0.003)
            return 16;
        if (qAbs(bentLeft.x - movedLeft.x) > 1e-6
            || qAbs(bentRight.toX - movedRight.toX) > 1e-6
            || qAbs(bentRight.toY - movedRight.toY) > 1e-6)
            return 17;
        if (!bentLeft.gesture.sameGroup(bentRight.gesture)
            || bentLeft.gesture.finger != 0 || bentRight.gesture.finger != 1
            || canvas->selectedIndices() != QList<int>({0, 1}))
            return 18;

        // Enter 为整组绑定：两个滑动共用新按键。
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(canvas, &enter);
        QApplication::processEvents();
        if (!canvas->isCapturingKey()) return 19;
        QKeyEvent fKey(QEvent::KeyPress, Qt::Key_F, Qt::NoModifier);
        QApplication::sendEvent(canvas, &fKey);
        QApplication::processEvents();
        profile = canvas->profile();
        if (canvas->isCapturingKey() || profile.controls.at(0).key != QStringLiteral("F")
            || profile.controls.at(1).key != QStringLiteral("F"))
            return 20;
        if (!editor.save()) return 21;

        // 保存/加载后仍是两个 WSA 兼容的普通 swipe，只多出可选 rs4aGesture 元数据。
        const KeymapProfile saved = KeymapProfile::load(key);
        if (saved.controls.size() != 2 || saved.controls.at(0).key != QStringLiteral("F")
            || saved.controls.at(1).key != QStringLiteral("F")
            || !saved.controls.at(0).gesture.sameGroup(saved.controls.at(1).gesture)
            || saved.controls.at(0).gesture.finger != 0
            || saved.controls.at(1).gesture.finger != 1
            || saved.controls.at(0).extraFields.contains(QStringLiteral("rs4aGesture")))
            return 22;
        const QJsonArray savedControls =
            saved.toJson().value(QStringLiteral("controls")).toArray();
        if (savedControls.size() != 2) return 23;
        for (int i = 0; i < savedControls.size(); ++i) {
            const QJsonObject object = savedControls.at(i).toObject();
            if (object.value(QStringLiteral("type")).toString() != QStringLiteral("swipe")
                || object.value(QStringLiteral("key")).toString() != QStringLiteral("F")
                || !object.contains(QStringLiteral("x"))
                || !object.contains(QStringLiteral("toX"))
                || !object.contains(QStringLiteral("duration")))
                return 24;
            const QJsonObject gesture = object.value(QStringLiteral("rs4aGesture")).toObject();
            if (gesture.value(QStringLiteral("kind")).toString() != QStringLiteral("pinch")
                || gesture.value(QStringLiteral("group")).toString()
                       != saved.controls.at(0).gesture.group
                || gesture.value(QStringLiteral("finger")).toInt(-1) != i)
                return 25;
        }

        // 属性里选“外滑”：两指起点终点互换变为由内向外张开，整组共用按键与元数据不变。
        const int outIndex = dirCombo->findText(QStringLiteral("外滑"));
        const int inIndex = dirCombo->findText(QStringLiteral("内滑"));
        if (outIndex < 0 || inIndex < 0) return 26;
        dirCombo->setCurrentIndex(outIndex);
        QMetaObject::invokeMethod(dirCombo, "activated", Q_ARG(int, outIndex));
        QApplication::processEvents();
        profile = canvas->profile();
        const KeymapControl outLeft = profile.controls.at(0);
        const KeymapControl outRight = profile.controls.at(1);
        if (qAbs(outLeft.x - bentLeft.toX) > 1e-6 || qAbs(outLeft.toX - bentLeft.x) > 1e-6
            || qAbs(outLeft.y - bentLeft.toY) > 1e-6 || qAbs(outLeft.toY - bentLeft.y) > 1e-6
            || qAbs(outRight.x - bentRight.toX) > 1e-6 || qAbs(outRight.toX - bentRight.x) > 1e-6
            || qAbs(outRight.y - bentRight.toY) > 1e-6 || qAbs(outRight.toY - bentRight.y) > 1e-6)
            return 27;
        if (outLeft.x <= outLeft.toX || outRight.x >= outRight.toX) return 28;
        if (pairSpan(outLeft, outRight, true) <= pairSpan(outLeft, outRight, false) * 2.0) return 29;
        if (!outLeft.gesture.sameGroup(outRight.gesture) || outLeft.key != QStringLiteral("F")
            || outRight.key != QStringLiteral("F") || dirCombo->currentIndex() != outIndex
            || !propType->text().contains(QStringLiteral("双指外滑")))
            return 30;
        if (!editor.save()) return 31;
        KeymapProfile outwardSaved = KeymapProfile::load(key);
        if (outwardSaved.controls.size() != 2
            || !outwardSaved.controls.at(0).gesture.sameGroup(outwardSaved.controls.at(1).gesture)
            || qAbs(outwardSaved.controls.at(0).x - outLeft.x) > 1e-6
            || qAbs(outwardSaved.controls.at(0).toX - outLeft.toX) > 1e-6)
            return 32;

        // 再切回内滑，几何恢复；属性下拉框与标题同步。
        dirCombo->setCurrentIndex(inIndex);
        QMetaObject::invokeMethod(dirCombo, "activated", Q_ARG(int, inIndex));
        QApplication::processEvents();
        profile = canvas->profile();
        if (qAbs(profile.controls.at(0).x - bentLeft.x) > 1e-6
            || qAbs(profile.controls.at(0).toX - bentLeft.toX) > 1e-6
            || qAbs(profile.controls.at(1).x - bentRight.x) > 1e-6
            || qAbs(profile.controls.at(1).toX - bentRight.toX) > 1e-6
            || dirCombo->currentIndex() != inIndex
            || !propType->text().contains(QStringLiteral("双指内滑")))
            return 33;

        // 再点同一个“+ 双指”：独立的新组合，默认内滑。
        addPinch->click();
        QApplication::processEvents();
        profile = canvas->profile();
        if (profile.controls.size() != 4) return 34;
        const KeymapControl newLeft = profile.controls.at(2);
        const KeymapControl newRight = profile.controls.at(3);
        if (!newLeft.gesture.isValid() || !newLeft.gesture.sameGroup(newRight.gesture)
            || newLeft.gesture.group == outwardSaved.controls.at(0).gesture.group
            || newLeft.gesture.finger != 0 || newRight.gesture.finger != 1)
            return 35;
        if (newLeft.x >= newLeft.toX || newRight.x <= newRight.toX) return 36;
        if (pairSpan(newLeft, newRight, true) >= pairSpan(newLeft, newRight, false) * 0.5) return 37;
        if (canvas->selectedIndices() != QList<int>({2, 3})) return 38;
        if (!propType->text().contains(QStringLiteral("双指内滑")) || dirCombo->currentIndex() != inIndex)
            return 39;

        // 单独点选组合中的任意一个，整组一起选中；删除选中则两个滑动一起删除，第一组不受影响。
        canvas->setSelectedIndex(-1);
        canvas->setSelectedIndex(2);
        QApplication::processEvents();
        if (canvas->selectedIndices() != QList<int>({2, 3})) return 40;
        deleteButton->click();
        QApplication::processEvents();
        profile = canvas->profile();
        if (profile.controls.size() != 2
            || profile.controls.at(0).gesture.group != outwardSaved.controls.at(0).gesture.group
            || profile.controls.at(1).gesture.group != outwardSaved.controls.at(1).gesture.group)
            return 41;
        if (!editor.save()) return 42;

        editor.close();
        QApplication::processEvents();
        KeymapProfile::clearAll();
        QStandardPaths::setTestModeEnabled(false);
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-look-props")) {
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(KeymapProfile::databasePath());
        QDir(KeymapProfile::directoryPath()).removeRecursively();

        const QString key = QStringLiteral("com.example.lookprops");
        KeymapProfile seed;
        seed.package = key;
        if (!seed.save(key)) return 2;
        QImage snapshot(320, 200, QImage::Format_RGB32);
        snapshot.fill(Qt::black);

        KeymapEditorWindow editor(key, snapshot);
        editor.resize(1100, 760);
        editor.show();
        QApplication::processEvents();
        KeymapCanvas* canvas = editor.canvas();
        auto* addLook = editor.findChild<ElaPushButton*>(QStringLiteral("AddLookButton"));
        auto* addTap = editor.findChild<ElaPushButton*>(QStringLiteral("AddTapButton"));
        auto* wheelCombo = editor.findChild<ElaComboBox*>(QStringLiteral("PropLookWheelCombo"));
        auto* fireCheck = editor.findChild<ElaCheckBox*>(QStringLiteral("PropFireKeyCheck"));
        auto* unlockCheck = editor.findChild<ElaCheckBox*>(QStringLiteral("PropUnlockMouseCheck"));
        auto* propKeyEdit = editor.findChild<QLineEdit*>(QStringLiteral("PropKeyEdit"));
        auto* propBindButton =
            editor.findChild<ElaPushButton*>(QStringLiteral("PropBindKeyButton"));
        if (!canvas || !addLook || !addTap || !wheelCombo || !fireCheck || !unlockCheck
            || !propKeyEdit || !propBindButton) return 3;
        if (fireCheck->toolTip() != QStringLiteral("当鼠标未被捕获时不捕获，这独立于解除鼠标锁定")) return 4;
        if (unlockCheck->toolTip() != QStringLiteral(
                "点击后解除鼠标锁定并释放光标；按键自身的映射点击仍会正常执行"))
            return 25;
        if (wheelCombo->count() != 3 || wheelCombo->itemText(0) != QStringLiteral("无")
            || wheelCombo->itemText(1) != QStringLiteral("视角上/下")
            || wheelCombo->itemText(2) != QStringLiteral("放大/缩小"))
            return 5;
        if (wheelCombo->isVisible() || fireCheck->isVisible() || unlockCheck->isVisible()) return 6;

        // 视角控件：滚轮属性可选无 / 视角上/下 / 放大/缩小；开火键对视角控件隐藏。
        addLook->click();
        QApplication::processEvents();
        if (canvas->profile().controls.size() != 1 || !wheelCombo->isVisible()
            || !wheelCombo->isEnabled() || wheelCombo->currentText() != QStringLiteral("无")
            || fireCheck->isVisible() || unlockCheck->isVisible())
            return 7;
        // 视角控件不需要按键绑定：属性面板隐藏“按键 / 绑定...”整行。
        if (propKeyEdit->isVisible() || propBindButton->isVisible()) return 500;
        const int zoomIndex = wheelCombo->findText(QStringLiteral("放大/缩小"));
        const int lookIndex = wheelCombo->findText(QStringLiteral("视角上/下"));
        const int noneIndex = wheelCombo->findText(QStringLiteral("无"));
        if (zoomIndex < 0 || lookIndex < 0 || noneIndex < 0) return 8;
        wheelCombo->setCurrentIndex(zoomIndex);
        QMetaObject::invokeMethod(wheelCombo, "activated", Q_ARG(int, zoomIndex));
        QApplication::processEvents();
        if (canvas->profile().controls.at(0).lookWheelMode != LookWheelMode::Zoom) return 9;
        if (!editor.save()) return 10;
        KeymapProfile saved = KeymapProfile::load(key);
        if (saved.controls.size() != 1 || saved.controls.at(0).lookWheelMode != LookWheelMode::Zoom)
            return 11;
        QJsonObject lookJson = saved.toJson().value(QStringLiteral("controls")).toArray()
                                   .at(0).toObject();
        if (lookJson.value(QStringLiteral("type")).toString() != QStringLiteral("look")
            || lookJson.value(QStringLiteral("rs4aWheel")).toString() != QStringLiteral("zoom")
            || lookJson.contains(QStringLiteral("rs4aFire")))
            return 12;

        // 点按/滑动：显示“开火键”，实时写回 rs4aFire；与解除鼠标锁定配置无关。
        addTap->click();
        QApplication::processEvents();
        if (canvas->profile().controls.size() != 2 || wheelCombo->isVisible()
            || !fireCheck->isVisible() || !fireCheck->isEnabled()
            || fireCheck->checkState() != Qt::Unchecked
            || !unlockCheck->isVisible() || !unlockCheck->isEnabled()
            || unlockCheck->checkState() != Qt::Unchecked)
            return 13;
        fireCheck->setCheckState(Qt::Checked);
        unlockCheck->setCheckState(Qt::Checked);
        QApplication::processEvents();
        if (!canvas->profile().controls.at(1).fireKey
            || !canvas->profile().controls.at(1).unlockMouse)
            return 14;
        if (!editor.save()) return 15;
        saved = KeymapProfile::load(key);
        if (saved.controls.size() != 2 || !saved.controls.at(1).fireKey
            || !saved.controls.at(1).unlockMouse
            || saved.controls.at(1).extraFields.contains(QStringLiteral("rs4aFire"))
            || saved.controls.at(1).extraFields.contains(QStringLiteral("rs4aUnlockMouse"))
            || saved.controls.at(0).lookWheelMode != LookWheelMode::Zoom)
            return 16;
        const QJsonArray savedControls =
            saved.toJson().value(QStringLiteral("controls")).toArray();
        if (!savedControls.at(1).toObject().value(QStringLiteral("rs4aFire")).toBool()
            || !savedControls.at(1).toObject().value(QStringLiteral("rs4aUnlockMouse")).toBool())
            return 17;
        if (!propKeyEdit->isVisible() || !propBindButton->isVisible()) return 501;

        fireCheck->setCheckState(Qt::Unchecked);
        unlockCheck->setCheckState(Qt::Unchecked);
        QApplication::processEvents();
        if (canvas->profile().controls.at(1).fireKey
            || canvas->profile().controls.at(1).unlockMouse)
            return 18;

        // 改回视角控件可将滚轮切换为视角上/下；保存后私有字段保留，标准 look 字段不变。
        canvas->setSelectedIndex(0);
        QApplication::processEvents();
        if (!wheelCombo->isVisible() || wheelCombo->currentText() != QStringLiteral("放大/缩小")
            || fireCheck->isVisible() || unlockCheck->isVisible()
            || propKeyEdit->isVisible() || propBindButton->isVisible())
            return 19;
        wheelCombo->setCurrentIndex(lookIndex);
        QMetaObject::invokeMethod(wheelCombo, "activated", Q_ARG(int, lookIndex));
        QApplication::processEvents();
        if (canvas->profile().controls.at(0).lookWheelMode != LookWheelMode::LookUpDown)
            return 20;
        if (!editor.save()) return 21;
        saved = KeymapProfile::load(key);
        if (saved.controls.at(0).lookWheelMode != LookWheelMode::LookUpDown
            || saved.controls.at(0).extraFields.contains(QStringLiteral("rs4aWheel"))
            || saved.controls.at(1).fireKey || saved.controls.at(1).unlockMouse)
            return 22;
        lookJson = saved.toJson().value(QStringLiteral("controls")).toArray().at(0).toObject();
        if (lookJson.value(QStringLiteral("rs4aWheel")).toString() != QStringLiteral("look")
            || lookJson.contains(QStringLiteral("rs4aFire")))
            return 23;
        const QJsonObject savedTapJson =
            saved.toJson().value(QStringLiteral("controls")).toArray().at(1).toObject();
        if (!savedTapJson.value(QStringLiteral("rs4aFire")).isUndefined()
            || !savedTapJson.value(QStringLiteral("rs4aUnlockMouse")).isUndefined())
            return 24;

        // Esc 在按键捕获期间留给绑定流程；非捕获状态关闭编辑器窗口。
        canvas->beginKeyCapture(1);
        QApplication::processEvents();
        if (!canvas->isCapturingKey()) return 502;
        {
            QKeyEvent escapePress(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(canvas, &escapePress);
        }
        QApplication::processEvents();
        if (!editor.isVisible() || !canvas->isCapturingKey()) return 503;
        canvas->cancelKeyCapture();
        QApplication::processEvents();
        {
            QKeyEvent escapePress(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(wheelCombo, &escapePress);
        }
        QApplication::processEvents();
        if (editor.isVisible()) return 504;

        editor.close();
        QApplication::processEvents();
        KeymapProfile::clearAll();
        QStandardPaths::setTestModeEnabled(false);
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-key-repeat")) {
        KeymapProfile profile;
        profile.package = QStringLiteral("repeat");
        profile.enabled = true;
        KeymapControl joystick;
        joystick.type = KeymapControl::Type::Joystick;
        joystick.x = 0.5;
        joystick.y = 0.5;
        joystick.radius = 0.25;
        joystick.keys = {QStringLiteral("W"), QStringLiteral("A"),
                         QStringLiteral("S"), QStringLiteral("D")};
        profile.controls = {joystick};
        KeymapMapper mapper;
        mapper.setProfile(profile);

        MirrorWindow window(nullptr, false);
        window.resize(640, 480);
        window.show();
        QApplication::processEvents();
        QImage frameImage(400, 200, QImage::Format_RGB32);
        frameImage.fill(Qt::black);
        window.presentFrame(frameImage);
        QApplication::processEvents();
        const QSize frame(400, 200);
        struct TouchEvent
        {
            quint8 action = 0;
            quint64 id = 0;
            QPoint pos;
        };
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize&, quint16) {
                             events.append({action, id, pos});
                         });
        QObject::connect(&window, &MirrorWindow::keyInput, &window,
                         [&](bool down, int key, Qt::KeyboardModifiers modifiers, const QString&) {
                             if (key == Qt::Key_W)
                             {
                                 mapper.handleKey(down, key, modifiers, frame);
                             }
                         });
        const auto sendKey = [&window](QEvent::Type type, bool autoRepeat) {
            QKeyEvent event(type, Qt::Key_W, Qt::NoModifier,
                            type == QEvent::KeyPress ? QStringLiteral("w") : QString(), autoRepeat);
            QApplication::sendEvent(&window, &event);
            QApplication::processEvents();
        };

        // 首次按下：从中心小圈起笔并移动到目标，之后保持。
        sendKey(QEvent::KeyPress, false);
        if (events.size() != 2 || events.at(0).action != 0 || events.at(0).pos != QPoint(200, 94)
            || events.at(1).action != 2 || events.at(1).pos != QPoint(200, 50))
            return 1;
        // Qt 的自动重复是“autoRepeat 松开 + autoRepeat 按下”成对出现；松开不得抬指，重复按下也不得重新起笔。
        for (int i = 0; i < 3; ++i)
        {
            sendKey(QEvent::KeyRelease, true);
            sendKey(QEvent::KeyPress, true);
        }
        if (events.size() != 2 || events.last().action != 2
            || events.last().pos != QPoint(200, 50))
            return 2;
        // 真正的松开发出唯一一次抬起，停在目标位置。
        sendKey(QEvent::KeyRelease, false);
        if (events.size() != 3 || events.last().action != 1 || events.last().pos != QPoint(200, 50))
            return 3;
        window.close();
        QApplication::processEvents();
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--keymap-mouse-lock")) {
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(KeymapProfile::databasePath());
        QDir(KeymapProfile::directoryPath()).removeRecursively();

        const QString key = QStringLiteral("com.example.mouselock");
        KeymapProfile seed;
        seed.package = key;
        if (!seed.save(key)) return 2;
        QImage snapshot(320, 200, QImage::Format_RGB32);
        snapshot.fill(Qt::black);

        KeymapEditorWindow editor(key, snapshot);
        editor.resize(1000, 760);
        editor.show();
        QApplication::processEvents();
        KeymapCanvas* canvas = editor.canvas();
        auto* unlockButton = editor.findChild<ElaPushButton*>(QStringLiteral("UnlockMouseButton"));
        auto* clearButton =
            editor.findChild<ElaPushButton*>(QStringLiteral("ClearUnlockMouseButton"));
        auto* modeCombo =
            editor.findChild<ElaComboBox*>(QStringLiteral("UnlockMouseModeCombo"));
        auto* disableImeCheck =
            editor.findChild<QCheckBox*>(QStringLiteral("DisableImeOnMouseLockCheck"));
        if (!canvas || !unlockButton || !clearButton || !modeCombo || !disableImeCheck) return 3;
        if (disableImeCheck->text() != QStringLiteral("鼠标被捕获时禁用输入法")) return 400;
        if (disableImeCheck->isChecked() || canvas->profile().disableImeOnMouseLock) return 401;
        const auto modeData = [modeCombo] {
            return static_cast<FreeCursorMode>(modeCombo->currentData().toInt());
        };

        // 独立配置默认空、按住方式；清除按钮在未设置时不可用。
        if (!canvas->profile().freeCursor.isEmpty()
            || canvas->profile().freeCursorMode != FreeCursorMode::Hold
            || modeData() != FreeCursorMode::Hold
            || unlockButton->text() != QStringLiteral("未设置") || clearButton->isEnabled())
            return 4;

        // 编辑器可直接捕获鼠标按键作为解除锁定键（右键）。
        canvas->beginUnlockMouseCapture();
        QApplication::processEvents();
        if (!canvas->isCapturingUnlockMouse()) return 5;
        const QPointF pressPos = canvas->rect().center();
        QMouseEvent press(QEvent::MouseButtonPress, pressPos, canvas->mapToGlobal(pressPos),
                          Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &press);
        QApplication::processEvents();
        if (canvas->isCapturingKey() || canvas->profile().freeCursor != QStringLiteral("RButton"))
            return 6;
        if (unlockButton->text() != QStringLiteral("RButton") || !clearButton->isEnabled()
            || !editor.windowTitle().endsWith(QStringLiteral(" *")))
            return 7;

        const int toggleIndex = modeCombo->findData(static_cast<int>(FreeCursorMode::Toggle));
        if (toggleIndex < 0) return 8;
        modeCombo->setCurrentIndex(toggleIndex);
        QMetaObject::invokeMethod(modeCombo, "activated", Q_ARG(int, toggleIndex));
        QApplication::processEvents();
        if (canvas->profile().freeCursorMode != FreeCursorMode::Toggle) return 9;
        disableImeCheck->setChecked(true);
        QApplication::processEvents();
        if (!canvas->profile().disableImeOnMouseLock) return 402;
        if (!editor.save()) return 10;
        KeymapProfile saved = KeymapProfile::load(key);
        if (saved.freeCursor != QStringLiteral("RButton")
            || saved.freeCursorMode != FreeCursorMode::Toggle
            || !saved.disableImeOnMouseLock) return 11;

        // 清除后回到空绑定，但方式选择仍会保存；禁用输入法可独立取消。
        clearButton->click();
        disableImeCheck->setChecked(false);
        QApplication::processEvents();
        if (!canvas->profile().freeCursor.isEmpty()
            || unlockButton->text() != QStringLiteral("未设置") || clearButton->isEnabled()
            || !editor.windowTitle().endsWith(QStringLiteral(" *")))
            return 12;
        if (!editor.save()) return 13;
        saved = KeymapProfile::load(key);
        if (!saved.freeCursor.isEmpty() || saved.freeCursorMode != FreeCursorMode::Toggle
            || saved.disableImeOnMouseLock) return 14;
        editor.close();
        QApplication::processEvents();

        // 运行时联动：视角激活时把光标锁在视角区域中心，窗口鼠标移动改发相对位移；切换键释放/恢复锁定。
        KeymapProfile runtime;
        runtime.package = key;
        runtime.enabled = true;
        runtime.freeCursor = QStringLiteral("RButton");
        runtime.freeCursorMode = FreeCursorMode::Toggle;
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.25;
        runtime.controls.append(look);
        KeymapMapper mapper;
        mapper.setProfile(runtime);
        MirrorWindow window(nullptr, false);
        window.resize(640, 480);
        window.show();
        QApplication::processEvents();
        QImage frameImage(400, 200, QImage::Format_RGB32);
        frameImage.fill(Qt::black);
        window.presentFrame(frameImage);
        QApplication::processEvents();
        const QSize frame(400, 200);
        QObject::connect(&mapper, &KeymapMapper::mouseLockChanged, &window,
                         [&window](bool locked, const QPointF& center, qreal radius,
                                   const QSize& frameSize) {
                             window.setKeymapMouseLock(locked, center, radius, frameSize);
                         });
        QList<QPointF> deltas;
        QObject::connect(&window, &MirrorWindow::mouseDeltaInput, &window,
                         [&deltas](const QPointF& delta, const QSize&) { deltas.append(delta); });
        QObject::connect(&window, &MirrorWindow::inputsReleased, &mapper,
                         &KeymapMapper::releaseAll);
        if (!mapper.handleMouseMove(QPointF(200, 100), frame)) return 15;
        if (!mapper.isMouseLocked() || !window.isKeymapMouseLocked()) return 16;
        const QPoint anchor = window.keymapMouseLockAnchor().toPoint();
        if (!window.rect().contains(anchor)) return 17;
        const QPoint globalAnchor = window.mapToGlobal(anchor);
        QMouseEvent move(QEvent::MouseMove, QPointF(anchor) + QPointF(12, -4),
                         QPointF(globalAnchor) + QPointF(12, -4), Qt::NoButton, Qt::NoButton,
                         Qt::NoModifier);
        QApplication::sendEvent(&window, &move);
        QApplication::processEvents();
        if (deltas.size() != 1 || deltas.first().x() <= 0.0 || deltas.first().y() >= 0.0) return 18;

        if (!mapper.handleMouseButton(true, Qt::RightButton, Qt::NoModifier, frame)) return 19;
        if (mapper.isMouseLocked() || window.isKeymapMouseLocked()) return 20;
        if (!mapper.handleMouseButton(false, Qt::RightButton, Qt::NoModifier, frame)) return 21;
        if (!mapper.handleMouseButton(true, Qt::RightButton, Qt::NoModifier, frame)) return 22;
        if (!mapper.isMouseLocked() || !window.isKeymapMouseLocked()) return 23;
        if (!mapper.handleMouseButton(false, Qt::RightButton, Qt::NoModifier, frame)) return 24;
        window.releaseTouches();
        if (window.isKeymapMouseLocked() || mapper.isMouseLocked()) return 25;
        window.close();

        KeymapProfile::clearAll();
        QStandardPaths::setTestModeEnabled(false);
        return 0;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--resize-gpu")) {
        auto* window = new MirrorWindow(nullptr, true);
        window->setWindowTitle(QStringLiteral("resize-gpu probe"));
        window->setFlexDisplay(true);
        window->resize(980, 700);
        window->show();

        QSize feedSize(640, 400);
        auto feedFrame = [window, &feedSize] {
            Scrcpy::VideoFrame frame;
            frame.size = feedSize;
            frame.strideY = feedSize.width();
            frame.strideUV = ((feedSize.width() + 1) / 2) * 2;
            frame.data = QByteArray(frame.strideY * feedSize.height()
                                        + frame.strideUV * ((feedSize.height() + 1) / 2),
                                    char(128));
            window->presentFrameYuv(frame);
        };

        auto* frameTimer = new QTimer(window);
        QObject::connect(frameTimer, &QTimer::timeout, window, feedFrame);
        frameTimer->start(33);
        feedFrame();

        auto* shrinkTimer = new QTimer(window);
        QObject::connect(shrinkTimer, &QTimer::timeout, window, [window, &feedSize] {
            static int width = 980;
            static int pause = 40;
            if (pause > 0) { --pause; return; }
            width -= 24;
            if (width < 560) { width = 980; pause = 40; }
            window->resize(width, 700);
            feedSize = QSize(qMax(160, width - 40), qMax(160, width / 2));
            QTimer::singleShot(120, window, [window] { window->finishResizeMask(); });
        });
        shrinkTimer->start(16);
        return app.exec();
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--resize-mask")) {        MirrorWindow window(nullptr, false);
        window.setFlexDisplay(true);
        window.show();
        QApplication::processEvents();
        window.resize(window.width() + 100, window.height() + 60);
        QApplication::processEvents();
        auto* mask = window.findChild<QWidget*>(QStringLiteral("resizeMask"));
        if (!mask || !mask->isVisible()) return 1;
        QImage frame(640, 400, QImage::Format_RGB32);
        frame.fill(Qt::red);
        window.presentFrame(frame);
        if (!mask->isVisible()) return 1;
        window.finishResizeMask();
        if (mask->isVisible()) return 1;
        window.resize(window.width() + 50, window.height() + 30);
        if (!mask->isVisible()) return 1;
        window.resize(window.width() - 80, window.height() - 40);
        QApplication::processEvents();
        if (mask->geometry() != mask->parentWidget()->rect()) return 1;
        const QImage maskImage = mask->grab().toImage();
        if (maskImage.pixelColor(0, 0) != QColor(Qt::black)
            || maskImage.pixelColor(maskImage.width() - 1, maskImage.height() - 1)
                != QColor(Qt::black)) return 1;

        MirrorWindow mainScreen(nullptr, false);
        mainScreen.show();
        QApplication::processEvents();
        mainScreen.resize(mainScreen.width() + 100, mainScreen.height() + 60);
        if (mainScreen.findChild<QWidget*>(QStringLiteral("resizeMask"))) return 1;
        int lastAction = -1;
        QPoint lastPoint;
        QObject::connect(&mainScreen, &MirrorWindow::mouseInput, &mainScreen,
            [&](int action, int, int, const QPoint& point, const QSize&) {
                lastAction = action;
                lastPoint = point;
            });
        const QPointF inside(mainScreen.rect().center());
        QMouseEvent press(QEvent::MouseButtonPress, inside, inside,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&mainScreen, &press);
        const QPointF outside(-100, -100);
        QMouseEvent release(QEvent::MouseButtonRelease, outside, outside,
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&mainScreen, &release);
        return lastAction == 1 && lastPoint.x() < 0 && lastPoint.y() < 0 ? 0 : 1;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--appbar-close")) {
        auto* window = new QWidget;
        QPointer<QWidget> guard(window);
        auto* bar = new ElaAppBar(window);
        ElaIconButton* closeButton = nullptr;
        for (auto* child : bar->findChildren<ElaIconButton*>()) {
            if (child->getAwesome() == ElaIconType::Xmark) {
                closeButton = child;
                break;
            }
        }
        if (!closeButton) {
            delete window;
            return 1;
        }
        window->show();
        QTimer::singleShot(0, window, [window] { delete window; });
        closeButton->click();
        const bool closedWithoutReentry = guard && !guard->isVisible();
        QApplication::processEvents();
        return closedWithoutReentry && !guard ? 0 : 1;
    }

    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--toast-stack")) {
        QFile file(QDir::currentPath() + QStringLiteral("/toast_stack.log"));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            return 1;
        }
        QTextStream out(&file);
        int failures = 0;
        failures += runToastStackCase("单条", {0}, out);
        failures += runToastStackCase("两条间隔 1s", {0, 1000}, out);
        failures += runToastStackCase("两条紧挨着", {0, 60}, out);
        failures += runToastStackCase("三条紧挨着", {0, 60, 120}, out);
        failures += runToastStallCase("界面线程卡 3s", 3000, false, out);
        failures += runToastStallCase("界面线程卡 20s", 20000, false, out);
        failures += runToastStallCase("窗口最小化", 0, true, out);
        failures += runToastElaWindowCase(out);
        failures += runDrawerDividerCase(out);
        failures += runTaskCenterCase(out);
        out << "RESULT=" << (failures == 0 ? QStringLiteral("OK") : QStringLiteral("FAIL"))
            << Qt::endl;
        out.flush();
        return failures == 0 ? 0 : 1;
    }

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
    check(!Utils::adbDaemonUnavailable(QStringLiteral("error: no such device '1.2.3.4:1'")),
          QStringLiteral("无关错误不算守护进程不可用"));

    // 守护进程活着但握手失败（卡死）：不能再甩"无法写入 adb.log"那口锅。
    {
        const QString stuck = QStringLiteral(
            "* daemon not running; starting now at tcp:5037\n"
            "could not read ok from ADB Server\n"
            "* failed to start daemon\n"
            "adb.exe: failed to check server version: cannot connect to daemon");
        check(Utils::adbDaemonUnavailable(stuck),
              QStringLiteral("握手失败判为守护进程不可用"));
        const QString advice = Utils::adbFailureHint(stuck);
        check(advice.contains(QStringLiteral("无响应")),
              QStringLiteral("无响应场景给出对应提示"));
        check(!advice.contains(QStringLiteral("adb.log")),
              QStringLiteral("无响应提示不再冒充日志文件错误"));
        // 这台机器有保留段时，提示里要带上清单和"adb 的行为我们改不了"这句。
        if (!Utils::excludedTcpPortRanges().isEmpty()) {
            check(advice.contains(QStringLiteral("这可能是 Hyper-V 的保留端口造成的")),
                  QStringLiteral("adb 提示里挂上保留端口清单"));
            check(advice.contains(QStringLiteral("rs4a 无法改变 adb 的端口分配行为")),
                  QStringLiteral("adb 提示里说明改不了 adb 的行为"));
            check(advice.contains(QStringLiteral("重试")), QStringLiteral("adb 提示里给出重试建议"));
        }
    }

    // 端口被系统拒绝（WSAEACCES/10013）：要认出这类文本并给出本机端口段的说明。
    {
        const QString denied = QStringLiteral(
            "电脑目录服务启动失败。2026/12/10 15:52:37 listen tcp4 127.0.0.1:0: bind: "
            "An attempt was made to access a socket in a way forbidden by its access permissions.");
        const QString hint = Utils::portExclusionHint(denied);
        check(!hint.isEmpty(), QStringLiteral("端口被拒时给出本机端口段说明"));
        check(hint.contains(QStringLiteral("WSAEACCES")), QStringLiteral("说明里点出 WSAEACCES"));
        // 这台机器上查得到保留段时，提示里要带上"当前保留端口是：…"的清单。
        if (!Utils::excludedTcpPortRanges().isEmpty()) {
            check(hint.contains(QStringLiteral("这可能是 Hyper-V 的保留端口造成的")),
                  QStringLiteral("提示里说明可能是 Hyper-V 保留端口"));
            check(hint.contains(QStringLiteral("winnat")), QStringLiteral("给出 winnat 处置命令"));
            const auto ranges = Utils::excludedTcpPortRanges();
            check(hint.contains(QString::number(ranges.first().first)),
                  QStringLiteral("清单里列出第一段保留端口"));
        }
        check(Utils::portExclusionHint(QStringLiteral("connect failed: closed")).isEmpty(),
              QStringLiteral("普通连接错误不套端口说明"));
        // 探测本身必须能跑通（返回值只用于判断比例，不做正数断言）。
        const int failures = Utils::probeLoopbackBinds(4);
        check(failures >= 0 && failures <= 4, QStringLiteral("本地端口探测返回合法次数"));
    }

    // 系统保留端口段：解析 netsh 的真实输出（含表头、分隔线、带 * 的管理员段）。
    {
        const QString sample = QStringLiteral(
            "\nProtocol tcp Port Exclusion Ranges\n\n"
            "Start Port    End Port      \n"
            "----------    --------      \n"
            "        80          80      \n"
            "      5357        5357      \n"
            "     13508       13508      \n"
            "     50000       50059     *\n"
            "     50065       50164      \n");
        const auto ranges = Utils::parseExcludedPortRanges(sample);
        check(ranges.size() == 5, QStringLiteral("解析出 5 段保留端口（实为 %1）").arg(ranges.size()));
        check(!ranges.isEmpty() && ranges.first() == qMakePair<quint16, quint16>(80, 80),
              QStringLiteral("第一段是 80-80"));
        check(ranges.size() >= 2
                  && ranges.at(1) == qMakePair<quint16, quint16>(5357, 5357),
              QStringLiteral("不带 * 的行也能解析"));
        check(ranges.size() >= 5
                  && ranges.last() == qMakePair<quint16, quint16>(50065, 50164),
              QStringLiteral("最后一段是 50065-50164"));
        check(Utils::parseExcludedPortRanges(QStringLiteral("no numbers here")).isEmpty(),
              QStringLiteral("没有数字的输出解析为空"));

        // 区间排版：单个端口写端口号，成段写 起-止，一行最多 6 项。
        const QString formatted = Utils::formatPortRanges(
            {qMakePair<quint16, quint16>(80, 80), qMakePair<quint16, quint16>(5000, 5099),
             qMakePair<quint16, quint16>(6000, 6000)});
        check(formatted == QStringLiteral("80, 5000-5099, 6000"),
              QStringLiteral("保留段排版正确（实为 %1）").arg(formatted));
        const QString wrapped = Utils::formatPortRanges(
            {qMakePair<quint16, quint16>(1, 1), qMakePair<quint16, quint16>(2, 2),
             qMakePair<quint16, quint16>(3, 3), qMakePair<quint16, quint16>(4, 4),
             qMakePair<quint16, quint16>(5, 5), qMakePair<quint16, quint16>(6, 6),
             qMakePair<quint16, quint16>(7, 7)});
        check(wrapped == QStringLiteral("1, 2, 3, 4, 5, 6\n7"),
              QStringLiteral("每 6 项换一行（实为 %1）").arg(QString(wrapped).replace('\n', '|')));

        // 真机查询：能拿到就给个合法区间表，拿不到（无 Hyper-V 的机器）也允许为空。
        const auto actual = Utils::excludedTcpPortRanges();
        bool sane = true;
        for (const auto& range : actual) {
            sane = sane && range.first <= range.second;
        }
        check(sane, QStringLiteral("系统保留段每段都是合法区间"));

        // 启动时那条摘要：括号里要给完整清单，并且说明"adb 的行为我们改不了"。
        if (!actual.isEmpty()) {
            const QString summary = Utils::excludedPortSummary();
            check(summary.contains(QString::number(actual.first().first)),
                  QStringLiteral("摘要括号里列出第一段端口"));
            check(summary.contains(QString::number(actual.last().second)),
                  QStringLiteral("摘要括号里列出最后一段端口"));
            check(summary.contains(QStringLiteral("rs4a 无法改变 adb 的端口分配行为")),
                  QStringLiteral("摘要里说明改不了 adb 的行为"));
            check(summary.contains(QStringLiteral("重试")), QStringLiteral("摘要里给出重试建议"));
        }

        // 挑端口：必须挑到，而且不在保留段里 —— 显式绑定保留段之外的端口在
        // "爆发期"也是成功的（实测 200 次全过），所以这里不该回退成 0。
        const quint16 picked = Utils::pickLoopbackPort();
        bool inExcluded = false;
        for (const auto& range : actual) {
            if (picked != 0 && picked >= range.first && picked <= range.second) inExcluded = true;
        }
        check(picked > 1024 && !inExcluded,
              QStringLiteral("挑到的端口 %1 在 1024 以上且不落在保留段里").arg(picked));
    }

    // ---- 虚拟屏上的根任务快照 ----
    //
    // 实测样本（Xiaomi / Android 16）：Edge“将选项卡移动到新的窗口”会在**同一块**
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
        const QList<DisplayTask> freeformTask = Utils::parseDisplayTasks(QStringLiteral(
            "RootTask id=105 bounds=[248,139][1472,827] displayId=6 userId=0\n"
            " configuration={1.0 ?mcc?mnc winConfig={ mActivityType=standard }}\n"
            "  taskId=105: com.android.documentsui/.files.FilesActivity"
            " bounds=[248,139][1472,827] userId=0 visible=true topActivity=ComponentInfo{x}\n"), 6);
        check(freeformTask.size() == 1
                  && freeformTask.first().bounds == QRect(248, 139, 1224, 688),
              QStringLiteral("根任务 bounds 被解析为像素矩形（小窗适配据此判断是否铺满）"));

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


