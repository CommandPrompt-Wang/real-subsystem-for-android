// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef NOTIFY_H
#define NOTIFY_H

#include <QString>

class QWidget;

/**
 * 右下角提示条（Toast）的两个便捷入口。
 *
 * 单独成文件而不是各自写在页面里：`Toast::show()` 要传 Kind、时长、锚点三个参数，
 * 每个页面各抄一遍必然出现"这个页面 3.5 秒、那个页面 2 秒"的不一致。
 * 这里把“什么语义用多久”收在一处。
 *
 * anchor 是**窗口内的任意控件** —— Toast 自己会往上找顶层窗口来定位，
 * 所以传 this（页面）或具体某个按钮都可以，只是用来确定贴在哪个窗口里。
 */

/// 失败提示：红色马卡龙配色，停留 3.5s（要给人看清原因的时间）。
void notifyError(QWidget* anchor, const QString& title, const QString& text);

/// 警告提示：黄色马卡龙配色，停留 4s。
///
/// 用在"出事了，但程序还能往下走"的场合 —— 目前就一种：设备断开。
/// 它不该被红条替代：断开不是本程序的错误，用户需要的是"知道现在不能操作了"，
/// 而不是一条吓人的失败信息。
void notifyWarning(QWidget* anchor, const QString& title, const QString& text);

/// 成功提示：绿色马卡龙配色，停留 2.5s（好消息不必久留）。
void notifySuccess(QWidget* anchor, const QString& title, const QString& text);

#endif // NOTIFY_H
