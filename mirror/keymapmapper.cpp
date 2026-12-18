// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "keymapmapper.h"

#include <QLineF>
#include <QtMath>

#include <cmath>

namespace {

constexpr quint64 kMappedPointerBase = 0x52534B4D00000000ULL;
constexpr quint64 kLookWheelPointerFlag = 1ULL << 31;
constexpr int kLookWheelZoomSlot0 = -101;
constexpr int kLookWheelZoomSlot1 = -102;
constexpr double kLookWheelZoomNear = 0.18;
constexpr double kLookWheelZoomFar = 0.62;
constexpr double kLookWheelZoomDurationMs = 180.0;
constexpr double kLookWheelLookStep = 0.22;

struct ParsedChord
{
    QString key;
    unsigned mods = 0;
};

ParsedChord parseChord(const QString& text)
{
    ParsedChord result;
    const QString canonical = KeymapKeys::canonical(text);
    if (canonical.isEmpty())
    {
        return result;
    }
    const QStringList parts = canonical.split(QLatin1Char('+'), Qt::KeepEmptyParts);
    for (int i = 0; i + 1 < parts.size(); ++i)
    {
        const QString& part = parts.at(i);
        if (part == QLatin1String("Ctrl"))
        {
            result.mods |= KeymapKeys::ModCtrl;
        }
        else if (part == QLatin1String("Alt"))
        {
            result.mods |= KeymapKeys::ModAlt;
        }
        else if (part == QLatin1String("Shift"))
        {
            result.mods |= KeymapKeys::ModShift;
        }
        else if (part == QLatin1String("Win"))
        {
            result.mods |= KeymapKeys::ModWin;
        }
    }
    result.key = parts.last();
    return result;
}

int bitCount(unsigned value)
{
    int count = 0;
    while (value)
    {
        value &= value - 1;
        ++count;
    }
    return count;
}

bool isMappedKey(const KeymapControl& control, const QString& keyName)
{
    if (control.type == KeymapControl::Type::Joystick)
    {
        for (const QString& key : control.keys)
        {
            if (parseChord(key).key.compare(parseChord(keyName).key, Qt::CaseInsensitive) == 0)
            {
                return true;
            }
        }
        return false;
    }
    if (control.type == KeymapControl::Type::Look && control.key.isEmpty())
    {
        return false;
    }
    return parseChord(control.key).key.compare(parseChord(keyName).key, Qt::CaseInsensitive) == 0;
}

bool isMouseButtonName(const QString& pressed)
{
    const QString key = parseChord(pressed).key;
    return key.compare(QLatin1String("LButton"), Qt::CaseInsensitive) == 0
        || key.compare(QLatin1String("RButton"), Qt::CaseInsensitive) == 0
        || key.compare(QLatin1String("MButton"), Qt::CaseInsensitive) == 0
        || key.compare(QLatin1String("XButton1"), Qt::CaseInsensitive) == 0
        || key.compare(QLatin1String("XButton2"), Qt::CaseInsensitive) == 0;
}

} // namespace

KeymapMapper::KeymapMapper(QObject* parent)
    : QObject(parent)
{
    m_clock.start();
    m_timer = new QTimer(this);
    m_timer->setInterval(16);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &KeymapMapper::tick);
}

quint64 KeymapMapper::pointerIdForControl(int index)
{
    return kMappedPointerBase | quint64(quint32(index));
}

quint64 KeymapMapper::allocateLookPointerId()
{
    // 与 WSA-Next 的 uinput tracking id 一样，每次重新落笔换一个新的 pointer id，
    // 避免游戏把「边界抬起→中心落下」当成同一根手指从边界瞬间移动到中心而反向转动。
    const int firstFresh = qBound(16, m_profile.controls.size(), 31);
    const int count = 32 - firstFresh;
    const int slot = count > 0 ? int(m_lookPointerSerial++ % quint32(count)) : 0;
    return kMappedPointerBase | quint64(quint32(firstFresh + slot));
}

quint64 KeymapMapper::pointerIdForLookWheelFinger(int controlIndex, int finger)
{
    return kMappedPointerBase | kLookWheelPointerFlag
        | (quint64(quint32(qMax(0, controlIndex))) << 8)
        | quint64(quint32(qBound(0, finger, 1)));
}

void KeymapMapper::setProfile(const KeymapProfile& profile)
{
    releaseAllTouches(true);
    m_profile = profile;
}

void KeymapMapper::setPaused(bool paused)
{
    if (m_paused == paused)
    {
        return;
    }
    m_paused = paused;
    if (paused)
    {
        releaseAllTouches(false);
        m_consumedKeys.clear();
        m_waitReleaseKeys.clear();
        return;
    }
    m_consumedKeys.clear();
    m_waitReleaseKeys.clear();
    if (!m_profile.enabled)
    {
        return;
    }
    for (const QString& pressed : m_pressedKeys)
    {
        for (const KeymapControl& control : m_profile.controls)
        {
            if (isMappedKey(control, pressed))
            {
                m_waitReleaseKeys.insert(pressed);
                break;
            }
        }
    }
}

QPointF KeymapMapper::normalizedToPixel(double nx, double ny, const QSize& frameSize) const
{
    const double width = qMax(1, frameSize.width());
    const double height = qMax(1, frameSize.height());
    return QPointF(qBound(0.0, nx * width, width - 1.0),
                   qBound(0.0, ny * height, height - 1.0));
}

void KeymapMapper::sendTouch(int controlIndex, quint8 action, const QPointF& pixelPosition,
                             const QSize& frameSize)
{
    if (frameSize.isEmpty() || controlIndex < 0
        || controlIndex >= m_profile.controls.size())
    {
        return;
    }
    sendTouchWithId(controlIndex, pointerIdForControl(controlIndex), action, pixelPosition, frameSize);
}

