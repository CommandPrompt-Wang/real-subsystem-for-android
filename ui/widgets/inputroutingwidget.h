// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include "ElaTheme.h"
#include <QCoreApplication>
#include "ui/uistyle.h"
#include "ui/widgets/elateachingtip.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QTimer>
#include <array>
#include <functional>
namespace InputRoutingUi {
inline QStringList inputNames()
{
    return {QCoreApplication::translate("rs4a", "鼠标"),
            QCoreApplication::translate("rs4a", "笔"),
            QCoreApplication::translate("rs4a", "触摸")};
}

inline QString details(int from, int to)
{
    if (from == to) return QCoreApplication::translate("rs4a", "同类型映射。传递输入设备实际报告的能力。");
    if (from == 0 && to == 1)
        return QCoreApplication::translate("rs4a", "缺少真实笔压、倾斜和橡皮擦信息。\n主键按下使用固定压力，副键和滚轮不转为笔输入。");
    if (from == 0 && to == 2)
        return QCoreApplication::translate("rs4a", "鼠标只有一个位置，无法提供真实多指触点。\n按下使用固定压力。悬停、副键和滚轮不作为触摸传递。");
    if (from == 1 && to == 0)
        return QCoreApplication::translate("rs4a", "鼠标输出无法表达笔压、倾斜和橡皮擦语义。\n笔尖按压转换为鼠标主键。");
    if (from == 1 && to == 2)
        return QCoreApplication::translate("rs4a", "保留位置和设备报告的压力。\n触摸输出无法表达笔的倾斜和橡皮擦语义。");
    if (from == 2 && to == 0)
        return QCoreApplication::translate("rs4a", "只转发最先按下的触点，其他触点不控制鼠标。\n独立触点和压力信息无法保留。");
    return QCoreApplication::translate("rs4a", "只转发最先按下的触点及其压力。\n无法补齐真实笔的倾斜、橡皮擦和笔尖身份信息。");
}

class InputRoutingWidget : public QWidget
{
public:
    enum class Policy { SingleTarget, MultiTarget };
    QStringList sourceNames = inputNames(), destinationNames = inputNames();
    QString leftTitle = QCoreApplication::translate("rs4a", "本机输入"), rightTitle = QCoreApplication::translate("rs4a", "端机输出");
    std::array<QString, 3> sourceInfo;
    std::function<QString(int, int)> describe;
    std::function<bool(int, int)> isWarning;
    std::function<void()> onChanged;
    int destinationCount() const { return qMin(3, int(destinationNames.size())); }
    std::array<int, 3> masks() const {
        std::array<int, 3> result{};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (links[i][j]) result[i] |= 1 << j;
        return result;
    }
    void setMasks(std::array<int, 3> masks) {
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j)
            links[i][j] = j < destinationCount() && (masks[i] & (1 << j));
        clearInteraction();
    }
    std::array<int, 3> targets() const
    {
        std::array<int, 3> result{-1, -1, -1};
        for (int from = 0; from < 3; ++from)
            for (int to = 0; to < 3; ++to)
                if (links[from][to]) result[from] = to;
        return result;
    }
    void setTargets(const std::array<int, 3>& targets)
    {
        links = {};
        for (int i = 0; i < 3; ++i)
            if (targets[i] >= 0 && targets[i] < 3) links[i][targets[i]] = true;
        clearInteraction();
    }
    explicit InputRoutingWidget(QWidget* parent = nullptr, Policy policy = Policy::SingleTarget)
        : QWidget(parent), m_policy(policy)
    {
        setMinimumSize(620, 320);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        anchor = new QWidget(this);
        anchor->setAttribute(Qt::WA_TransparentForMouseEvents);
        anchor->setAttribute(Qt::WA_NoSystemBackground);
        anchor->resize(2, 2);
        tip = new ElaTeachingTip(this);
        tip->attachTo(anchor);
        hoverTimer.setSingleShot(true);
        hoverTimer.setInterval(350);
        connect(&hoverTimer, &QTimer::timeout, this, [this] {
            if (hovered < 0 || selected >= 0) return;
            showDetails(hovered, pointer, false);
        });
        reset();
    }

    void reset()
    {
        links = {};
        for (int i = 0; i < destinationCount(); ++i) links[i][i] = true;
        clearInteraction();
        if (onChanged) onChanged();
    }

