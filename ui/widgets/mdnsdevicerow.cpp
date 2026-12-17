// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mdnsdevicerow.h"
#include <QCoreApplication>

#include "utils.h"

#include "ElaPushButton.h"

#include <QHBoxLayout>

namespace {

QString portText(int port)
{
    return port > 0 ? QString::number(port) : QStringLiteral("—");
}

} // namespace

MdnsDeviceRow::MdnsDeviceRow(QWidget* parent)
    : ExpandableDeviceRow(parent)
{
    m_pairButton = new ElaPushButton(QCoreApplication::translate("rs4a", "配对"), this);
    m_pairButton->setFixedWidth(88);
    actionLayout()->addWidget(m_pairButton);

    m_connectButton = new ElaPushButton(QCoreApplication::translate("rs4a", "连接"), this);
    m_connectButton->setFixedWidth(88);
    Utils::setBtnHighlightedColor(m_connectButton);
    actionLayout()->addWidget(m_connectButton);

    connect(m_pairButton, &ElaPushButton::clicked, this, [this]() {
        if (m_pairPort > 0)
        {
            emit pairRequested(m_host, m_pairPort);
        }
    });
    connect(m_connectButton, &ElaPushButton::clicked, this, [this]() {
        if (!m_connectedSerial.isEmpty())
        {
            emit disconnectRequested(m_connectedSerial);
        }
        else if (m_connectPort > 0)
        {
            emit connectRequested(m_host, m_connectPort);
        }
    });

    updateButtons();
}

void MdnsDeviceRow::setDevice(const QString& name, const QString& host, int pairPort,
                              int connectPort)
{
    m_name = name.trimmed().isEmpty() ? host : name.trimmed();
    m_host = host;
    m_pairPort = pairPort;
    m_connectPort = connectPort;

    setTexts(m_name, m_host,
             QCoreApplication::translate("rs4a", "%1, 配对: %2, 连接: %3")
                 .arg(m_host, portText(m_pairPort), portText(m_connectPort)));
    updateButtons();
}

void MdnsDeviceRow::setConnectionState(const QString& connectedSerial, bool globalBusy,
                                       bool pairingThisRow, bool connectingThisRow,
                                       bool disconnectingThisRow)
{
    m_connectedSerial = connectedSerial;
    m_globalBusy = globalBusy;
    m_pairingThisRow = pairingThisRow;
    m_connectingThisRow = connectingThisRow;
    m_disconnectingThisRow = disconnectingThisRow;
    updateButtons();
}

void MdnsDeviceRow::updateButtons()
{
    if (!m_pairButton || !m_connectButton)
    {
        return;
    }

    m_pairButton->setText(m_pairingThisRow ? QCoreApplication::translate("rs4a", "配对中…")
                                           : QCoreApplication::translate("rs4a", "配对"));
    const bool connected = !m_connectedSerial.isEmpty();
    m_pairButton->setEnabled(m_pairPort > 0 && !connected && !m_globalBusy);

    QString action = connected ? QCoreApplication::translate("rs4a", "断开") : QCoreApplication::translate("rs4a", "连接");
    if (m_disconnectingThisRow)
    {
        action = QCoreApplication::translate("rs4a", "断开中…");
    }
    else if (m_connectingThisRow)
    {
        action = QCoreApplication::translate("rs4a", "连接中…");
    }
    m_connectButton->setText(action);
    m_connectButton->setEnabled(m_connectPort > 0 && !m_globalBusy);
}