void KeymapMapper::sendTouchWithId(int slot, quint64 pointerId, quint8 action,
                                   const QPointF& pixelPosition, const QSize& frameSize)
{
    if (frameSize.isEmpty())
    {
        return;
    }
    const QPoint clamped(qBound(0, qRound(pixelPosition.x()), qMax(0, frameSize.width() - 1)),
                         qBound(0, qRound(pixelPosition.y()), qMax(0, frameSize.height() - 1)));
    const quint16 pressure = action == 1 ? 0 : 0xffff;
    if (action == 0 || m_touches.contains(slot))
    {
        TouchRecord record;
        record.active = action != 1;
        record.position = QPointF(clamped);
        record.frameSize = frameSize;
        record.pointerId = pointerId;
        m_touches[slot] = record;
    }
    if (action == 1)
    {
        m_touches.remove(slot);
    }
    emit touch(action, pointerId, clamped, frameSize, pressure);
}

void KeymapMapper::releaseTouch(int controlIndex, const QPointF& fallbackPosition,
                                const QSize& fallbackFrame)
{
    const auto it = m_touches.constFind(controlIndex);
    if (it != m_touches.constEnd())
    {
        const TouchRecord record = it.value();
        m_touches.erase(it);
        if (record.active && !record.frameSize.isEmpty())
        {
            emit touch(1, record.pointerId ? record.pointerId : pointerIdForControl(controlIndex),
                       record.position.toPoint(), record.frameSize, 0);
        }
        return;
    }
    if (!fallbackFrame.isEmpty())
    {
        emit touch(1, pointerIdForControl(controlIndex), fallbackPosition.toPoint(),
                   fallbackFrame, 0);
    }
}

void KeymapMapper::startTap(int controlIndex, const QSize& frameSize)
{
    if (controlIndex < 0 || controlIndex >= m_profile.controls.size())
    {
        return;
    }
    if (m_touches.contains(controlIndex) || m_timedTaps.contains(controlIndex))
    {
        return;
    }
    const KeymapControl& control = m_profile.controls.at(controlIndex);
    sendTouch(controlIndex, 0, normalizedToPixel(control.x, control.y, frameSize), frameSize);
    if (control.duration > 0)
    {
        m_timedTaps.insert(controlIndex, m_clock.elapsed() + control.duration);
        ensureTimer();
    }
}

void KeymapMapper::startSwipe(int controlIndex, const QSize& frameSize)
{
    if (controlIndex < 0 || controlIndex >= m_profile.controls.size())
    {
        return;
    }
    if (m_touches.contains(controlIndex) || m_swipes.contains(controlIndex))
    {
        return;
    }
    const KeymapControl& control = m_profile.controls.at(controlIndex);
    SwipeState state;
    state.start = normalizedToPixel(control.x, control.y, frameSize);
    state.end = normalizedToPixel(control.toX, control.toY, frameSize);
    state.frameSize = frameSize;
    state.startMs = m_clock.elapsed();
    state.durationMs = qMax(1, control.duration);
    m_swipes.insert(controlIndex, state);
    sendTouch(controlIndex, 0, state.start, frameSize);
    ensureTimer();
    if (state.durationMs <= 1)
    {
        sendTouch(controlIndex, 2, state.end, frameSize);
        releaseTouch(controlIndex);
        m_swipes.remove(controlIndex);
    }
}

bool KeymapMapper::joystickKeyHeld(const KeymapControl& control, int direction) const
{
    if (direction < 0 || direction >= control.keys.size())
    {
        return false;
    }
    const QString& bound = control.keys.at(direction);
    for (const QString& pressed : m_pressedKeys)
    {
        if (KeymapKeys::matches(bound, pressed))
        {
            return true;
        }
    }
    return false;
}

void KeymapMapper::updateJoystick(int controlIndex, const QSize& frameSize)
{
    if (controlIndex < 0 || controlIndex >= m_profile.controls.size())
    {
        return;
    }
    const KeymapControl& control = m_profile.controls.at(controlIndex);
    const bool up = joystickKeyHeld(control, 0);
    const bool left = joystickKeyHeld(control, 1);
    const bool down = joystickKeyHeld(control, 2);
    const bool right = joystickKeyHeld(control, 3);
    double dx = (right ? 1.0 : 0.0) - (left ? 1.0 : 0.0);
    double dy = (down ? 1.0 : 0.0) - (up ? 1.0 : 0.0);
    if (dx == 0.0 && dy == 0.0)
    {
        if (m_touches.contains(controlIndex))
        {
            releaseTouch(controlIndex);
        }
        return;
    }
    const double length = std::sqrt(dx * dx + dy * dy);
    dx /= length;
    dy /= length;
    const QPointF center = normalizedToPixel(control.x, control.y, frameSize);
    const double radiusPixels = qMax(1.0, control.radius * qMax(1, frameSize.height()));
    // 从中心外的小圈起笔，避免摇杆中心与游戏实际中心有偏差时起步方向抖动。
    const double startPixels = qMax(1.0, radiusPixels * kJoystickStartFraction);
    const QPointF start(center.x() + dx * startPixels, center.y() + dy * startPixels);
    const QPointF target(center.x() + dx * radiusPixels, center.y() + dy * radiusPixels);
    if (!m_touches.contains(controlIndex))
    {
        sendTouch(controlIndex, 0, start, frameSize);
    }
    sendTouch(controlIndex, 2, target, frameSize);
}

bool KeymapMapper::isLookActive(int controlIndex, const QPointF& framePosition,
                                const QSize& frameSize) const
{
    if (controlIndex < 0 || controlIndex >= m_profile.controls.size())
    {
        return false;
    }
    const KeymapControl& control = m_profile.controls.at(controlIndex);
    if (control.type != KeymapControl::Type::Look)
    {
        return false;
    }
    if (!control.key.isEmpty())
    {
        return isControlTriggered(controlIndex);
    }
    if (frameSize.isEmpty())
    {
        return false;
    }
    const QPointF center = normalizedToPixel(control.x, control.y, frameSize);
    const double radiusPixels = qMax(8.0, control.radius * qMax(1, frameSize.height()));
    return QLineF(framePosition, center).length() <= radiusPixels;
}

bool KeymapMapper::hasLookControl() const
{
    for (const KeymapControl& control : m_profile.controls)
    {
        if (control.type == KeymapControl::Type::Look)
        {
            return true;
        }
    }
    return false;
}

