// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef PAIRINGDIALOG_H
#define PAIRINGDIALOG_H

#include <QString>

class QWidget;

/**
 * 行内“配对”用的模态弹窗：让用户输入手机上的 6 位配对码。
 *
 * 不负责执行 adb pair —— 只收集并校验输入，调用方拿到 code 后走
 * HomePage::startPairing()。这样手动抽屉和 mDNS 行可以共用同一套配对流程。
 */
bool askWirelessPairingCode(QWidget* parent,
                            const QString& deviceName,
                            const QString& endpoint,
                            QString* code);

#endif // PAIRINGDIALOG_H