    void clear()
    {
        links = {};
        clearInteraction();
        if (onChanged) onChanged();
    }

    int count() const
    {
        int n = 0;
        for (const auto& row : links) for (bool on : row) n += on;
        return n;
    }

    QPointF port(int index) const
    {
        const qreal offset = index < 3 ? 0.0 : (3 - destinationCount()) * 42.0;
        return {index < 3 ? 156.0 : width() - 156.0, 100.0 + offset + (index % 3) * 84.0};
    }

    bool connected(int from, int to) const { return links[from][to]; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
        const QColor text = dark ? QColor("#eeeeee") : QColor("#202020");
        const QColor secondary = dark ? QColor("#b8bbc3") : QColor("#666970");
        const QColor normal("#1776cc"), warning("#c58a00");
        const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
        painter.setPen(dark ? QColor("#44464d") : QColor("#dedfe4"));
        painter.setBrush(dark ? QColor("#25262c") : QColor("#fcfcfd"));
        painter.drawRoundedRect(card, 8, 8);
        QFont heading = font();
        heading.setPixelSize(UiStyle::FontItemTitle);
        heading.setWeight(QFont::DemiBold);
        painter.setFont(heading);
        painter.setPen(text);
        painter.drawText(QRectF(24, 22, 180, 28), Qt::AlignLeft, leftTitle);
        painter.drawText(QRectF(width() - 204, 22, 180, 28), Qt::AlignRight, rightTitle);
        for (int from = 0; from < 3; ++from) {
            for (int to = 0; to < destinationCount(); ++to) {
                if (!links[from][to]) continue;
                const bool warn = isWarning ? isWarning(from, to) : from != to;
                QPen pen(warn ? warning : normal, hovered == from * 3 + to ? 5 : 3);
                // 虚线和颜色共同标记能力缺失。
                if (warn) pen.setStyle(Qt::DashLine);
                painter.setPen(pen);
                painter.setBrush(Qt::NoBrush);
                painter.drawPath(path(from, to));
            }
        }
        if (selected >= 0) {
            painter.setPen(QPen(normal, 2, Qt::DashLine));
            painter.drawLine(port(selected), pointer);
        }
        for (int i = 0; i < 3 + destinationCount(); ++i) {
            const QPointF center = port(i);
            bool on = false;
            for (int j = 0; j < 3; ++j) on |= i < 3 ? links[i][j] : links[j][i - 3];
            painter.setPen(text);
            const QRectF label = i < 3 ? QRectF(24, center.y() - 18, 106, 36)
                : QRectF(center.x() + 26, center.y() - 18, 106, 36);
            painter.drawText(label, Qt::AlignVCenter | (i < 3 ? Qt::AlignRight : Qt::AlignLeft),
                             i < 3 ? sourceNames[i] : destinationNames[i - 3]);
            if (i < 3 && !sourceInfo[i].isEmpty()) {
                painter.setBrush(Qt::NoBrush);
                painter.drawEllipse(QPointF(76, center.y()), 8, 8);
                painter.drawText(QRectF(68, center.y() - 8, 16, 16), Qt::AlignCenter, QStringLiteral("i"));
            }
            painter.setPen(QPen(selected == i ? warning : on ? normal : secondary, 2));
            painter.setBrush(on ? normal : dark ? QColor("#25262c") : QColor("#fcfcfd"));
            painter.drawEllipse(center, 9, 9);
            if (on) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(Qt::white);
                painter.drawEllipse(center, 3, 3);
            }
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        setFocus();
        hideTip();
        if (event->button() == Qt::RightButton) {
            if (selected >= 0) selected = -1;
            else if (const int edge = edgeAt(event->position()); edge >= 0) {
                links[edge / 3][edge % 3] = false;
                if (onChanged) onChanged();
            }
            update();
            return;
        }
        if (event->button() != Qt::LeftButton) return;
        for (int i = 0; i < 3; ++i) {
            if (!sourceInfo[i].isEmpty() && (event->position() - QPointF(76, port(i).y())).manhattanLength() < 18) {
                selected = -1; hovered = -1; pressedEdge = -1; pinned = true;
                anchor->move(event->position().toPoint());
                tip->setTitle(sourceNames[i]); tip->setSubtitle(sourceInfo[i]);
                if (!tip->isVisible()) tip->toggleTip();
                return;
            }
        }
        const int hit = portAt(event->position());
        press = event->position();
        pointer = press;
        dragged = false;
        pressedEdge = -1;
        if (hit >= 0) {
            if (selected >= 0 && (selected < 3) != (hit < 3)) {
                toggle(selected, hit);
                selected = -1;
            } else selected = selected == hit ? -1 : hit;
        } else {
            selected = -1;
            pressedEdge = edgeAt(press);
        }
        update();
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        pointer = event->position();
        if (event->buttons() & Qt::LeftButton)
            dragged |= (pointer - press).manhattanLength() > QApplication::startDragDistance();
        if (pressedEdge >= 0 || pinned) return;
        if (selected >= 0) {
            update();
            return;
        }
        const int hit = edgeAt(pointer);
        if (hit != hovered) {
            hideTip();
            hovered = hit;
            if (hit >= 0) {
                anchor->move(pointer.toPoint());
                hoverTimer.start();
            }
            setCursor(hit >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && pressedEdge >= 0) {
            const int edge = pressedEdge;
            pressedEdge = -1;
            if (!dragged && edgeAt(event->position()) == edge) {
                hovered = edge;
                showDetails(edge, event->position(), true);
                update();
            }
            return;
        }
        if (selected >= 0 && dragged && event->button() == Qt::LeftButton) {
            const int hit = portAt(event->position());
            if (hit >= 0 && (selected < 3) != (hit < 3)) toggle(selected, hit);
            selected = -1;
            dragged = false;
            update();
        }
    }

    void leaveEvent(QEvent*) override
    {
        if (pinned) return;
        hideTip();
        hovered = -1;
        update();
    }
    void hideEvent(QHideEvent*) override { clearInteraction(); }
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape) clearInteraction();
        else if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) && hovered >= 0) {
            links[hovered / 3][hovered % 3] = false;
            if (onChanged) onChanged();
            clearInteraction();
        } else QWidget::keyPressEvent(event);
    }

