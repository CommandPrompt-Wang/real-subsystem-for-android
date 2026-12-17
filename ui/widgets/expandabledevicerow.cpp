// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "expandabledevicerow.h"
#include <QKeyEvent>
#include <QLayout>

#include "uistyle.h"

#include "ElaText.h"
#include "ElaTheme.h"

#include <QEnterEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace {

constexpr int kRowHeight = 38;

/// 0→100% 的入场时长。重播的 72%→100% 按幅度同比缩放为 320 × 28% ≈ 90ms，
/// 保证两段的平均速度一致。
constexpr int kIntroDurationMs = 320;
constexpr int kReplayDurationMs = 90;

} // namespace

ExpandableDeviceRow::ExpandableDeviceRow(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_header = new QWidget(this);
    m_header->setFixedHeight(kRowHeight);
    m_header->setCursor(Qt::PointingHandCursor);
    auto* headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(12, 0, 12, 0);

    m_title = new ElaText(m_header);
    m_title->setTextPixelSize(UiStyle::FontItemTitle);
    m_title->setWordWrap(false);
    m_title->setCursor(Qt::PointingHandCursor);
    // 让点击穿透到 header，由 eventFilter 统一处理展开/重播。
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    headerLayout->addWidget(m_title);
    headerLayout->addStretch();
    m_header->installEventFilter(this);
    root->addWidget(m_header);

    m_detail = new QWidget(this);
    auto* detailLayout = new QVBoxLayout(m_detail);
    detailLayout->setContentsMargins(12, 0, 12, 10);
    detailLayout->setSpacing(8);

    m_detailText = new ElaText(m_detail);
    m_detailText->setTextPixelSize(UiStyle::FontDescription);
    m_detailText->setWordWrap(true);
    m_detailText->setCursor(Qt::PointingHandCursor);
    m_detailText->installEventFilter(this);
    detailLayout->addWidget(m_detailText);

    m_actionLayout = new QHBoxLayout;
    m_actionLayout->setContentsMargins(0, 0, 0, 0);
    m_actionLayout->setSpacing(8);
    m_actionLayout->addStretch();
    detailLayout->addLayout(m_actionLayout);

    m_detail->setVisible(false);
    m_detail->setCursor(Qt::PointingHandCursor);
    m_detail->installEventFilter(this);
    root->addWidget(m_detail);

    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode) {
                applyDetailColor();
                update();
            });
    applyDetailColor();

    // 展开时左侧蓝条从中心的一个“点”长成整条竖线。
    m_indicatorAnimation = new QVariantAnimation(this);
    m_indicatorAnimation->setStartValue(0.0);
    m_indicatorAnimation->setEndValue(1.0);
    m_indicatorAnimation->setDuration(kIntroDurationMs);
    m_indicatorAnimation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_indicatorAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& value) {
                m_indicatorProgress = value.toReal();
                update();
            });
    connect(m_indicatorAnimation, &QVariantAnimation::finished, this, [this]() {
        m_indicatorProgress = 1.0;
        m_introActive = false;
        update();
    });
}

void ExpandableDeviceRow::setTexts(const QString& title, const QString& suffix,
                                   const QString& detail)
{
    m_titleText = title.trimmed().isEmpty() ? suffix : title.trimmed();
    m_suffixText = suffix;
    m_detailString = detail;
    updateTitle();
    if (m_detailText)
    {
        m_detailText->setText(detail);
    }
    setToolTip(QStringLiteral("%1\n%2").arg(m_titleText, m_suffixText));
}

void ExpandableDeviceRow::setExpanded(bool expanded)
{
    if (m_expanded == expanded)
    {
        return;
    }
    m_expanded = expanded;

    if (expanded)
    {
        m_introActive = true;
        startIndicatorAnimation(0.0, 1.0, kIntroDurationMs);
    }
    else
    {
        if (m_indicatorAnimation)
        {
            m_indicatorAnimation->stop();
        }
        m_introActive = false;
        m_indicatorProgress = 1.0;
    }

    m_detail->setVisible(expanded);
    updateTitle();
    updateGeometry();
    update();
}

void ExpandableDeviceRow::startIndicatorAnimation(qreal from, qreal to, int duration)
{
    if (!m_indicatorAnimation)
    {
        return;
    }
    m_indicatorAnimation->stop();
    m_indicatorAnimation->setKeyValues(QVariantAnimation::KeyValues());
    m_indicatorAnimation->setEasingCurve(QEasingCurve::OutCubic);
    m_indicatorAnimation->setDuration(duration);
    m_indicatorAnimation->setStartValue(from);
    m_indicatorAnimation->setEndValue(to);
    m_indicatorProgress = from;
    update();
    m_indicatorAnimation->start();
}

