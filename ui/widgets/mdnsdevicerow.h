// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MDNSDEVICEROW_H
#define MDNSDEVICEROW_H

#include <QString>

#include "expandabledevicerow.h"

class ElaPushButton;

/**
 * “使用无线连接”里的一行 mDNS 设备。
 *
 * 收起/展开、蓝条动画、整行点击都由 ExpandableDeviceRow 负责；本类只加
 * “配对”和“连接 / 断开”按钮并维护它们的可用状态。
 */
class MdnsDeviceRow : public ExpandableDeviceRow
{
    Q_OBJECT

public:
    explicit MdnsDeviceRow(QWidget* parent = nullptr);

    void setDevice(const QString& name, const QString& host, int pairPort, int connectPort);
    void setConnectionState(const QString& connectedSerial, bool globalBusy, bool pairingThisRow,
                            bool connectingThisRow, bool disconnectingThisRow);

signals:
    void pairRequested(const QString& host, int pairPort);
    void connectRequested(const QString& host, int connectPort);
    void disconnectRequested(const QString& serial);

private:
    void updateButtons();

    QString m_name;
    QString m_host;
    int m_pairPort{-1};
    int m_connectPort{-1};
    QString m_connectedSerial;
    bool m_globalBusy{false};
    bool m_pairingThisRow{false};
    bool m_connectingThisRow{false};
    bool m_disconnectingThisRow{false};

    ElaPushButton* m_pairButton{nullptr};
    ElaPushButton* m_connectButton{nullptr};
};

#endif // MDNSDEVICEROW_H