bool KeymapMapper::hasBoundLookTriggered() const
{
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        if (control.type == KeymapControl::Type::Look && !control.key.isEmpty()
            && isControlTriggered(i))
        {
            return true;
        }
    }
    return false;
}

bool KeymapMapper::isUnboundLookUnderCursor(const QPointF& framePosition,
                                            const QSize& frameSize) const
{
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        if (control.type == KeymapControl::Type::Look && control.key.isEmpty()
            && isLookActive(i, framePosition, frameSize))
        {
            return true;
        }
    }
    return false;
}

bool KeymapMapper::isUnlockBinding(const QString& pressed) const
{
    const QString configured = m_profile.freeCursor.trimmed();
    return !configured.isEmpty() && !pressed.isEmpty()
        && KeymapKeys::matches(configured, pressed);
}

bool KeymapMapper::beginUnlockKeyPress(const QString& pressed)
{
    if (!hasLookControl() || !isUnlockBinding(pressed))
    {
        return false;
    }
    if (!m_mouseLocked && !m_unlockFree && !hasBoundLookTriggered())
    {
        return false;
    }
    m_consumedKeys.insert(pressed);
    if (m_profile.freeCursorMode == FreeCursorMode::Hold)
    {
        m_unlockPressed = true;
        m_unlockPressedName = pressed;
        m_unlockHoldActive = true;
        if (!m_unlockFree)
        {
            m_unlockFree = true;
            if (m_lookControl >= 0)
            {
                stopLook();
            }
        }
        return true;
    }
    if (!m_unlockFree)
    {
        m_unlockFree = true;
        if (m_lookControl >= 0)
        {
            stopLook();
        }
    }
    else
    {
        m_unlockFree = false;
        tryResumeLookLock();
    }
    return true;
}

int KeymapMapper::unlockMouseControlFor(const QString& pressed) const
{
    if (pressed.isEmpty())
    {
        return -1;
    }
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        if (control.unlockMouse && !control.key.isEmpty()
            && KeymapKeys::matches(control.key, pressed))
        {
            return i;
        }
    }
    return -1;
}

bool KeymapMapper::handleUnlockMouseControlPress(const QString& pressed)
{
    if (unlockMouseControlFor(pressed) < 0 || !m_mouseLocked || m_unlockFree)
    {
        return false;
    }
    // 只进入解除鼠标锁定状态，不做切换恢复；该控件自身的点按/滑动仍照常执行。
    m_unlockFree = true;
    m_unlockHoldActive = false;
    if (m_lookControl >= 0)
    {
        stopLook();
    }
    return true;
}

void KeymapMapper::setMouseLocked(bool locked, int controlIndex, const QSize& frameSize)
{
    if (locked)
    {
        if (controlIndex < 0 || controlIndex >= m_profile.controls.size()
            || frameSize.isEmpty())
        {
            return;
        }
        if (m_mouseLocked && controlIndex == m_lookControl && frameSize == m_lookFrameSize)
        {
            return;
        }
        const KeymapControl& control = m_profile.controls.at(controlIndex);
        const QPointF center = normalizedToPixel(control.x, control.y, frameSize);
        const double radius = qMax(8.0, control.radius * qMax(1, frameSize.height()));
        m_mouseLocked = true;
        emit mouseLockChanged(true, center, radius, frameSize);
        return;
    }
    if (!m_mouseLocked)
    {
        return;
    }
    m_mouseLocked = false;
    emit mouseLockChanged(false, QPointF(), 0.0, QSize());
}

void KeymapMapper::moveLookBy(const KeymapControl& control, int controlIndex,
                              const QPointF& delta, const QSize& frameSize)
{
    if (delta.isNull())
    {
        return;
    }
    Q_UNUSED(controlIndex);
    const double sensitivity = qBound(0.05, control.sensitivity, 20.0);
    const double radiusPixels = qMax(8.0, control.radius * qMax(1, frameSize.height()));
    if (m_lookWheelZoom.active && m_lookWheelZoom.controlIndex == m_lookControl)
    {
        // 缩放期间视角盘的鼠标偏移加到滚轮双指上，不再保留单独的视角触点。
        m_lookOffset += delta * sensitivity;
        const double maxOffset = qMax(4.0, radiusPixels * 0.95);
        const double offsetLength = std::sqrt(m_lookOffset.x() * m_lookOffset.x()
                                              + m_lookOffset.y() * m_lookOffset.y());
        if (offsetLength > maxOffset)
        {
            m_lookOffset *= maxOffset / offsetLength;
        }
        const double progress = m_lookWheelZoom.durationMs > 0
            ? qBound(0.0, double(m_clock.elapsed() - m_lookWheelZoom.startMs)
                              / double(m_lookWheelZoom.durationMs), 1.0)
            : 1.0;
        updateLookWheelZoom(progress);
        return;
    }
    m_lookPending += delta * sensitivity;
    const double maxPending = qMax(4.0, radiusPixels * 1.6);
    const double pendingLength = std::sqrt(m_lookPending.x() * m_lookPending.x()
                                           + m_lookPending.y() * m_lookPending.y());
    if (pendingLength > maxPending)
    {
        // 快速甩动时最多积压一小段位移，避免停止后视角继续滑动。
        m_lookPending *= maxPending / pendingLength;
    }
    // 与 WSA-Next 一致：鼠标只累积位移，真正的落笔按帧定时推进，不在事件回调里一次跳到边界。
    m_lookPaced = true;
    ensureTimer();
}

