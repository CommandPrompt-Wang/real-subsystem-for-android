// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "dangerpushbutton.h"

#include "utils.h"

#include "ElaTheme.h"

#include <QPainter>

DangerPushButton::DangerPushButton(QWidget* parent)
    : ElaPushButton(parent)
{
    applyThemeColors();
    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode) { applyThemeColors(); });
}

DangerPushButton::DangerPushButton(const QString& text, QWidget* parent)
    : DangerPushButton(parent)
{
    setText(text);
}

void DangerPushButton::applyThemeColors()
{
    Utils::setBtnCustomColor(this, eTheme->getThemeMode() == ElaThemeType::Dark
        ? QColor(0xFF, 0x99, 0xA4) : QColor(0xC4, 0x2B, 0x1C));
}

void DangerPushButton::paintEvent(QPaintEvent* event)
{
    if (isEnabled()) {
        ElaPushButton::paintEvent(event);
        return;
    }
    const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
    const QColor background = dark ? QColor(0xFF, 0xFF, 0xFF, 0x28)
                                   : QColor(0x00, 0x00, 0x00, 0x37);
    const QColor textColor = dark ? QColor(0xFF, 0xFF, 0xFF, 0x87) : QColor(0xFF, 0xFF, 0xFF);
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    constexpr int shadow = 3; // 与 ElaPushButton 的 shadowBorderWidth 一致
    const QRect foreground(shadow, shadow, width() - 2 * shadow, height() - 2 * shadow);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(foreground, getBorderRadius(), getBorderRadius());
    painter.setPen(textColor);
    painter.drawText(foreground, Qt::AlignCenter, text());
}
