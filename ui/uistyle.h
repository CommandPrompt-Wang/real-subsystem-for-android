// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef UISTYLE_H
#define UISTYLE_H

#include <QColor>
#include <QFont>
#include <QString>
#include <QWidget>

#include "ElaTheme.h"

/**
 * 全程序 UI 的字号与间距常量。
 *
 * 之前字号（18/15/13/12）和边距（9/12/4/8…）散在各页的 ElaText 构造和
 * setContentsMargins 里，改一处就漏一处 —— 比如“视频码率上限”那张卡就是因为
 * 外层和内层各写了一套边距，左边双倍缩进、右边贴边，和别的卡对不齐。
 *
 * 这里只放**跨页面通用**的数值；页面特有的尺寸（图标像素、Toast 宽度等）
 * 仍留在各自文件里。
 *
 * 字号单位是像素（与 ElaText 的 pixelSize 一致）。
 */
namespace UiStyle {

// ---- 字号（对齐 Windows 11 / WinUI 3 type ramp）----------------------------
//   Caption       12/16
//   Body          14/20
//   Body Strong   14/20 semibold
//   Subtitle      20/28 semibold
//   Title         28/36 semibold
// 本工程的“页面大标题”按 Title 处理；“分组标题”按 Body Strong 处理，
// 由调用方额外调用 ApplySemibold()。对话框标题用 Subtitle，避免 28 太大。
inline constexpr int FontPageTitle = 24;    // 面包屑页面标题（28 → 24 试一下）
inline constexpr int FontDialogTitle = 20;  // Subtitle 20/28
inline constexpr int FontSectionTitle = 14; // Body Strong 14/20（配合 ApplySemibold）
inline constexpr int FontItemTitle = 14;    // Body 14/20
inline constexpr int FontDescription = 12;  // Caption 12/16

// ---- 间距（4 epx 网格）---------------------------------------------------
inline constexpr int CardMargin = 12;       // 卡片、抽屉内容四周的边距
inline constexpr int PageMargin = 24;       // 页面内容与窗口边缘
inline constexpr int CardSpacing = 12;      // 卡片之间的纵向间距
inline constexpr int TitleDescSpacing = 4;  // 条目标题与下一行说明之间
inline constexpr int ListRowMarginV = 8;    // 列表行上下的内边距
inline constexpr int DrawerRowSpacing = 8;  // 抽屉内各行之间
inline constexpr int DrawerRowMarginV = 4;  // 抽屉内每行上下的内边距

/// 把控件字体调成 Semibold（WinUI 3 的 Body Strong / 标题强调用）。
inline void ApplySemibold(QWidget* widget)
{
    if (!widget)
    {
        return;
    }
    QFont font = widget->font();
    font.setWeight(QFont::DemiBold);
    widget->setFont(font);
}

// ---- 颜色 ---------------------------------------------------------------
/// 次要文字（条目说明、包名）的颜色。
///
/// 和投屏页“包名”用的是同一档（BasicTextCategory），这样“标题 + 灰色说明”
/// 的结构在各页一致。ElaText 的 paintEvent 会按主题重置 palette，所以这里
/// 走 setStyleSheet（QLabel 的样式颜色不会被它覆盖）。
inline QColor DetailTextColor()
{
    return ElaThemeColor(eTheme->getThemeMode(), BasicTextCategory);
}

inline void ApplyDetailTextColor(QWidget* widget)
{
    widget->setStyleSheet(QStringLiteral("color:%1;").arg(DetailTextColor().name()));
}

} // namespace UiStyle

#endif // UISTYLE_H
