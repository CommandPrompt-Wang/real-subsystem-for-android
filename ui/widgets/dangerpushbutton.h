// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include "ElaPushButton.h"

/**
 * 危险操作按钮（红系，例如“强制清理残留卷”“全部清除”“杀死所有 adb 服务”）。
 *
 * 基色与禁用态都集中在这里，调用方不用再自己设色、也不用自己连主题切换：
 * - 正常态：浅色 #C42B1C / 深色 #FF99A4（文字色由 Utils::setBtnCustomColor 选）；
 * - 禁用态按 WinUI 3 强调色按钮的令牌：
 *   底 AccentFillColorDisabled（浅 #37000000 / 深 #28FFFFFF），
 *   字 TextOnAccentFillColorDisabled（浅 #FFFFFF / 深 #87FFFFFF）。
 *
 * ElaPushButton 的禁用态固定是灰底灰字，所以这里自己画禁用外观。
 */
class DangerPushButton final : public ElaPushButton
{
public:
    explicit DangerPushButton(QWidget* parent = nullptr);
    DangerPushButton(const QString& text, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void applyThemeColors();
};
