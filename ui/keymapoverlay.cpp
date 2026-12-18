// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "keymapoverlay.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPolygonF>
#include <QSizeF>
#include <QtMath>

namespace {

double visualRadius(const KeymapControl& control, double frameHeight)
{
    switch (control.type)
    {
    case KeymapControl::Type::Tap:
        return qMax(10.0, control.radius * frameHeight);
    case KeymapControl::Type::Swipe:
        return qMax(10.0, frameHeight * 0.04);
    case KeymapControl::Type::Joystick:
        return qMax(14.0, control.radius * frameHeight);
    case KeymapControl::Type::Look:
        return qMax(14.0, control.radius * frameHeight);
    }
    return 12.0;
}

void drawBadge(QPainter& painter, const QPointF& center, const QString& text)
{
    if (text.isEmpty())
    {
        return;
    }
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(12);
    painter.save();
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    QRectF box = metrics.boundingRect(text).adjusted(-7.0, -3.0, 7.0, 3.0);
    box.moveCenter(center);
    painter.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
    painter.setBrush(QColor(0, 0, 0, 185));
    painter.drawRoundedRect(box, 5.0, 5.0);
    painter.setPen(QColor(255, 255, 255, 240));
    painter.drawText(box, Qt::AlignCenter, text);
    painter.restore();
}

} // namespace

KeymapOverlay::KeymapOverlay(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("KeymapOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::NoFocus);
}

void KeymapOverlay::setProfile(const KeymapProfile& profile)
{
    m_profile = profile;
    update();
}

void KeymapOverlay::setFrameSize(const QSize& frameSize)
{
    if (m_frameSize == frameSize)
    {
        return;
    }
    m_frameSize = frameSize;
    update();
}

QRectF KeymapOverlay::contentRect() const
{
    if (m_frameSize.isEmpty() || width() <= 0 || height() <= 0)
    {
        return {};
    }
    QSizeF scaled(m_frameSize);
    scaled.scale(QSizeF(size()), Qt::KeepAspectRatio);
    QRectF target(QPointF(0.0, 0.0), scaled);
    target.moveCenter(QRectF(rect()).center());
    return target;
}

void KeymapOverlay::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (m_profile.controls.isEmpty() || !m_profile.enabled || !m_profile.hints
        || m_frameSize.isEmpty())
    {
        return;
    }
    const QRectF frame = contentRect();
    if (frame.isEmpty() || frame.width() <= 0.0 || frame.height() <= 0.0)
    {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    const double frameHeight = frame.height();
    const QColor accent(0, 165, 255);
    const QColor fill(0, 0, 0, 55);

    for (const KeymapControl& control : m_profile.controls)
    {
        if (!control.showHint || control.opacity <= 0.001)
        {
            continue;
        }
        painter.save();
        painter.setOpacity(qBound(0.01, control.opacity, 1.0));
        const QPointF center(frame.left() + control.x * frame.width(),
                             frame.top() + control.y * frame.height());
        const double radius = visualRadius(control, frameHeight);
        QPen border(accent, 2.0);
        border.setJoinStyle(Qt::RoundJoin);

        switch (control.type)
        {
        case KeymapControl::Type::Tap:
            painter.setPen(border);
            painter.setBrush(fill);
            painter.drawEllipse(center, radius, radius);
            drawBadge(painter, center, control.keySummary());
            break;
        case KeymapControl::Type::Swipe:
        {
            const QPointF end(frame.left() + control.toX * frame.width(),
                              frame.top() + control.toY * frame.height());
            painter.setPen(QPen(accent, 2.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawLine(center, end);
            const double angle = qAtan2(end.y() - center.y(), end.x() - center.x());
            const double head = qMax(8.0, radius * 0.55);
            const QPointF left = end - QPointF(qCos(angle - 0.5) * head, qSin(angle - 0.5) * head);
            const QPointF right = end - QPointF(qCos(angle + 0.5) * head, qSin(angle + 0.5) * head);
            painter.setBrush(accent);
            painter.setPen(Qt::NoPen);
            painter.drawPolygon(QPolygonF({end, left, right}));
            painter.setPen(border);
            painter.setBrush(fill);
            painter.drawEllipse(center, radius, radius);
            painter.drawEllipse(end, qMax(5.0, radius * 0.38), qMax(5.0, radius * 0.38));
            const QPointF mid((center.x() + end.x()) / 2.0,
                              (center.y() + end.y()) / 2.0 - radius - 12.0);
            drawBadge(painter, mid, control.keySummary());
            break;
        }
        case KeymapControl::Type::Joystick:
        {
            painter.setPen(border);
            painter.setBrush(fill);
            painter.drawEllipse(center, radius, radius);
            painter.setPen(QPen(accent, 1.5));
            painter.setBrush(fill);
            const double startRadius = qMax(3.0, radius * kJoystickStartFraction);
            painter.drawEllipse(center, startRadius, startRadius);
            drawBadge(painter, QPointF(center.x(), center.y() + radius + 13.0), control.keySummary());
            break;
        }
        case KeymapControl::Type::Look:
            painter.setPen(QPen(accent, 2.0, Qt::DashLine));
            painter.setBrush(fill);
            painter.drawEllipse(center, radius, radius);
            painter.setPen(QPen(accent, 1.5));
            painter.drawLine(QPointF(center.x() - radius * 0.55, center.y()),
                             QPointF(center.x() + radius * 0.55, center.y()));
            painter.drawLine(QPointF(center.x(), center.y() - radius * 0.55),
                             QPointF(center.x(), center.y() + radius * 0.55));
            drawBadge(painter, center, control.keySummary());
            break;
        }
        painter.restore();
    }
}