void KeymapMapper::applyLookPending()
{
    if (m_lookPending.isNull() && !m_lookNeedsRelift)
    {
        m_lookPaced = false;
        return;
    }
    if (m_lookControl < 0 || m_lookControl >= m_profile.controls.size()
        || m_lookFrameSize.isEmpty())
    {
        m_lookPending = QPointF(0.0, 0.0);
        m_lookNeedsRelift = false;
        m_lookPaced = false;
        return;
    }
    const KeymapControl& control = m_profile.controls.at(m_lookControl);
    const QSize frameSize = m_lookFrameSize;
    const QPointF center = normalizedToPixel(control.x, control.y, frameSize);
    const double radiusPixels = qMax(8.0, control.radius * qMax(1, frameSize.height()));
    if (m_lookNeedsRelift)
    {
        // 上一帧到达边界：本帧只抬起并在中心重新落笔，位移留到下一帧。
        releaseTouch(m_lookControl);
        m_lookPointerId = allocateLookPointerId();
        sendTouchWithId(m_lookControl, m_lookPointerId, 0, center, frameSize);
        m_lookOffset = QPointF(0.0, 0.0);
        m_lookNeedsRelift = false;
        if (m_lookPending.isNull())
        {
            m_lookPaced = false;
        }
        return;
    }
    if (m_lookPending.isNull())
    {
        m_lookPaced = false;
        return;
    }

    const QPointF start = m_lookOffset;
    const QPointF step = m_lookPending;
    const double stepLength2 = step.x() * step.x() + step.y() * step.y();
    double part = 1.0;
    if (stepLength2 > 0.0)
    {
        const QPointF target = start + step;
        if (target.x() * target.x() + target.y() * target.y() > radiusPixels * radiusPixels)
        {
            // 沿本帧待走方向求与视角圆边界的交点，只走实际输入对应的距离，不额外跳到边界。
            const double b = 2.0 * (start.x() * step.x() + start.y() * step.y());
            const double c = start.x() * start.x() + start.y() * start.y()
                - radiusPixels * radiusPixels;
            const double discriminant = qMax(0.0, b * b - 4.0 * stepLength2 * c);
            part = qBound(0.0, (-b + std::sqrt(discriminant)) / (2.0 * stepLength2), 1.0);
        }
    }
    if (part <= 0.0)
    {
        // 已贴着边界且继续向外：等下一帧重落笔后再走。
        m_lookNeedsRelift = true;
        m_lookPaced = true;
        ensureTimer();
        return;
    }
    const QPointF moved = start + step * part;
    m_lookOffset = moved;
    m_lookPending = step * (1.0 - part);
    sendTouchWithId(m_lookControl, m_lookPointerId, 2, center + moved, frameSize);
    if (part < 1.0)
    {
        m_lookNeedsRelift = true;
        m_lookPaced = true;
        ensureTimer();
    }
    else
    {
        m_lookPending = QPointF(0.0, 0.0);
        m_lookPaced = false;
    }
}

QPointF KeymapMapper::lookWheelZoomFingerPosition(int finger, double progress) const
{
    if (!m_lookWheelZoom.active || m_lookWheelZoom.controlIndex < 0
        || m_lookWheelZoom.controlIndex >= m_profile.controls.size()
        || m_lookWheelZoom.frameSize.isEmpty())
    {
        return {};
    }
    const KeymapControl& control = m_profile.controls.at(m_lookWheelZoom.controlIndex);
    const QSize& frame = m_lookWheelZoom.frameSize;
    const QPointF center = normalizedToPixel(control.x, control.y, frame);
    const double radiusPixels = qMax(1.0, control.radius * qMax(1, frame.height()));
    const double nearHalf = radiusPixels * kLookWheelZoomNear;
    const double farHalf = radiusPixels * kLookWheelZoomFar;
    const double t = qBound(0.0, progress, 1.0);
    const double half = m_lookWheelZoom.zoomIn ? nearHalf + (farHalf - nearHalf) * t
                                               : farHalf + (nearHalf - farHalf) * t;
    const QPointF anchor = center + m_lookOffset;
    return anchor + QPointF(finger <= 0 ? -half : half, 0.0);
}

void KeymapMapper::updateLookWheelZoom(double progress)
{
    if (!m_lookWheelZoom.active)
    {
        return;
    }
    const int index = m_lookWheelZoom.controlIndex;
    if (index < 0 || index >= m_profile.controls.size())
    {
        return;
    }
    const QSize frame = m_lookWheelZoom.frameSize;
    const QPointF p0 = lookWheelZoomFingerPosition(0, progress);
    const QPointF p1 = lookWheelZoomFingerPosition(1, progress);
    if (m_touches.contains(kLookWheelZoomSlot0))
    {
        sendTouchWithId(kLookWheelZoomSlot0, pointerIdForLookWheelFinger(index, 0), 2, p0, frame);
    }
    if (m_touches.contains(kLookWheelZoomSlot1))
    {
        sendTouchWithId(kLookWheelZoomSlot1, pointerIdForLookWheelFinger(index, 1), 2, p1, frame);
    }
}

void KeymapMapper::startLookWheelZoom(int controlIndex, bool zoomIn, const QSize& frameSize)
{
    if (controlIndex < 0 || controlIndex >= m_profile.controls.size() || frameSize.isEmpty()
        || m_profile.controls.at(controlIndex).type != KeymapControl::Type::Look)
    {
        return;
    }
    if (m_lookWheelZoom.active)
    {
        finishLookWheelZoom(false);
    }
    m_lookPending = QPointF(0.0, 0.0);
    m_lookNeedsRelift = false;
    m_lookPaced = false;
    if (m_touches.contains(controlIndex))
    {
        releaseTouch(controlIndex);
    }
    m_lookWheelZoom = LookWheelZoomState{};
    m_lookWheelZoom.active = true;
    m_lookWheelZoom.zoomIn = zoomIn;
    m_lookWheelZoom.controlIndex = controlIndex;
    m_lookWheelZoom.frameSize = frameSize;
    m_lookWheelZoom.startMs = m_clock.elapsed();
    m_lookWheelZoom.durationMs = qRound(kLookWheelZoomDurationMs);
    const QPointF p0 = lookWheelZoomFingerPosition(0, 0.0);
    const QPointF p1 = lookWheelZoomFingerPosition(1, 0.0);
    sendTouchWithId(kLookWheelZoomSlot0, pointerIdForLookWheelFinger(controlIndex, 0), 0, p0, frameSize);
    sendTouchWithId(kLookWheelZoomSlot1, pointerIdForLookWheelFinger(controlIndex, 1), 0, p1, frameSize);
    ensureTimer();
}

