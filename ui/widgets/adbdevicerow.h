// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef ADBDEVICEROW_H
#define ADBDEVICEROW_H

#include <QString>

#include "expandabledevicerow.h"

class ElaPushButton;

/**
 * “选择设备”里的一行 adb 设备。
 *
 * 收起/展开、蓝条动画、整行点击由 ExpandableDeviceRow 负责；本类只加一个
 * 连接/断开按钮：
 *   · adb 状态为 device 且是 TCP 序列号 → 断开（adb disconnect）；
 *   · offline 的 TCP 设备 → 连接（adb connect）；
 *   · USB 设备或未授权设备 → 按钮禁用，tooltip 说明原因。
 */
class AdbDeviceRow : public ExpandableDeviceRow
{
    Q_OBJECT

public:
    explicit AdbDeviceRow(QWidget* parent = nullptr);

    void setDevice(const QString& name, const QString& serial, const QString& address, const QString& state,
                   bool online, bool tcp, bool globalBusy, const QString& busyText);

    QString serial() const { return m_serial; }

signals:
    void connectRequested(const QString& serial);
    void disconnectRequested(const QString& serial);

private:
    void updateAction();

    QString m_name;
    QString m_serial;
    QString m_state;
    bool m_online{false};
    bool m_tcp{false};
    bool m_globalBusy{false};
    QString m_busyText;
    bool m_disconnectAction{false};

    ElaPushButton* m_action{nullptr};
};

#endif // ADBDEVICEROW_H
