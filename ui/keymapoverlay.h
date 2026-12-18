// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef KEYMAPOVERLAY_H
#define KEYMAPOVERLAY_H

#include <QSize>
#include <QWidget>

#include "keymapprofile.h"

/// 投屏画面之上的透明按键提示叠加层。
/// 不接收鼠标/触控事件，只按配置绘制控件轮廓与按键提示。
class KeymapOverlay : public QWidget
{
    Q_OBJECT

public:
    explicit KeymapOverlay(QWidget* parent = nullptr);

    void setProfile(const KeymapProfile& profile);
    const KeymapProfile& profile() const { return m_profile; }
    void setFrameSize(const QSize& frameSize);
    QSize frameSize() const { return m_frameSize; }

    /// 设备画面在本控件内的等比显示区域（与投屏视图的 letterbox 对齐）。
    QRectF contentRect() const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    KeymapProfile m_profile;
    QSize m_frameSize;
};

#endif // KEYMAPOVERLAY_H