void KeymapMapper::finishLookWheelZoom(bool restoreLookTouch)
{
    if (!m_lookWheelZoom.active)
    {
        return;
    }
    const LookWheelZoomState state = m_lookWheelZoom;
    m_lookWheelZoom = LookWheelZoomState{};
    if (m_touches.contains(kLookWheelZoomSlot0))
    {
        releaseTouch(kLookWheelZoomSlot0);
    }
    if (m_touches.contains(kLookWheelZoomSlot1))
    {
        releaseTouch(kLookWheelZoomSlot1);
    }
    if (!restoreLookTouch || state.controlIndex < 0
        || state.controlIndex >= m_profile.controls.size()
        || state.controlIndex != m_lookControl)
    {
        return;
    }
    const KeymapControl& control = m_profile.controls.at(state.controlIndex);
    const QSize frame = state.frameSize;
    const QPointF center = normalizedToPixel(control.x, control.y, frame);
    const double radiusPixels = qMax(8.0, control.radius * qMax(1, frame.height()));
    const double recenterPixels = qMax(4.0, radiusPixels * 0.75);
    const double offsetLength = std::sqrt(m_lookOffset.x() * m_lookOffset.x()
                                          + m_lookOffset.y() * m_lookOffset.y());
    if (offsetLength >= recenterPixels)
    {
        m_lookOffset = QPointF(0.0, 0.0);
    }
    // 缩放结束恢复视角单指，从当前偏移位置继续，不额外产生位移。
    m_lookPointerId = allocateLookPointerId();
    sendTouchWithId(state.controlIndex, m_lookPointerId, 0, center + m_lookOffset, frame);
}

void KeymapMapper::tryResumeLookLock()
{
    if (m_paused || !m_profile.enabled || m_unlockFree || m_lastFrameSize.isEmpty())
    {
        return;
    }
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        if (control.type == KeymapControl::Type::Look && !control.key.isEmpty()
            && isControlTriggered(i))
        {
            startLook(i, m_lastFrameSize);
            return;
        }
    }
    if (m_hasLastMouse)
    {
        for (int i = 0; i < m_profile.controls.size(); ++i)
        {
            const KeymapControl& control = m_profile.controls.at(i);
            if (control.type == KeymapControl::Type::Look && control.key.isEmpty()
                && isLookActive(i, m_lastMousePosition, m_lastFrameSize))
            {
                startLook(i, m_lastFrameSize);
                return;
            }
        }
    }
}

void KeymapMapper::startLook(int controlIndex, const QSize& frameSize)
{
    if (controlIndex < 0 || controlIndex >= m_profile.controls.size())
    {
        return;
    }
    stopLook();
    m_lookControl = controlIndex;
    m_lookOffset = QPointF(0.0, 0.0);
    m_lookNeedsRelift = false;
    m_lookPaced = false;
    m_lookPointerId = pointerIdForControl(controlIndex);
    m_lookFrameSize = frameSize;
    const KeymapControl& control = m_profile.controls.at(controlIndex);
    sendTouchWithId(controlIndex, m_lookPointerId, 0,
                    normalizedToPixel(control.x, control.y, frameSize), frameSize);
    if (!m_unlockFree)
    {
        setMouseLocked(true, controlIndex, frameSize);
    }
}

void KeymapMapper::stopLook()
{
    finishLookWheelZoom(false);
    m_lookPending = QPointF(0.0, 0.0);
    m_lookNeedsRelift = false;
    m_lookPaced = false;
    const int control = m_lookControl;
    if (control >= 0)
    {
        if (m_touches.contains(control))
        {
            releaseTouch(control);
        }
        m_lookControl = -1;
        m_lookOffset = QPointF(0.0, 0.0);
        m_lookPointerId = 0;
        m_lookFrameSize = QSize();
    }
    setMouseLocked(false, -1, QSize());
}

bool KeymapMapper::hasBoundKey(const QString& pressed) const
{
    const ParsedChord eventChord = parseChord(pressed);
    if (eventChord.key.isEmpty())
    {
        return false;
    }
    for (const KeymapControl& control : m_profile.controls)
    {
        if (control.fireKey && !m_mouseLocked)
        {
            continue;
        }
        if (control.type == KeymapControl::Type::Joystick)
        {
            for (const QString& key : control.keys)
            {
                if (parseChord(key).key.compare(eventChord.key, Qt::CaseInsensitive) == 0)
                {
                    return true;
                }
            }
            continue;
        }
        if (control.key.isEmpty())
        {
            continue;
        }
        if (parseChord(control.key).key.compare(eventChord.key, Qt::CaseInsensitive) == 0)
        {
            return true;
        }
    }
    return false;
}

