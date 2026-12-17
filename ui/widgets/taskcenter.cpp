// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "taskcenter.h"
#include <QCoreApplication>

#include "elateachingtip.h"
#include "taskbus.h"
#include "uistyle.h"

#include <QDateTime>
#include <QEnterEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

#include "ElaIcon.h"
#include "ElaIconButton.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaWidgetToolsDef.h"

namespace {

constexpr int kButtonSize = 36;
constexpr int kIconSize = 20;
constexpr int kRowGap = 4;
constexpr int kSpinIntervalMs = 16;
/// 每帧转多少度：16ms × 4° ≈ 1.44s 一圈，跟 Windows 的开机转圈差不多。
constexpr int kSpinStepDegrees = 4;
/// 面板内容宽度（ElaTeachingTip 自己按 sizeHint 定尺寸，这里给个下限）。
constexpr int kContentWidth = 320;

QColor themeColor(ElaThemeType::ThemeMode mode, ElaThemeType::ThemeColor color)
{
    // 注意不能写 ElaThemeColor(mode, color)：那个宏会把实参拼成
    // ElaThemeType::<实参>，传变量就变成 ElaThemeType::color 了。
    return eTheme->getThemeColor(mode, color);
}

QColor successColor(ElaThemeType::ThemeMode mode)
{
    return mode == ElaThemeType::Dark ? QColor(0x6C, 0xC3, 0x7A) : QColor(0x2C, 0x7A, 0x50);
}

QColor failureColor(ElaThemeType::ThemeMode mode)
{
    return mode == ElaThemeType::Dark ? QColor(0xE8, 0x7A, 0x97) : QColor(0xA8, 0x1E, 0x42);
}

/// 取一个"逻辑尺寸精确"的图标位图：按设备像素比渲染并带上 DPR，
/// 绘制时按逻辑像素对齐 —— 直接用 pixmap(20,20) 拿到的是 1.75 倍大的物理位图，
/// 居中/旋转的坐标全会偏。
QPixmap iconPixmap(ElaIconType::IconName glyph, int logicalSize, const QColor& color,
                   qreal devicePixelRatio)
{
    QIcon icon = ElaIcon::getInstance()->getElaIcon(glyph, logicalSize, color);
    QPixmap pixmap = icon.pixmap(QSize(logicalSize, logicalSize), devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    return pixmap;
}

} // namespace

TaskCenter::TaskCenter(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("TaskCenter"));
    setFixedSize(kButtonSize, kButtonSize);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
    setToolTip(QCoreApplication::translate("rs4a", "状态中心"));

    // ---- 面板：复用 ElaTeachingTip（卡片/阴影/尾巴/动画都是现成的） ----
    // 父对象必须是**顶层窗口**（和界面里其它气泡提示一致）；挂到子控件上时
    // Qt::Tool 窗口在当前窗口体系里不会真正弹出来。
    m_tip = new ElaTeachingTip(window());
    m_tip->setTitle(QCoreApplication::translate("rs4a", "状态中心"));
    m_content = new QWidget;
    auto* contentLayout = new QVBoxLayout(m_content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(kRowGap);
    m_content->setMinimumWidth(kContentWidth);

    // "清除已完成的条目"：右对齐的低强调文本按钮（和 Windows 状态中心一致）。
    auto* header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 2);
    header->addStretch();
    auto* clear = new QWidget(m_content);
    auto* clearLayout = new QHBoxLayout(clear);
    clearLayout->setContentsMargins(4, 0, 4, 0);
    auto* clearText = new ElaText(QCoreApplication::translate("rs4a", "清除已完成的条目"), UiStyle::FontDescription, clear);
    clearText->setWordWrap(false);
    UiStyle::ApplyDetailTextColor(clearText);
    clearLayout->addWidget(clearText);
    clear->setCursor(Qt::PointingHandCursor);
    clear->setFocusPolicy(Qt::StrongFocus);
    clear->installEventFilter(this);
    m_clearButton = clear;
    header->addWidget(clear);
    contentLayout->addLayout(header);

    m_rowLayout = new QVBoxLayout;
    m_rowLayout->setContentsMargins(0, 0, 0, 0);
    m_rowLayout->setSpacing(kRowGap);
    contentLayout->addLayout(m_rowLayout);