private:
    QPainterPath path(int from, int to) const
    {
        const QPointF left = port(from), right = port(to + 3);
        const qreal reach = (right.x() - left.x()) * 0.46;
        QPainterPath curve(left);
        curve.cubicTo(left + QPointF(reach, 0), right - QPointF(reach, 0), right);
        return curve;
    }
    int portAt(QPointF pos) const
    {
        for (int i = 0; i < 3 + destinationCount(); ++i)
            if ((port(i) - pos).manhattanLength() < 25) return i;
        return -1;
    }
    int edgeAt(QPointF pos) const
    {
        QPainterPathStroker stroke;
        stroke.setWidth(24);
        for (int from = 0; from < 3; ++from)
            for (int to = 0; to < destinationCount(); ++to)
                if (links[from][to] && stroke.createStroke(path(from, to)).contains(pos)) return from * 3 + to;
        return -1;
    }
    void toggle(int a, int b)
    {
        const int from = a < 3 ? a : b, to = (a < 3 ? b : a) - 3;
        const bool wasConnected = links[from][to];
        if (m_policy == Policy::SingleTarget) links[from] = {};
        links[from][to] = !wasConnected;
        if (onChanged) onChanged();
    }
    void hideTip()
    {
        pinned = false;
        hoverTimer.stop();
        if (tip->isVisible()) tip->toggleTip();
    }
    void showDetails(int edge, QPointF position, bool pin)
    {
        hoverTimer.stop();
        pinned = pin;
        anchor->move(position.toPoint());
        tip->setTitle(sourceNames[edge / 3] + QStringLiteral(" → ") + destinationNames[edge % 3]);
        tip->setSubtitle(describe ? describe(edge / 3, edge % 3) : details(edge / 3, edge % 3));
        if (tip->isVisible()) tip->relayout();
        else tip->toggleTip();
    }
    void clearInteraction()
    {
        hideTip();
        selected = hovered = -1;
        pressedEdge = -1;
        dragged = false;
        update();
    }
    std::array<std::array<bool, 3>, 3> links{};
    const Policy m_policy;
    QWidget* anchor;
    ElaTeachingTip* tip;
    QTimer hoverTimer;
    int selected = -1, hovered = -1;
    int pressedEdge = -1;
    bool dragged = false, pinned = false;
    QPointF press, pointer;
};
}