bool KeymapMapper::handleButtonLike(bool down, const QString& pressed, unsigned heldModifiers,
                                    const QSize& frameSize, bool chorded)
{
    if (m_paused)
    {
        if (down)
        {
            m_pressedKeys.insert(pressed);
        }
        else
        {
            m_pressedKeys.remove(pressed);
        }
        return false;
    }
    if (!down && m_waitReleaseKeys.remove(pressed))
    {
        // 松开事件要透传给 Android，抵消暂停期间已经透传下去的按下。
        m_pressedKeys.remove(pressed);
        m_consumedKeys.remove(pressed);
        m_triggered.remove(pressed);
        return false;
    }
    if (!m_profile.enabled || frameSize.isEmpty())
    {
        if (down)
        {
            m_pressedKeys.insert(pressed);
        }
        else
        {
            m_pressedKeys.remove(pressed);
        }
        return false;
    }
    if (down && m_waitReleaseKeys.contains(pressed))
    {
        m_pressedKeys.insert(pressed);
        return true;
    }

    if (!frameSize.isEmpty())
    {
        m_lastFrameSize = frameSize;
    }

    if (down)
    {
        if (m_pressedKeys.contains(pressed))
        {
            return m_consumedKeys.contains(pressed);
        }
        m_pressedKeys.insert(pressed);
        if (beginUnlockKeyPress(pressed))
        {
            return true;
        }
        const bool toggledUnlock = handleUnlockMouseControlPress(pressed);
        const bool capturedForPress = m_mouseLocked || toggledUnlock;
        const ParsedChord eventChord = parseChord(pressed);
        const unsigned availableModifiers = chorded ? heldModifiers : 0;
        if (!toggledUnlock && isMouseButtonName(pressed) && hasLookControl() && !m_mouseLocked)
        {
            // 与 WSA-Next 一致：有视角控件但鼠标未被捕获时，鼠标按键属于普通光标，不触发映射。
            bool activatesLookKey = false;
            for (const KeymapControl& control : m_profile.controls)
            {
                if (control.type != KeymapControl::Type::Look || control.key.isEmpty())
                {
                    continue;
                }
                const ParsedChord bound = parseChord(control.key);
                if (bound.key.compare(eventChord.key, Qt::CaseInsensitive) == 0
                    && (bound.mods & ~availableModifiers) == 0)
                {
                    activatesLookKey = true;
                    break;
                }
            }
            if (!activatesLookKey)
            {
                return false;
            }
        }

        int bestSpecificity = -1;
        if (chorded)
        {
            for (const KeymapControl& control : m_profile.controls)
            {
                if (control.fireKey && !capturedForPress)
                {
                    continue;
                }
                if (control.type == KeymapControl::Type::Joystick
                    || (control.type == KeymapControl::Type::Look && control.key.isEmpty())
                    || control.key.isEmpty())
                {
                    continue;
                }
                const ParsedChord bound = parseChord(control.key);
                if (bound.key.compare(eventChord.key, Qt::CaseInsensitive) != 0
                    || (bound.mods & ~availableModifiers) != 0)
                {
                    continue;
                }
                bestSpecificity = qMax(bestSpecificity, bitCount(bound.mods));
            }
        }

        QList<int> matched;
        for (int i = 0; i < m_profile.controls.size(); ++i)
        {
            const KeymapControl& control = m_profile.controls.at(i);
            if (control.fireKey && !capturedForPress)
            {
                continue;
            }
            if (control.type == KeymapControl::Type::Joystick)
            {
                if (chorded && bestSpecificity > 0)
                {
                    continue;
                }
                bool keyMatches = false;
                for (const QString& key : control.keys)
                {
                    if (parseChord(key).key.compare(eventChord.key, Qt::CaseInsensitive) == 0)
                    {
                        keyMatches = true;
                        break;
                    }
                }
                if (keyMatches)
                {
                    matched.append(i);
                }
                continue;
            }
            if (control.type == KeymapControl::Type::Look && control.key.isEmpty())
            {
                continue;
            }
            if (control.key.isEmpty())
            {
                continue;
            }
            const ParsedChord bound = parseChord(control.key);
            if (bound.key.compare(eventChord.key, Qt::CaseInsensitive) != 0
                || (bound.mods & ~availableModifiers) != 0)
            {
                continue;
            }
            if (!chorded || bitCount(bound.mods) == bestSpecificity)
            {
                matched.append(i);
            }
        }
        if (matched.isEmpty())
        {
            return false;
        }
        m_consumedKeys.insert(pressed);
        m_triggered.insert(pressed, matched);
        for (int index : matched)
        {
            const KeymapControl& control = m_profile.controls.at(index);
            switch (control.type)
            {
            case KeymapControl::Type::Tap:
                startTap(index, frameSize);
                break;
            case KeymapControl::Type::Swipe:
                startSwipe(index, frameSize);
                break;
            case KeymapControl::Type::Joystick:
                updateJoystick(index, frameSize);
                break;
            case KeymapControl::Type::Look:
                break;
            }
        }
        return true;
    }

    m_pressedKeys.remove(pressed);
    if (m_unlockPressed && KeymapKeys::matches(m_unlockPressedName, pressed))
    {
        const bool wasHold = m_unlockHoldActive;
        m_unlockPressed = false;
        m_unlockPressedName.clear();
        m_unlockHoldActive = false;
        m_consumedKeys.remove(pressed);
        m_triggered.remove(pressed);
        if (wasHold && m_unlockFree)
        {
            m_unlockFree = false;
            tryResumeLookLock();
        }
        return true;
    }
    const bool consumed = m_consumedKeys.remove(pressed);
    if (isMouseButtonName(pressed) && !consumed
        && (m_unlockFree || (hasLookControl() && !m_mouseLocked)))
    {
        return false;
    }
    const QList<int> matched = m_triggered.take(pressed);
    if (matched.isEmpty() && !consumed)
    {
        // WSA-Next Mapper::Button：绑定到这个键的控件，其按键松开归映射所有
        // （即使按下时状态已因重载/暂停被清掉）；会话层再用 passedDown 保证转给 Android 的按下必收到松开。
        return hasBoundKey(pressed);
    }
    for (int index : matched)
    {
        if (index < 0 || index >= m_profile.controls.size())
        {
            continue;
        }
        const KeymapControl& control = m_profile.controls.at(index);
        switch (control.type)
        {
        case KeymapControl::Type::Tap:
            if (control.duration <= 0 && !m_timedTaps.contains(index)
                && m_touches.contains(index))
            {
                releaseTouch(index);
            }
            break;
        case KeymapControl::Type::Swipe:
            break;
        case KeymapControl::Type::Joystick:
            updateJoystick(index, frameSize);
            break;
        case KeymapControl::Type::Look:
            if (m_lookControl == index)
            {
                stopLook();
            }
            if (!hasBoundLookTriggered())
            {
                // 视角按键松开即结束本次视角会话，解除锁定状态也随之复位。
                m_unlockFree = false;
                m_unlockHoldActive = false;
            }
            break;
        }
    }
    return true;
}

bool KeymapMapper::handleKey(bool down, int qtKey, Qt::KeyboardModifiers modifiers,
                             const QSize& frameSize)
{
    const QString baseName = KeymapKeys::nameForQtKey(qtKey);
    if (baseName.isEmpty())
    {
        return false;
    }
    QString pressed;
    if (down)
    {
        const auto existing = m_keyDownNames.constFind(qtKey);
        if (existing != m_keyDownNames.constEnd())
        {
            pressed = existing.value();
        }
        else
        {
            pressed = KeymapKeys::withModifiers(baseName, modifiers);
            m_keyDownNames.insert(qtKey, pressed);
        }
    }
    else
    {
        pressed = m_keyDownNames.take(qtKey);
        if (pressed.isEmpty())
        {
            pressed = KeymapKeys::withModifiers(baseName, modifiers);
        }
    }
    return handleButtonLike(down, pressed, KeymapKeys::modifierMask(modifiers), frameSize, true);
}

