// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QString>

class ElaDrawerArea;
class ElaText;
class QHBoxLayout;
class QWidget;

namespace DrawerRow {

/// 抽屉里的一行。
struct Row
{
    QWidget* widget{nullptr};     ///< 行本体，已经 addDrawer 到抽屉里
    QHBoxLayout* layout{nullptr}; ///< 右侧留给控件的布局
    ElaText* detail{nullptr};     ///< 灰色说明；没有说明时是空串占位
};

/// 往抽屉里加一行：左标题 + 灰色说明，右侧控件由调用方加进 layout。
///
/// 说明那一行**一律预留**（没有说明就留空）：各行结构一致，标题与说明的基线才对得上，
/// 只有标题的行也不会因为控件更高而被挤歪。
///
/// 一行单独一次 addDrawer()：分割线由 ElaDrawerContainer 在相邻子项之间画，
/// 多行塞进同一个 body 就只剩一整块，行与行之间没有分界。
///
/// 说明文字的颜色是写死的样式表（不跟主题自动变），调用方拿 detail 自己去主题切换时重刷。
Row add(ElaDrawerArea* drawer, const QString& title, const QString& description = QString());

} // namespace DrawerRow
