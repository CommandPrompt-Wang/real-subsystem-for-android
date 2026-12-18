// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef KEYMAPMAPPER_H
#define KEYMAPMAPPER_H

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QSize>
#include <QString>
#include <QTimer>

#include "keymapprofile.h"

/// 把配置中的键位控件翻译成 Android 多点触摸事件。
/// 纯逻辑对象：不依赖窗口、连接或设备；触摸输出通过 touch() 信号交付。
class KeymapMapper : public QObject
{
    Q_OBJECT

public:
    explicit KeymapMapper(QObject* parent = nullptr);

    void setProfile(const KeymapProfile& profile);
    const KeymapProfile& profile() const { return m_profile; }
    bool isActive() const { return m_profile.enabled; }
    bool isPaused() const { return m_paused; }
    /// 编辑文本框或组字时暂停：先释放所有映射触点，暂停期间键鼠全部透传；
    /// 退出暂停后，暂停期间仍按住的映射键要等松开才重新生效。
    void setPaused(bool paused);

    /// 处理一次键盘按下/松开；返回 true 表示该键已被映射消费，不应再转发给 Android。
    bool handleKey(bool down, int qtKey, Qt::KeyboardModifiers modifiers,
                   const QSize& frameSize);
    /// 处理一次鼠标按键按下/松开；映射了对应按钮（LButton/RButton/XButton1 等）时消费。
    bool handleMouseButton(bool down, Qt::MouseButton button,
                           Qt::KeyboardModifiers modifiers, const QSize& frameSize);
    /// 处理一次滚轮；映射了 WheelUp/Down/Left/Right 时消费并触发一次脉冲。
    bool handleMouseWheel(float hScroll, float vScroll,
                          Qt::KeyboardModifiers modifiers, const QSize& frameSize);
    /// 处理一次鼠标移动（坐标已经是有效画面内的设备像素）；返回 true 表示已用于视角拖动，不再作为普通鼠标转发。
    bool handleMouseMove(const QPointF& framePosition, const QSize& frameSize);
    /// 抬起所有映射触点并清空按键状态（失焦、切后台、销毁会话、配置重载时调用）。
    void releaseAll();

    /// 每个控件使用独立的虚拟指针 ID，与真实鼠标/触控的 ID 命名空间隔离。
    static quint64 pointerIdForControl(int index);

signals:
    void touch(quint8 action, quint64 pointerId, const QPoint& position,
               const QSize& frameSize, quint16 pressure);

private:
    struct TouchRecord
    {
        bool active = false;
        QPointF position;
        QSize frameSize;
    };

    struct SwipeState
    {
        QPointF start;
        QPointF end;
        QSize frameSize;
        qint64 startMs = 0;
        int durationMs = 1;
    };

    QPointF normalizedToPixel(double nx, double ny, const QSize& frameSize) const;
    void sendTouch(int controlIndex, quint8 action, const QPointF& pixelPosition,
                   const QSize& frameSize);
    void releaseTouch(int controlIndex, const QPointF& fallbackPosition = QPointF(),
                      const QSize& fallbackFrame = QSize());
    void startTap(int controlIndex, const QSize& frameSize);
    void startSwipe(int controlIndex, const QSize& frameSize);
    void updateJoystick(int controlIndex, const QSize& frameSize);
    bool isLookActive(int controlIndex, const QPointF& framePosition,
                      const QSize& frameSize) const;
    void stopLook();
    void startLook(int controlIndex, const QSize& frameSize);
    bool joystickKeyHeld(const KeymapControl& control, int direction) const;
    bool hasBoundKey(const QString& pressed) const;
    bool handleButtonLike(bool down, const QString& pressed, unsigned heldModifiers,
                          const QSize& frameSize, bool chorded);
    bool isControlTriggered(int index) const;
    void ensureTimer();
    void tick();
    void releaseAllTouches(bool clearKeys);

    KeymapProfile m_profile;
    bool m_paused = false;
    QSet<QString> m_pressedKeys;
    QSet<QString> m_consumedKeys;
    QSet<QString> m_waitReleaseKeys;
    QHash<int, QString> m_keyDownNames;
    QHash<int, QString> m_mouseDownNames;
    QHash<QString, QList<int>> m_triggered;
    QHash<int, TouchRecord> m_touches;
    QHash<int, SwipeState> m_swipes;
    QHash<int, qint64> m_timedTaps;

    int m_lookControl = -1;
    QPointF m_lookOffset;
    QPointF m_lastMousePosition;
    QSize m_lookFrameSize;
    bool m_hasLastMouse = false;

    QTimer* m_timer = nullptr;
    QElapsedTimer m_clock;
};

#endif // KEYMAPMAPPER_H
