// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "adbdevicerow.h"
#include <QCoreApplication>

#include "utils.h"

#include "ElaPushButton.h"

#include <QHBoxLayout>

namespace {

QString stateLabel(const QString& state)
{
    if (state.compare(QStringLiteral("device"), Qt::CaseInsensitive) == 0)
    {
        return QCoreApplication::translate("rs4a", "已连接");
    }
    if (state.compare(QStringLiteral("offline"), Qt::CaseInsensitive) == 0)
    {
        return QCoreApplication::translate("rs4a", "离线");
    }
    if (state.compare(QStringLiteral("unauthorized"), Qt::CaseInsensitive) == 0)
    {
        return QCoreApplication::translate("rs4a", "未授权");
    }
    return state.isEmpty() ? QCoreApplication::translate("rs4a", "未知") : state;
}

} // namespace

AdbDeviceRow::AdbDeviceRow(QWidget* parent)
    : ExpandableDeviceRow(parent)
{
    m_action = new ElaPushButton(QCoreApplication::translate("rs4a", "连接"), this);
    m_action->setFixedWidth(88);
    Utils::setBtnHighlightedColor(m_action);
    actionLayout()->addWidget(m_action);

    connect(m_action, &ElaPushButton::clicked, this, [this]() {
        if (m_serial.isEmpty())
        {
            return;
        }
        if (m_disconnectAction)
        {
            emit disconnectRequested(m_serial);
        }
        else
        {
            emit connectRequested(m_serial);
        }
    });
}

void AdbDeviceRow::setDevice(const QString& name, const QString& serial, const QString& address,
                             const QString& state, bool online, bool tcp,
                             bool globalBusy, const QString& busyText)
{
    m_name = name.trimmed().isEmpty() ? serial : name.trimmed();
    m_serial = serial;
    m_state = state;
    m_online = online;
    m_tcp = tcp;
    m_globalBusy = globalBusy;
    m_busyText = busyText;

    setTexts(m_name, address,
             QCoreApplication::translate("rs4a", "%1, 状态: %2").arg(address, stateLabel(m_state)));
    updateAction();
}

void AdbDeviceRow::updateAction()
{
    if (!m_action)
    {
        return;
    }

    QString text;
    QString tooltip;
    bool enabled = false;

    if (!m_busyText.isEmpty())
    {
        text = m_busyText;
        m_disconnectAction = m_online;
    }
    else if (m_online)
    {
        text = QCoreApplication::translate("rs4a", "断开");
        m_disconnectAction = true;
        enabled = m_tcp;
        if (!m_tcp)
        {
            tooltip = QCoreApplication::translate("rs4a", "USB 设备不支持 adb 断开；请直接拔掉数据线");
        }
    }
    else if (m_state.compare(QStringLiteral("offline"), Qt::CaseInsensitive) == 0)
    {
        text = QCoreApplication::translate("rs4a", "连接");
        m_disconnectAction = false;
        enabled = m_tcp;
        if (!m_tcp)
        {
            tooltip = QCoreApplication::translate("rs4a", "USB 设备处于离线状态，请重新插拔");
        }
    }
    else if (m_state.compare(QStringLiteral("unauthorized"), Qt::CaseInsensitive) == 0)
    {
        text = QCoreApplication::translate("rs4a", "连接");
        m_disconnectAction = false;
        tooltip = QCoreApplication::translate("rs4a", "请先在手机上允许 USB 调试授权");
    }
    else
    {
        text = QCoreApplication::translate("rs4a", "连接");
        m_disconnectAction = false;
        tooltip = QCoreApplication::translate("rs4a", "当前设备状态不可连接");
    }

    m_action->setText(text);
    m_action->setEnabled(enabled && !m_globalBusy);
    m_action->setToolTip(tooltip);
}