bool KeymapMapper::handleMouseButton(bool down, Qt::MouseButton button,
                                     Qt::KeyboardModifiers modifiers, const QSize& frameSize)
{
    const QString baseName = KeymapKeys::mouseButtonName(button);
    if (baseName.isEmpty())
    {
        return false;
    }
    const int buttonKey = static_cast<int>(button);
    QString pressed;
    if (down)
    {
        const auto existing = m_mouseDownNames.constFind(buttonKey);
        if (existing != m_mouseDownNames.constEnd())
        {
            pressed = existing.value();
        }
        else
        {
            pressed = KeymapKeys::withModifiers(baseName, modifiers);
            m_mouseDownNames.insert(buttonKey, pressed);
        }
    }
    else
    {
        pressed = m_mouseDownNames.take(buttonKey);
        if (pressed.isEmpty())
        {
            pressed = KeymapKeys::withModifiers(baseName, modifiers);
        }
    }
    return handleButtonLike(down, pressed, KeymapKeys::modifierMask(modifiers), frameSize, true);
}

bool KeymapMapper::handleMouseWheel(float hScroll, float vScroll,
                                    Qt::KeyboardModifiers modifiers, const QSize& frameSize)
{
    if (m_paused || !m_profile.enabled || frameSize.isEmpty())
    {
        return false;
    }
    const QString wheelBase = KeymapKeys::wheelName(qRound(hScroll * 120.0f),
                                                    qRound(vScroll * 120.0f));
    if (wheelBase.isEmpty())
    {
        return false;
    }
    const unsigned heldModifiers = KeymapKeys::modifierMask(modifiers);
    if (hasLookControl() && m_profile.freeCursorMode == FreeCursorMode::Toggle
        && (m_mouseLocked || m_unlockFree))
    {
        const QString pressedWheel = KeymapKeys::withModifiers(wheelBase, modifiers);
        if (isUnlockBinding(pressedWheel))
        {
            if (!m_unlockFree)
            {
                m_unlockFree = true;
                if (m_lookControl >= 0)
                {
                    stopLook();
                }
            }
            else
            {
                m_unlockFree = false;
                tryResumeLookLock();
            }
            return true;
        }
    }
    const bool toggledUnlock =
        handleUnlockMouseControlPress(KeymapKeys::withModifiers(wheelBase, modifiers));
    if (vScroll != 0.0f && m_mouseLocked && m_lookControl >= 0
        && m_lookControl < m_profile.controls.size())
    {
        const KeymapControl& look = m_profile.controls.at(m_lookControl);
        if (look.type == KeymapControl::Type::Look)
        {
            if (look.lookWheelMode == LookWheelMode::LookUpDown)
            {
                const double radiusPixels = qMax(8.0, look.radius * qMax(1, frameSize.height()));
                const double stepPixels = qMax(6.0, radiusPixels * kLookWheelLookStep);
                // 滚轮向上为视角向上：沿用单指视角触点，把滚轮偏移叠加到鼠标偏移量上。
                moveLookBy(look, m_lookControl,
                           QPointF(0.0, -double(vScroll) * stepPixels), frameSize);
                return true;
            }
            if (look.lookWheelMode == LookWheelMode::Zoom)
            {
                // 滚轮向上放大（双指张开），向下缩小（双指捏合）。
                startLookWheelZoom(m_lookControl, vScroll > 0.0f, frameSize);
                return true;
            }
        }
    }
    const bool capturedForWheel = m_mouseLocked || toggledUnlock;
    int bestSpecificity = -1;
    for (const KeymapControl& control : m_profile.controls)
    {
        if (control.fireKey && !capturedForWheel)
        {
            continue;
        }
        if (control.type != KeymapControl::Type::Tap
            && control.type != KeymapControl::Type::Swipe)
        {
            continue;
        }
        const ParsedChord bound = parseChord(control.key);
        if (bound.key.compare(wheelBase, Qt::CaseInsensitive) != 0
            || (bound.mods & ~heldModifiers) != 0)
        {
            continue;
        }
        bestSpecificity = qMax(bestSpecificity, bitCount(bound.mods));
    }
    if (bestSpecificity < 0)
    {
        return false;
    }
    QList<int> matched;
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        if (control.fireKey && !capturedForWheel)
        {
            continue;
        }
        if (control.type != KeymapControl::Type::Tap
            && control.type != KeymapControl::Type::Swipe)
        {
            continue;
        }
        const ParsedChord bound = parseChord(control.key);
        if (bound.key.compare(wheelBase, Qt::CaseInsensitive) == 0
            && (bound.mods & ~heldModifiers) == 0
            && bitCount(bound.mods) == bestSpecificity)
        {
            matched.append(i);
        }
    }
    if (matched.isEmpty())
    {
        return false;
    }
    for (int index : matched)
    {
        const KeymapControl& control = m_profile.controls.at(index);
        if (control.type == KeymapControl::Type::Tap)
        {
            if (m_touches.contains(index) || m_timedTaps.contains(index))
            {
                continue;
            }
            sendTouch(index, 0, normalizedToPixel(control.x, control.y, frameSize), frameSize);
            const int duration = control.duration > 0 ? control.duration : 60;
            m_timedTaps.insert(index, m_clock.elapsed() + duration);
            ensureTimer();
        }
        else if (control.type == KeymapControl::Type::Swipe)
        {
            startSwipe(index, frameSize);
        }
    }
    return true;
}

bool KeymapMapper::isControlTriggered(int index) const
{
    for (auto it = m_triggered.constBegin(); it != m_triggered.constEnd(); ++it)
    {
        if (it.value().contains(index))
        {
            return true;
        }
    }
    return false;
}

