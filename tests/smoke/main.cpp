// =============================================================================
//  ElaWidgetTools 接入冒烟测试
//  目的：证明「子模块 + 非侵入补丁 + 主工程链接」这条链路在 Qt 6.11 上可用。
//  做法：读主题色、用 ElaWindow 搭一个真实应用壳、离屏渲染成 PNG，全程无需人工交互。
// =============================================================================
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTextStream>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include "ElaApplication.h"
#include "ElaTheme.h"
#include "ElaWindow.h"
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

static QWidget *buildPage()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 28, 28, 28);
    lay->setSpacing(14);

    lay->addWidget(new ElaText(QStringLiteral("ElaWidgetTools 挂载成功"), 22));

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
    window->setWindowTitle(QStringLiteral("RealSubsystem4Android — ELA smoke"));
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

    eTheme->setThemeMode(ElaThemeType::Dark);
    QApplication::processEvents();
    const QImage dark = window->grab().toImage();
    const QString darkPath = QDir::currentPath() + QStringLiteral("/smoke_dark.png");
    out << "  dark  grab    = " << dark.width() << "x" << dark.height()
        << "  saved=" << (dark.save(darkPath) ? "yes" : "no") << Qt::endl;

    out << "RESULT=OK" << Qt::endl;
    out.flush();
    logFile.close();
    return 0;
}