    m_empty = new ElaText(QCoreApplication::translate("rs4a", "暂无任务。"), UiStyle::FontDescription, m_content);
    m_empty->setWordWrap(false);
    UiStyle::ApplyDetailTextColor(m_empty);
    contentLayout->addWidget(m_empty);

    m_tip->setContentWidget(m_content);
    // 点这个按钮＝切换显示；点外面 / Esc 关闭，都是 ElaTeachingTip 的既有行为。
    m_tip->attachTo(this);
    connect(m_tip, &ElaTeachingTip::visibilityChanged, this, [this](bool) { update(); });

    m_spin.setInterval(kSpinIntervalMs);
    connect(&m_spin, &QTimer::timeout, this, [this]() {
        m_angle = (m_angle + kSpinStepDegrees) % 360;
        update();
    });

    connect(TaskBus::instance(), &TaskBus::changed, this, &TaskCenter::syncWithTasks);
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        rebuildRows();
        update();
    });
    syncWithTasks();
}

TaskCenter::~TaskCenter() = default;

bool TaskCenter::isPanelOpen() const
{
    return m_tip && m_tip->isVisible();
}

void TaskCenter::syncWithTasks()
{
    const TaskBus* bus = TaskBus::instance();
    m_running = bus->hasRunning();
    m_failed = bus->hasFailed();

    if (m_running && !m_spin.isActive())
    {
        m_spin.start();
    }
    else if (!m_running && m_spin.isActive())
    {
        m_spin.stop();
        m_angle = 0;
    }

    rebuildRows();
    update();
}

