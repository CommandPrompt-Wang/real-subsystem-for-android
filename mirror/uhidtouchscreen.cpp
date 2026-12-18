// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "uhidtouchscreen.h"

#include <QtGlobal>

namespace {

constexpr quint8 kActionDown = 0;
constexpr quint8 kActionUp = 1;
constexpr quint8 kActionMove = 2;
constexpr int kAxisMax = 32767;

} // namespace

UhidTouchscreen::UhidTouchscreen() = default;

void UhidTouchscreen::setDisplayRotation(int rotation)
{
    rotation %= 4;
    if (rotation < 0)
    {
        rotation += 4;
    }
    m_displayRotation = rotation;
}

int UhidTouchscreen::allocateSlot() const
{
    for (int slot = 0; slot < kMaxContacts; ++slot)
    {
        if (!m_contacts[slot].active)
        {
            return slot;
        }
    }
    return -1;
}

void UhidTouchscreen::setScaledPosition(int slot, const QPoint& position,
                                        const QSize& frameSize)
{
    const int width = qMax(1, frameSize.width());
    const int height = qMax(1, frameSize.height());
    const int x = qBound(0, position.x(), width - 1);
    const int y = qBound(0, position.y(), height - 1);
    const int spanX = width - 1;
    const int spanY = height - 1;
    const auto scale = [](int value, int span) -> quint16 {
        if (span <= 0)
        {
            return 0;
        }
        return quint16((qint64(value) * kAxisMax + span / 2) / span);
    };
    // 输入坐标是当前逻辑画面方向，UHID 原始轴是设备自然方向；按显示旋转取逆变换。
    switch (m_displayRotation)
    {
    case 1: // ROTATION_90：原始 X = 1 - 逻辑 Y，原始 Y = 逻辑 X
        m_contacts[slot].x = scale(spanY - y, spanY);
        m_contacts[slot].y = scale(x, spanX);
        break;
    case 2: // ROTATION_180：原始 X/Y 均反向
        m_contacts[slot].x = scale(spanX - x, spanX);
        m_contacts[slot].y = scale(spanY - y, spanY);
        break;
    case 3: // ROTATION_270：原始 X = 逻辑 Y，原始 Y = 1 - 逻辑 X
        m_contacts[slot].x = scale(y, spanY);
        m_contacts[slot].y = scale(spanX - x, spanX);
        break;
    default:
        m_contacts[slot].x = scale(x, spanX);
        m_contacts[slot].y = scale(y, spanY);
        break;
    }
}

QByteArray UhidTouchscreen::buildReport() const
{
    QByteArray report(kReportSize, Qt::Uninitialized);
    // 报告固定携带 10 个触点记录（未按下的 tip=0），所以 Contact Count 始终为 10。
    report[0] = char(kMaxContacts);
    for (int slot = 0; slot < kMaxContacts; ++slot)
    {
        const int offset = 1 + slot * 6;
        const Contact& contact = m_contacts[slot];
        report[offset] = char(contact.active ? 0x01 : 0x00);
        // 抬起时也必须保留原 Contact Identifier，hid-multitouch 才能按同一个 ID 释放对应槽位。
        report[offset + 1] = char(slot);
        report[offset + 2] = char(contact.x & 0xff);
        report[offset + 3] = char((contact.x >> 8) & 0xff);
        report[offset + 4] = char(contact.y & 0xff);
        report[offset + 5] = char((contact.y >> 8) & 0xff);
    }
    return report;
}

QByteArray UhidTouchscreen::update(quint8 action, quint64 pointerId,
                                  const QPoint& position, const QSize& frameSize)
{
    if (frameSize.isEmpty())
    {
        return QByteArray();
    }
    const auto it = m_pointerSlots.constFind(pointerId);
    if (action == kActionUp)
    {
        if (it == m_pointerSlots.constEnd())
        {
            return QByteArray();
        }
        const int slot = it.value();
        m_pointerSlots.erase(it);
        m_contacts[slot].active = false;
        return buildReport();
    }
    if (action != kActionDown && action != kActionMove)
    {
        return QByteArray();
    }
    int slot = -1;
    if (it != m_pointerSlots.constEnd())
    {
        slot = it.value();
    }
    else
    {
        if (action == kActionMove)
        {
            return QByteArray();
        }
        slot = allocateSlot();
        if (slot < 0)
        {
            return QByteArray();
        }
        m_pointerSlots.insert(pointerId, slot);
        m_contacts[slot].active = true;
    }
    setScaledPosition(slot, position, frameSize);
    return buildReport();
}

QByteArray UhidTouchscreen::releaseAll()
{
    if (m_pointerSlots.isEmpty())
    {
        return QByteArray();
    }
    m_pointerSlots.clear();
    for (Contact& contact : m_contacts)
    {
        contact.active = false;
    }
    return buildReport();
}

bool UhidTouchscreen::hasActiveContacts() const
{
    return !m_pointerSlots.isEmpty();
}
