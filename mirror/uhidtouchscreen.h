// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef UHIDTOUCHSCREEN_H
#define UHIDTOUCHSCREEN_H

#include <QByteArray>
#include <QHash>
#include <QPoint>
#include <QSize>

/// 把按键映射器输出的多点触摸事件编码成 HID 触摸屏输入报告。
/// 设备报告固定包含 10 个触点槽位；坐标按当前帧尺寸缩放到 0..32767。
class UhidTouchscreen
{
public:
    static constexpr int kMaxContacts = 10;
    static constexpr int kReportSize = 1 + kMaxContacts * 6;

    UhidTouchscreen();

    /// Android 显示相对设备自然方向（UhidManager 上报的原始坐标轴方向）的旋转，0/90/180/270 的序号 0..3。
    /// UHID 触摸屏的原始轴不会被系统按窗口坐标解释：系统先把原始坐标映射到自然方向，再按当前显示旋转交付给应用。
    void setDisplayRotation(int rotation);
    int displayRotation() const { return m_displayRotation; }

    /// 处理一次输入事件（action：0=DOWN，1=UP，2=MOVE）。
    /// 成功生成报告时返回完整输入报告；无可用触点或未知指针返回空。
    QByteArray update(quint8 action, quint64 pointerId, const QPoint& position,
                      const QSize& frameSize);
    /// 抬起全部触点并清空指针映射；仍有活动触点时返回一帧全抬起的报告。
    QByteArray releaseAll();
    bool hasActiveContacts() const;

private:
    struct Contact
    {
        bool active = false;
        quint16 x = 0;
        quint16 y = 0;
    };

    int allocateSlot() const;
    void setScaledPosition(int slot, const QPoint& position, const QSize& frameSize);
    QByteArray buildReport() const;

    Contact m_contacts[kMaxContacts];
    QHash<quint64, int> m_pointerSlots;
    int m_displayRotation = 0;
};

#endif // UHIDTOUCHSCREEN_H