void TaskCenter::rebuildRows()
{
    const auto mode = eTheme->getThemeMode();
    const QColor text = themeColor(mode, ElaThemeType::BasicText);
    const QColor detailColor = themeColor(mode, ElaThemeType::BasicDetailsText);

    // 任务中心的条目少，整体重建比增量更新省心。
    while (QLayoutItem* item = m_rowLayout->takeAt(0))
    {
        if (QWidget* widget = item->widget())
        {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }

    const auto tasks = TaskBus::instance()->tasks();
    m_empty->setVisible(tasks.isEmpty());

    for (const TaskBus::Task& task : tasks)
    {
        auto* row = new QWidget(m_content);
        row->setObjectName(QStringLiteral("TaskCenterRow"));
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(8, 6, 8, 6);
        rowLayout->setSpacing(8);

        ElaIconType::IconName glyph = ElaIconType::CircleCheck;
        QColor color = successColor(mode);
        if (task.state == TaskBus::State::Running)
        {
            glyph = ElaIconType::Spinner;
            color = themeColor(mode, ElaThemeType::PrimaryNormal);
        }
        else if (task.state == TaskBus::State::Failed)
        {
            glyph = ElaIconType::CircleXmark;
            color = failureColor(mode);
        }
        auto* icon = new QLabel(row);
        icon->setFixedSize(kIconSize, kIconSize);
        icon->setAlignment(Qt::AlignCenter);
        icon->setPixmap(iconPixmap(glyph, kIconSize - 2, color, devicePixelRatioF()));
        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        rowLayout->addWidget(icon, 0, Qt::AlignTop);

        auto* textWidget = new QWidget(row);
        auto* textLayout = new QVBoxLayout(textWidget);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        auto* title = new ElaText(task.title, UiStyle::FontItemTitle, textWidget);
        title->setStyleSheet(QStringLiteral("color:%1;").arg(text.name()));
        title->setWordWrap(false);
        textLayout->addWidget(title);
        if (!task.detail.isEmpty())
        {
            auto* detail = new ElaText(task.detail, UiStyle::FontDescription, textWidget);
            detail->setStyleSheet(QStringLiteral("color:%1;").arg(detailColor.name()));
            detail->setWordWrap(true);
            textLayout->addWidget(detail);
        }
        rowLayout->addWidget(textWidget, 1);

        auto* dismiss = new ElaIconButton(ElaIconType::Xmark, 10, 20, 20, row);
        connect(dismiss, &ElaIconButton::clicked, this, [id = task.id]() {
            TaskBus::instance()->dismiss(id);
        });
        rowLayout->addWidget(dismiss, 0, Qt::AlignTop);

        QColor rowBackground = text;
        rowBackground.setAlpha(mode == ElaThemeType::Dark ? 20 : 12);
        row->setStyleSheet(
            QStringLiteral("#TaskCenterRow{background-color:rgba(%1,%2,%3,%4);border-radius:6px;}")
                .arg(rowBackground.red())
                .arg(rowBackground.green())
                .arg(rowBackground.blue())
                .arg(rowBackground.alpha()));
        m_rowLayout->addWidget(row);
        row->show();
    }

    m_rowLayout->invalidate();
    m_content->layout()->invalidate();
    m_content->updateGeometry();

    // 内容条数变了：面板开着就重新量尺寸（不重播动画），否则它会停在旧高度。
    if (m_tip && m_tip->isVisible())
    {
        m_tip->relayout();
    }
}

void TaskCenter::openPanel()
{
    if (m_tip && !m_tip->isVisible())
    {
        m_tip->toggleTip();
        update();
    }
}

void TaskCenter::closePanel()
{
    if (m_tip && m_tip->isVisible())
    {
        m_tip->toggleTip();
        update();
    }
}

bool TaskCenter::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_clearButton && event->type() == QEvent::KeyPress)
    {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Space || key->key() == Qt::Key_Return ||
            key->key() == Qt::Key_Enter)
        {
            if (!key->isAutoRepeat()) TaskBus::instance()->clearFinished();
            return true;
        }
    }
    if (watched == m_clearButton && event->type() == QEvent::MouseButtonRelease)
    {
        TaskBus::instance()->clearFinished();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void TaskCenter::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    const auto mode = eTheme->getThemeMode();
    const QColor text = themeColor(mode, ElaThemeType::BasicText);
    const QColor accent = themeColor(mode, ElaThemeType::PrimaryNormal);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // 悬停 / 面板打开时给一层浅底，跟 Win11 任务栏按钮的手感一致。
    if (m_hovered || isPanelOpen())
    {
        QColor background = text;
        background.setAlpha(mode == ElaThemeType::Dark ? 26 : 18);
        painter.setPen(Qt::NoPen);
        painter.setBrush(background);
        painter.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 6, 6);
    }

    // 进行中：Windows 开机那种"一圈点"的转圈；失败：红叉；其余：圆环。
    ElaIconType::IconName glyph = ElaIconType::Circle;
    QColor color = text;
    if (m_running)
    {
        glyph = ElaIconType::Spinner;
        color = accent;
    }
    else if (m_failed)
    {
        glyph = ElaIconType::CircleXmark;
        color = failureColor(mode);
    }

    const QPixmap pixmap = iconPixmap(glyph, kIconSize, color, devicePixelRatioF());
    const QSizeF logical = pixmap.deviceIndependentSize();
    const QRectF iconRect((width() - logical.width()) / 2.0, (height() - logical.height()) / 2.0,
                          logical.width(), logical.height());
    if (m_running)
    {
        // 绕图标中心转 —— 直接 drawPixmap 再旋转会绕左上角转，跑出按钮外。
        painter.save();
        painter.translate(iconRect.center());
        painter.rotate(m_angle);
        painter.translate(-iconRect.center());
        painter.drawPixmap(iconRect.topLeft(), pixmap);
        painter.restore();
    }
    else
    {
        painter.drawPixmap(iconRect.topLeft(), pixmap);
    }
}

void TaskCenter::mousePressEvent(QMouseEvent* event)
{
    // 关键：必须 accept。QWidget 默认"忽略"鼠标按压，事件会继续冒泡到
    // MainWindow —— 而弹出面板的"点外部关闭"过滤器看到这次冒泡的按压，
    // 会把刚打开的面板立刻关掉（表现就是点一下闪一下）。
    event->accept();
}

void TaskCenter::mouseReleaseEvent(QMouseEvent* event)
{
    // 切换逻辑在 ElaTeachingTip 的 TargetClickFilter 上（按下即切换），
    // 这里只把事件收掉，别让它再冒泡出去。
    event->accept();
}

void TaskCenter::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void TaskCenter::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QWidget::leaveEvent(event);
}