bool KeymapMapper::handleMouseMove(const QPointF& framePosition, const QSize& frameSize)
{
    if (m_paused || !m_profile.enabled || frameSize.isEmpty())
    {
        stopLook();
        m_hasLastMouse = false;
        return false;
    }
    m_lastFrameSize = frameSize;
    if (m_unlockFree)
    {
        m_lastMousePosition = framePosition;
        m_hasLastMouse = true;
        if (!m_unlockHoldActive && !hasBoundLookTriggered()
            && !isUnboundLookUnderCursor(framePosition, frameSize))
        {
            // 切换模式解除锁定后，光标离开视角区域即结束本次解除状态。
            m_unlockFree = false;
        }
        if (m_unlockFree)
        {
            if (m_lookControl >= 0)
            {
                stopLook();
            }
            return false;
        }
    }
    if (m_lookControl >= 0
        && (!isLookActive(m_lookControl, framePosition, frameSize)
            || m_lookFrameSize != frameSize))
    {
        stopLook();
    }

    int candidate = m_lookControl;
    if (candidate < 0)
    {
        for (int i = 0; i < m_profile.controls.size(); ++i)
        {
            if (isLookActive(i, framePosition, frameSize))
            {
                candidate = i;
                break;
            }
        }
    }
    if (candidate < 0)
    {
        m_lastMousePosition = framePosition;
        m_hasLastMouse = true;
        return false;
    }

    QPointF delta(0.0, 0.0);
    if (m_lookControl < 0)
    {
        // 进入视角区域时忽略跨越边界的位移，从中心重新起笔；随后由窗口锁定光标并改送相对位移。
        startLook(candidate, frameSize);
        m_lastMousePosition = framePosition;
        m_hasLastMouse = true;
        return true;
    }
    if (m_hasLastMouse)
    {
        delta = framePosition - m_lastMousePosition;
    }
    m_lastMousePosition = framePosition;
    m_hasLastMouse = true;
    if (delta.isNull())
    {
        return true;
    }
    moveLookBy(m_profile.controls.at(candidate), candidate, delta, frameSize);
    return true;
}

bool KeymapMapper::handleLockedMouseMove(const QPointF& frameDelta, const QSize& frameSize)
{
    if (m_paused || !m_profile.enabled || frameSize.isEmpty() || m_unlockFree
        || !m_mouseLocked || m_lookControl < 0
        || m_lookControl >= m_profile.controls.size())
    {
        return false;
    }
    if (m_lookFrameSize != frameSize)
    {
        stopLook();
        return false;
    }
    m_lastFrameSize = frameSize;
    if (frameDelta.isNull())
    {
        return true;
    }
    moveLookBy(m_profile.controls.at(m_lookControl), m_lookControl, frameDelta, frameSize);
    return true;
}

void KeymapMapper::ensureTimer()
{
    if (m_timer && !m_timer->isActive()
        && (!m_swipes.isEmpty() || !m_timedTaps.isEmpty() || m_lookWheelZoom.active
            || !m_lookPending.isNull() || m_lookNeedsRelift || m_lookPaced))
    {
        m_timer->start();
    }
}

void KeymapMapper::tick()
{
    const qint64 now = m_clock.elapsed();
    if (m_lookControl >= 0 && (!m_lookPending.isNull() || m_lookNeedsRelift || m_lookPaced))
    {
        applyLookPending();
    }
    if (m_lookWheelZoom.active)
    {
        const LookWheelZoomState state = m_lookWheelZoom;
        const double progress = state.durationMs > 0
            ? qBound(0.0, double(now - state.startMs) / double(state.durationMs), 1.0)
            : 1.0;
        updateLookWheelZoom(progress);
        if (progress >= 1.0)
        {
            finishLookWheelZoom(true);
        }
    }
    const QList<int> swipeKeys = m_swipes.keys();
    for (int index : swipeKeys)
    {
        if (!m_swipes.contains(index))
        {
            continue;
        }
        const SwipeState state = m_swipes.value(index);
        const double progress = state.durationMs > 0
            ? double(now - state.startMs) / double(state.durationMs)
            : 1.0;
        if (progress >= 1.0)
        {
            sendTouch(index, 2, state.end, state.frameSize);
            releaseTouch(index);
            m_swipes.remove(index);
            continue;
        }
        if (progress > 0.0)
        {
            const QPointF position = state.start + (state.end - state.start) * progress;
            sendTouch(index, 2, position, state.frameSize);
        }
    }
    const QList<int> tapKeys = m_timedTaps.keys();
    for (int index : tapKeys)
    {
        if (m_timedTaps.value(index) <= now)
        {
            releaseTouch(index);
            m_timedTaps.remove(index);
        }
    }
    if (m_swipes.isEmpty() && m_timedTaps.isEmpty() && !m_lookWheelZoom.active
        && m_lookPending.isNull() && !m_lookNeedsRelift && !m_lookPaced)
    {
        m_timer->stop();
    }
}

void KeymapMapper::releaseAllTouches(bool clearKeys)
{
    if (m_timer)
    {
        m_timer->stop();
    }
    m_swipes.clear();
    m_timedTaps.clear();
    m_lookWheelZoom = LookWheelZoomState{};
    m_lookControl = -1;
    m_lookOffset = QPointF(0.0, 0.0);
    m_lookPending = QPointF(0.0, 0.0);
    m_lookNeedsRelift = false;
    m_lookPaced = false;
    m_lookPointerId = 0;
    m_lookFrameSize = QSize();
    m_lastFrameSize = QSize();
    m_hasLastMouse = false;
    m_unlockFree = false;
    m_unlockHoldActive = false;
    m_unlockPressed = false;
    m_unlockPressedName.clear();
    setMouseLocked(false, -1, QSize());
    m_triggered.clear();
    if (clearKeys)
    {
        m_pressedKeys.clear();
        m_consumedKeys.clear();
        m_waitReleaseKeys.clear();
        m_keyDownNames.clear();
        m_mouseDownNames.clear();
    }
    const QHash<int, TouchRecord> active = m_touches;
    m_touches.clear();
    for (auto it = active.constBegin(); it != active.constEnd(); ++it)
    {
        if (it.value().active && !it.value().frameSize.isEmpty())
        {
            emit touch(1, it.value().pointerId ? it.value().pointerId
                                               : pointerIdForControl(it.key()),
                       it.value().position.toPoint(), it.value().frameSize, 0);
        }
    }
}

void KeymapMapper::releaseAll()
{
    releaseAllTouches(true);
}