void ExpandableDeviceRow::keyPressEvent(QKeyEvent* event)
{
    if (event->modifiers() == Qt::NoModifier && event->key() == Qt::Key_Space)
    {
        if (!event->isAutoRepeat()) handleHeaderClicked();
        event->accept();
        return;
    }
    if (event->modifiers() == Qt::NoModifier &&
        (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down ||
         event->key() == Qt::Key_Left || event->key() == Qt::Key_Right))
    {
        QList<ExpandableDeviceRow*> rows;
        if (auto* layout = parentWidget()->layout())
        {
            for (int i = 0; i < layout->count(); ++i)
            {
                if (auto* row = qobject_cast<ExpandableDeviceRow*>(layout->itemAt(i)->widget()))
                    rows.append(row);
            }
        }
        const int step = (event->key() == Qt::Key_Up || event->key() == Qt::Key_Left) ? -1 : 1;
        for (int index = rows.indexOf(this) + step; index >= 0 && index < rows.size(); index += step)
        {
            if (rows[index]->isVisible() && rows[index]->isEnabled())
            {
                rows[index]->setFocus(Qt::TabFocusReason);
                break;
            }
        }
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ExpandableDeviceRow::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    update();
}

void ExpandableDeviceRow::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    update();
}

void ExpandableDeviceRow::handleHeaderClicked()
{
    if (m_expanded)
    {
        // 已经展开：不收起，重播一次 72% → 100% 的蓝条生长。
        // 时长按幅度同比缩放，平均速度与首次入场一致。
        m_introActive = false;
        startIndicatorAnimation(0.72, 1.0, kReplayDurationMs);
    }
    else
    {
        setExpanded(true);
        emit expandedChanged(true);
    }

    emit rowClicked();
}

void ExpandableDeviceRow::updateTitle()
{
    if (!m_title)
    {
        return;
    }
    if (m_expanded || m_titleText == m_suffixText)
    {
        m_title->setText(m_titleText);
        return;
    }
    m_title->setText(QStringLiteral("%1 (%2)").arg(m_titleText, m_suffixText));
}

void ExpandableDeviceRow::applyDetailColor()
{
    if (!m_detailText)
    {
        return;
    }
    m_detailText->setStyleSheet(
        QStringLiteral("color:%1;")
            .arg(ElaThemeColor(eTheme->getThemeMode(), BasicTextCategory).name()));
}

void ExpandableDeviceRow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF backgroundRect = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath path;
    path.addRoundedRect(backgroundRect, 4, 4);

    const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
    if (hasFocus())
    {
        painter.setPen(QPen(ElaThemeColor(themeMode, PrimaryNormal), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
    }
    if (m_expanded)
    {
        // 背景跟着蓝条一起淡入；重播时保持满色。
        const qreal progress = qBound<qreal>(0.0, m_indicatorProgress, 1.0);
        QColor selectedColor = ElaThemeColor(themeMode, BasicSelectedAlpha);
        selectedColor.setAlphaF(
            selectedColor.alphaF() * (m_introActive ? 0.35 + 0.65 * progress : 1.0));
        painter.fillPath(path, selectedColor);
    }
    else if (underMouse())
    {
        painter.fillPath(path, ElaThemeColor(themeMode, BasicHoverAlpha));
    }

    if (m_expanded)
    {
        // 首次展开：蓝点从标题行中心生长；重播：围绕整条线中心对称收缩再长回。
        const qreal progress = qBound<qreal>(0.0, m_indicatorProgress, 1.0);
        const qreal finalTop = 9.0;
        const qreal finalBottom = height() - 9.0;
        const qreal center = m_introActive ? (kRowHeight / 2.0) : (height() / 2.0);
        qreal top = center + (finalTop - center) * progress;
        qreal bottom = center + (finalBottom - center) * progress;
        if (bottom - top < 3.0)
        {
            const qreal dotCenter = (top + bottom) / 2.0;
            top = dotCenter - 1.5;
            bottom = dotCenter + 1.5;
        }

        QColor indicatorColor = ElaThemeColor(themeMode, PrimaryNormal);
        indicatorColor.setAlphaF(m_introActive ? 0.35 + 0.65 * progress : 1.0);

        painter.setPen(Qt::NoPen);
        painter.setBrush(indicatorColor);
        painter.drawRoundedRect(QRectF(2, top, 3, bottom - top), 1.5, 1.5);
    }
}

void ExpandableDeviceRow::enterEvent(QEnterEvent* event)
{
    update();
    QWidget::enterEvent(event);
}

void ExpandableDeviceRow::leaveEvent(QEvent* event)
{
    update();
    QWidget::leaveEvent(event);
}

void ExpandableDeviceRow::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        handleHeaderClicked();
    }
    QWidget::mouseReleaseEvent(event);
}

bool ExpandableDeviceRow::eventFilter(QObject* watched, QEvent* event)
{
    // 标题行、详情文字、详情区空白处都算“点这一行”；操作按钮是独立子控件，
    // 没有装这个过滤器，所以点按钮不会误触发展开/重播。
    if (watched == m_header || watched == m_detail || watched == m_detailText)
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton)
            {
                return true;
            }
        }
        else if (event->type() == QEvent::MouseButtonRelease)
        {
            auto* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton)
            {
                handleHeaderClicked();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}
