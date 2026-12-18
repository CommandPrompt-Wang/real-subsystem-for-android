// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "keymapeditor.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCoreApplication>
#include <algorithm>
#include <QCloseEvent>
#include <QCursor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineF>
#include <QMessageBox>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScreen>
#include <QSplitter>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <QtMath>

#include "ElaAppBar.h"
#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaContentDialog.h"
#include "ElaDoubleSpinBox.h"
#include "ElaLineEdit.h"
#include "ElaPushButton.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "uistyle.h"

namespace {

constexpr int kEditorAppBarHeight = 44;
const QString kMixedValueText = QCoreApplication::translate("rs4a", "[多个值...]");

enum class MetricField
{
    X,
    Y,
    ToX,
    ToY,
    Radius
};

enum class PinchDirection
{
    Inward = 0,
    Outward = 1
};

bool isLabelField(MetricField field)
{
    return field == MetricField::X || field == MetricField::Y
        || field == MetricField::ToX || field == MetricField::ToY;
}

double metricDisplayRaw(const KeymapMetric& metric, double normalized)
{
    return metric.explicitValue ? metric.value : normalized * 100.0;
}

KeymapMetric::Unit metricDisplayUnit(const KeymapMetric& metric)
{
    return metric.explicitValue ? metric.unit : KeymapMetric::Unit::Percent;
}

double metricNormalizedFromRaw(MetricField field, double raw, KeymapMetric::Unit unit,
                               const QSize& frame)
{
    const double extent = field == MetricField::X || field == MetricField::ToX
        ? qMax(1.0, double(frame.width()))
        : qMax(1.0, double(frame.height()));
    double normalized = 0.0;
    if (field == MetricField::Radius)
    {
        normalized = unit == KeymapMetric::Unit::Pixel ? raw / extent : raw / 100.0;
        return qBound(0.01, normalized, 1.0);
    }
    if (unit == KeymapMetric::Unit::Pixel)
    {
        normalized = raw < 0.0 ? 1.0 + raw / extent : raw / extent;
    }
    else
    {
        normalized = raw < 0.0 ? 1.0 + raw / 100.0 : raw / 100.0;
    }
    return qBound(0.0, normalized, 1.0);
}

double metricRawForDisplay(MetricField field, double normalized, KeymapMetric::Unit unit,
                           bool fromEnd, const QSize& frame)
{
    const double extent = field == MetricField::X || field == MetricField::ToX
        ? qMax(1.0, double(frame.width()))
        : qMax(1.0, double(frame.height()));
    if (field == MetricField::Radius)
    {
        return unit == KeymapMetric::Unit::Pixel ? normalized * extent : normalized * 100.0;
    }
    if (unit == KeymapMetric::Unit::Pixel)
    {
        return fromEnd ? -(1.0 - normalized) * extent : normalized * extent;
    }
    return fromEnd ? -(1.0 - normalized) * 100.0 : normalized * 100.0;
}

bool isModifierOnlyKey(int key)
{
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt
        || key == Qt::Key_Meta || key == Qt::Key_AltGr;
}

QString keyNameForQtKey(int key)
{
    return KeymapKeys::nameForQtKey(key);
}

QStringList defaultJoystickKeys()
{
    return {QStringLiteral("W"), QStringLiteral("A"), QStringLiteral("S"), QStringLiteral("D")};
}

double pointSegmentDistance(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 <= 1e-9)
    {
        return QLineF(p, a).length();
    }
    double t = ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2;
    t = qBound(0.0, t, 1.0);
    const QPointF projection = a + t * ab;
    return QLineF(p, projection).length();
}

} // namespace

KeymapCanvas::KeymapCanvas(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("KeymapCanvas"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(480, 280);
    m_overlayHintTimer = new QTimer(this);
    m_overlayHintTimer->setSingleShot(true);
    connect(m_overlayHintTimer, &QTimer::timeout, this, [this] {
        m_overlayHintVisible = false;
        m_overlayHint.clear();
        update();
    });
    m_escapeCancelTimer = new QTimer(this);
    m_escapeCancelTimer->setSingleShot(true);
    m_escapeCancelTimer->setInterval(600);
    connect(m_escapeCancelTimer, &QTimer::timeout, this, [this] {
        if (!m_capturing || !m_escapePending)
        {
            return;
        }
        m_escapePending = false;
        cancelKeyCapture();
        emit statusMessage(QCoreApplication::translate("rs4a", "已取消绑定（长按 Esc）"));
    });
}

KeymapCanvas::~KeymapCanvas()
{
    if (m_wheelCaptureFilter && qApp)
    {
        qApp->removeEventFilter(this);
    }
    if (m_capturing)
    {
        releaseKeyboard();
        releaseMouse();
    }
}

bool KeymapCanvas::eventFilter(QObject* watched, QEvent* event)
{
    // grabMouse 不接管滚轮；捕获期间从整个应用转发滚轮，鼠标停在“绑定...”按钮上时也能录制。
    if (m_capturing && watched != this && event->type() == QEvent::Wheel)
    {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (handleCaptureWheel(wheel))
        {
            wheel->accept();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

bool KeymapCanvas::handleCaptureWheel(QWheelEvent* event)
{
    if (!m_capturing || !event)
    {
        return false;
    }
    if (m_captureUnlock)
    {
        emit statusMessage(QCoreApplication::translate("rs4a", "解除鼠标锁定不支持绑定滚轮，请按键盘按键或鼠标按键"));
        return true;
    }
    const QPoint delta = event->angleDelta();
    const QString name = KeymapKeys::wheelName(delta.x(), delta.y());
    if (name.isEmpty())
    {
        return false;
    }
    m_captureModifierKey = -1;
    m_captureModifierDirty = false;
    m_captureModifierMulti = false;
    acceptCapturedKey(KeymapKeys::withModifiers(name, event->modifiers()));
    return true;
}

void KeymapCanvas::setSnapshot(const QImage& snapshot)
{
    m_snapshot = snapshot;
    update();
}

void KeymapCanvas::setProfile(const KeymapProfile& profile)
{
    m_profile = profile;
    QList<int> filtered;
    for (int index : m_selectedIndices)
    {
        if (index >= 0 && index < m_profile.controls.size())
        {
            filtered.append(index);
        }
    }
    std::sort(filtered.begin(), filtered.end());
    filtered.erase(std::unique(filtered.begin(), filtered.end()), filtered.end());
    if (filtered != m_selectedIndices)
    {
        m_selectedIndices = filtered;
        emit selectionChanged(selectedIndex());
    }
    update();
}

QList<int> KeymapCanvas::gestureGroupIndices(int index) const
{
    QList<int> result;
    if (index < 0 || index >= m_profile.controls.size())
    {
        return result;
    }
    const KeymapGestureMeta& gesture = m_profile.controls.at(index).gesture;
    if (!gesture.isValid())
    {
        return result;
    }
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        if (m_profile.controls.at(i).gesture.sameGroup(gesture))
        {
            result.append(i);
        }
    }
    return result;
}

QList<int> KeymapCanvas::expandGestureSelection(const QList<int>& indices) const
{
    QList<int> result;
    for (int index : indices)
    {
        result.append(index);
        if (index < 0 || index >= m_profile.controls.size())
        {
            continue;
        }
        const KeymapGestureMeta& gesture = m_profile.controls.at(index).gesture;
        if (!gesture.isValid())
        {
            continue;
        }
        // 组合手势作为整体选中/移动/删除，避免两个滑动被拆散。
        for (int i = 0; i < m_profile.controls.size(); ++i)
        {
            if (m_profile.controls.at(i).gesture.sameGroup(gesture) && !result.contains(i))
            {
                result.append(i);
            }
        }
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

bool KeymapCanvas::selectionIsGestureGroup() const
{
    if (m_selectedIndices.size() < 2)
    {
        return false;
    }
    const KeymapGestureMeta& gesture = m_profile.controls.at(m_selectedIndices.first()).gesture;
    if (!gesture.isValid())
    {
        return false;
    }
    for (int index : m_selectedIndices)
    {
        if (!m_profile.controls.at(index).gesture.sameGroup(gesture))
        {
            return false;
        }
    }
    return true;
}

void KeymapCanvas::setSelectedIndex(int index)
{
    const int bounded = (index >= 0 && index < m_profile.controls.size()) ? index : -1;
    if (bounded < 0)
    {
        setSelectedIndices({});
        return;
    }
    QList<int> expanded = gestureGroupIndices(bounded);
    if (expanded.isEmpty())
    {
        expanded.append(bounded);
    }
    std::sort(expanded.begin(), expanded.end());
    if (expanded == m_selectedIndices)
    {
        return;
    }
    m_selectedIndices = expanded;
    update();
    emit selectionChanged(selectedIndex());
}

void KeymapCanvas::setSelectedIndices(const QList<int>& indices)
{
    QList<int> filtered;
    for (int index : indices)
    {
        if (index >= 0 && index < m_profile.controls.size() && !filtered.contains(index))
        {
            filtered.append(index);
        }
    }
    filtered = expandGestureSelection(filtered);
    if (filtered == m_selectedIndices)
    {
        return;
    }
    m_selectedIndices = filtered;
    update();
    emit selectionChanged(selectedIndex());
}

void KeymapCanvas::selectAll()
{
    QList<int> all;
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        all.append(i);
    }
    setSelectedIndices(all);
}

int KeymapCanvas::addControl(KeymapControl::Type type)
{
    KeymapControl control;
    control.type = type;
    switch (type)
    {
    case KeymapControl::Type::Tap:
        control.x = 0.5;
        control.y = 0.5;
        control.radius = 0.045;
        control.key = QStringLiteral("F");
        break;
    case KeymapControl::Type::Swipe:
        control.x = 0.40;
        control.y = 0.55;
        control.toX = 0.60;
        control.toY = 0.55;
        control.duration = 150;
        control.key = QStringLiteral("E");
        break;
    case KeymapControl::Type::Joystick:
        control.x = 0.18;
        control.y = 0.76;
        control.radius = 0.14;
        control.keys = defaultJoystickKeys();
        break;
    case KeymapControl::Type::Look:
        control.x = 0.72;
        control.y = 0.42;
        control.radius = 0.22;
        control.sensitivity = 1.0;
        break;
    }
    m_profile.controls.append(control);
    const int index = m_profile.controls.size() - 1;
    setSelectedIndex(index);
    update();
    emit profileChanged();
    return index;
}

int KeymapCanvas::addPinchGesture(bool inward)
{
    const QString group = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const double y = 0.55;
    const double outer = 0.34;
    const double inner = 0.46;
    const auto makeFinger = [&](int finger, double startX, double endX) {
        KeymapControl control;
        control.type = KeymapControl::Type::Swipe;
        control.x = startX;
        control.y = y;
        control.toX = endX;
        control.toY = y;
        control.duration = 150;
        control.key = QStringLiteral("E");
        control.gesture.kind = QStringLiteral("pinch");
        control.gesture.group = group;
        control.gesture.finger = finger;
        return control;
    };
    const int first = m_profile.controls.size();
    if (inward)
    {
        m_profile.controls.append(makeFinger(0, outer, inner));
        m_profile.controls.append(makeFinger(1, 1.0 - outer, 1.0 - inner));
    }
    else
    {
        m_profile.controls.append(makeFinger(0, inner, outer));
        m_profile.controls.append(makeFinger(1, 1.0 - inner, 1.0 - outer));
    }
    setSelectedIndices({first, first + 1});
    update();
    emit profileChanged();
    return first;
}

bool KeymapCanvas::setControl(int index, const KeymapControl& control)
{
    if (index < 0 || index >= m_profile.controls.size())
    {
        return false;
    }
    KeymapControl updated = control;
    updated.x = qBound(0.0, updated.x, 1.0);
    updated.y = qBound(0.0, updated.y, 1.0);
    updated.toX = qBound(0.0, updated.toX, 1.0);
    updated.toY = qBound(0.0, updated.toY, 1.0);
    updated.radius = qBound(0.01, updated.radius, 1.0);
    updated.sensitivity = qBound(0.05, updated.sensitivity, 20.0);
    updated.opacity = qBound(0.01, updated.opacity, 1.0);
    updated.duration = qBound(0, updated.duration, 2000);
    m_profile.controls[index] = updated;
    update();
    emit profileChanged();
    return true;
}

bool KeymapCanvas::setControls(const QList<int>& indices, const QList<KeymapControl>& controls)
{
    if (indices.size() != controls.size() || indices.isEmpty())
    {
        return false;
    }
    for (int i = 0; i < indices.size(); ++i)
    {
        const int index = indices.at(i);
        if (index < 0 || index >= m_profile.controls.size())
        {
            return false;
        }
    }
    for (int i = 0; i < indices.size(); ++i)
    {
        KeymapControl updated = controls.at(i);
        updated.x = qBound(0.0, updated.x, 1.0);
        updated.y = qBound(0.0, updated.y, 1.0);
        updated.toX = qBound(0.0, updated.toX, 1.0);
        updated.toY = qBound(0.0, updated.toY, 1.0);
        updated.radius = qBound(0.01, updated.radius, 1.0);
        updated.sensitivity = qBound(0.05, updated.sensitivity, 20.0);
        updated.opacity = qBound(0.01, updated.opacity, 1.0);
        updated.duration = qBound(0, updated.duration, 2000);
        m_profile.controls[indices.at(i)] = updated;
    }
    update();
    emit profileChanged();
    return true;
}

bool KeymapCanvas::removeSelected()
{
    if (m_selectedIndices.isEmpty())
    {
        return false;
    }
    if (m_capturing)
    {
        cancelKeyCapture();
    }
    QList<int> descending = m_selectedIndices;
    std::sort(descending.begin(), descending.end(), [](int a, int b) { return a > b; });
    for (int index : descending)
    {
        if (index >= 0 && index < m_profile.controls.size())
        {
            m_profile.controls.removeAt(index);
        }
    }
    m_selectedIndices.clear();
    m_dragMode = DragMode::None;
    m_dragIndex = -1;
    m_resizeHandle = ResizeHandle::None;
    update();
    emit selectionChanged(-1);
    emit profileChanged();
    return true;
}

QRectF KeymapCanvas::snapshotRect() const
{
    const QSizeF imageSize = m_snapshot.isNull()
        ? QSizeF(16.0, 9.0)
        : QSizeF(m_snapshot.size());
    if (imageSize.isEmpty())
    {
        return {};
    }
    QRectF available = QRectF(rect()).adjusted(12.0, 12.0, -12.0, -12.0);
    if (available.width() <= 1.0 || available.height() <= 1.0)
    {
        return {};
    }
    QSizeF scaled = imageSize;
    scaled.scale(available.size(), Qt::KeepAspectRatio);
    QRectF frame(QPointF(0.0, 0.0), scaled);
    frame.moveCenter(available.center());
    return frame;
}

QPointF KeymapCanvas::frameToWidget(double x, double y) const
{
    const QRectF frame = snapshotRect();
    if (frame.isEmpty())
    {
        return {};
    }
    return QPointF(frame.left() + x * frame.width(), frame.top() + y * frame.height());
}

QPointF KeymapCanvas::widgetToNormalized(const QPointF& widgetPos) const
{
    const QRectF frame = snapshotRect();
    if (frame.isEmpty() || frame.width() <= 0.0 || frame.height() <= 0.0)
    {
        return QPointF(0.5, 0.5);
    }
    const double x = qBound(0.0, (widgetPos.x() - frame.left()) / frame.width(), 1.0);
    const double y = qBound(0.0, (widgetPos.y() - frame.top()) / frame.height(), 1.0);
    return QPointF(x, y);
}

double KeymapCanvas::minimumVisualRadius(const KeymapControl& control) const
{
    switch (control.type)
    {
    case KeymapControl::Type::Tap: return 14.0;
    case KeymapControl::Type::Swipe: return 18.0;
    case KeymapControl::Type::Joystick: return 28.0;
    case KeymapControl::Type::Look: return 28.0;
    }
    return 18.0;
}

double KeymapCanvas::visualRadius(const KeymapControl& control) const
{
    const QRectF frame = snapshotRect();
    const double frameHeight = frame.isEmpty() ? 360.0 : frame.height();
    if (control.type == KeymapControl::Type::Swipe)
    {
        return qMax(minimumVisualRadius(control), frameHeight * 0.040);
    }
    return qMax(minimumVisualRadius(control), control.radius * frameHeight);
}

double KeymapCanvas::visualRadiusAt(const KeymapControl& control, int index) const
{
    Q_UNUSED(index);
    return visualRadius(control);
}

QRectF KeymapCanvas::controlBounds(int index) const
{
    if (index < 0 || index >= m_profile.controls.size())
    {
        return {};
    }
    const KeymapControl& control = m_profile.controls.at(index);
    const double radius = visualRadiusAt(control, index);
    const QPointF center = frameToWidget(control.x, control.y);
    if (control.type != KeymapControl::Type::Swipe)
    {
        return QRectF(center.x() - radius, center.y() - radius, radius * 2.0, radius * 2.0);
    }
    const QPointF end = frameToWidget(control.toX, control.toY);
    return QRectF(QPointF(qMin(center.x(), end.x()) - radius, qMin(center.y(), end.y()) - radius),
                  QPointF(qMax(center.x(), end.x()) + radius, qMax(center.y(), end.y()) + radius));
}

QRectF KeymapCanvas::selectionBounds(int index) const
{
    return controlBounds(index);
}

QPointF KeymapCanvas::handleCenter(const QRectF& bounds, ResizeHandle handle) const
{
    const qreal midX = bounds.center().x();
    const qreal midY = bounds.center().y();
    switch (handle)
    {
    case ResizeHandle::TopLeft: return bounds.topLeft();
    case ResizeHandle::Top: return QPointF(midX, bounds.top());
    case ResizeHandle::TopRight: return bounds.topRight();
    case ResizeHandle::Right: return QPointF(bounds.right(), midY);
    case ResizeHandle::BottomRight: return bounds.bottomRight();
    case ResizeHandle::Bottom: return QPointF(midX, bounds.bottom());
    case ResizeHandle::BottomLeft: return bounds.bottomLeft();
    case ResizeHandle::Left: return QPointF(bounds.left(), midY);
    case ResizeHandle::None: break;
    }
    return {};
}

Qt::CursorShape KeymapCanvas::cursorForResizeHandle(ResizeHandle handle) const
{
    switch (handle)
    {
    case ResizeHandle::TopLeft:
    case ResizeHandle::BottomRight:
        return Qt::SizeFDiagCursor;
    case ResizeHandle::TopRight:
    case ResizeHandle::BottomLeft:
        return Qt::SizeBDiagCursor;
    case ResizeHandle::Left:
    case ResizeHandle::Right:
        return Qt::SizeHorCursor;
    case ResizeHandle::Top:
    case ResizeHandle::Bottom:
        return Qt::SizeVerCursor;
    case ResizeHandle::None:
        break;
    }
    return Qt::ArrowCursor;
}

KeymapCanvas::ResizeHandle KeymapCanvas::hitTestHandle(const QPointF& pos) const
{
    if (m_selectedIndices.size() != 1)
    {
        return ResizeHandle::None;
    }
    const int selected = m_selectedIndices.first();
    if (selected < 0 || selected >= m_profile.controls.size())
    {
        return ResizeHandle::None;
    }
    const QRectF bounds = selectionBounds(selected);
    if (bounds.isEmpty())
    {
        return ResizeHandle::None;
    }
    constexpr qreal kHitRadius = 9.0;
    ResizeHandle best = ResizeHandle::None;
    qreal bestDistance = kHitRadius + 1.0;
    for (int i = 0; i < 8; ++i)
    {
        const ResizeHandle handle = static_cast<ResizeHandle>(i);
        const qreal distance = QLineF(pos, handleCenter(bounds, handle)).length();
        if (distance <= kHitRadius && distance < bestDistance)
        {
            bestDistance = distance;
            best = handle;
        }
    }
    return best;
}

KeymapCanvas::Hit KeymapCanvas::hitTest(const QPointF& pos) const
{
    const QRectF frame = snapshotRect();
    if (frame.isEmpty())
    {
        return {};
    }
    for (int i = m_profile.controls.size() - 1; i >= 0; --i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        const QPointF start = frameToWidget(control.x, control.y);
        const double radius = visualRadiusAt(control, i);
        if (control.type == KeymapControl::Type::Swipe)
        {
            const QPointF end = frameToWidget(control.toX, control.toY);
            if (QLineF(pos, end).length() <= qMax(12.0, radius * 0.7))
            {
                return {i, DragMode::SwipeEnd, ResizeHandle::None};
            }
            if (QLineF(pos, start).length() <= radius
                || pointSegmentDistance(pos, start, end) <= 8.0)
            {
                return {i, DragMode::Move, ResizeHandle::None};
            }
        }
        else if (QLineF(pos, start).length() <= radius)
        {
            return {i, DragMode::Move, ResizeHandle::None};
        }
    }
    return {};
}

void KeymapCanvas::snapPoint(double x, double y, int skipIndex,
                             double* outX, double* outY, bool* snappedX, bool* snappedY) const
{
    const QRectF frame = snapshotRect();
    const double thresholdX = frame.width() > 0.0 ? 8.0 / frame.width() : 0.015;
    const double thresholdY = frame.height() > 0.0 ? 8.0 / frame.height() : 0.015;

    QList<double> xCandidates{qBound(0.0, 0.02, 1.0), 0.5, qBound(0.0, 0.98, 1.0)};
    QList<double> yCandidates{qBound(0.0, 0.02, 1.0), 0.5, qBound(0.0, 0.98, 1.0)};
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        if (i == skipIndex)
        {
            continue;
        }
        const KeymapControl& other = m_profile.controls.at(i);
        xCandidates.append(other.x);
        yCandidates.append(other.y);
    }

    double resultX = qBound(0.02, x, 0.98);
    double resultY = qBound(0.02, y, 0.98);
    double bestX = thresholdX;
    double bestY = thresholdY;
    bool foundX = false;
    bool foundY = false;
    for (const double candidate : xCandidates)
    {
        const double distance = qAbs(x - candidate);
        if (distance <= bestX)
        {
            bestX = distance;
            resultX = candidate;
            foundX = true;
        }
    }
    for (const double candidate : yCandidates)
    {
        const double distance = qAbs(y - candidate);
        if (distance <= bestY)
        {
            bestY = distance;
            resultY = candidate;
            foundY = true;
        }
    }
    if (outX)
    {
        *outX = resultX;
    }
    if (outY)
    {
        *outY = resultY;
    }
    if (snappedX)
    {
        *snappedX = foundX;
    }
    if (snappedY)
    {
        *snappedY = foundY;
    }
}

void KeymapCanvas::clampCenter(double* x, double* y) const
{
    if (x)
    {
        *x = qBound(0.02, *x, 0.98);
    }
    if (y)
    {
        *y = qBound(0.02, *y, 0.98);
    }
}

void KeymapCanvas::drawLabel(QPainter& painter, const QPointF& center, const QString& text) const
{
    if (text.isEmpty())
    {
        return;
    }
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(10);
    painter.save();
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    QRectF box = metrics.boundingRect(text).adjusted(-5.0, -2.0, 5.0, 2.0);
    box.moveCenter(center);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 190));
    painter.drawRoundedRect(box, 4.0, 4.0);
    painter.setPen(Qt::white);
    painter.drawText(box, Qt::AlignCenter, text);
    painter.restore();
}

void KeymapCanvas::drawControl(QPainter& painter, const QRectF& frame, const KeymapControl& control,
                               bool selected, double radius) const
{
    Q_UNUSED(frame);
    painter.save();
    painter.setOpacity(qBound(0.05, control.opacity, 1.0));
    const QPointF center = frameToWidget(control.x, control.y);
    const QColor accent = selected ? QColor(255, 176, 32) : QColor(0, 153, 255);
    QColor fill = accent;
    fill.setAlpha(selected ? 105 : 75);
    QPen border(accent, selected ? 3.0 : 2.0);
    painter.setRenderHint(QPainter::Antialiasing, true);

    switch (control.type)
    {
    case KeymapControl::Type::Tap:
        painter.setPen(border);
        painter.setBrush(fill);
        painter.drawEllipse(center, radius, radius);
        painter.setBrush(accent);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(center, qMax(3.0, radius * 0.16), qMax(3.0, radius * 0.16));
        if (control.showHint)
        {
            drawLabel(painter, QPointF(center.x() + radius, center.y() + radius), control.keySummary());
        }
        break;
    case KeymapControl::Type::Swipe:
    {
        const QPointF end = frameToWidget(control.toX, control.toY);
        painter.setPen(QPen(accent, selected ? 3.5 : 2.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(center, end);
        // arrow head
        const double angle = qAtan2(end.y() - center.y(), end.x() - center.x());
        const double head = qMax(9.0, radius * 0.55);
        const QPointF left = end - QPointF(qCos(angle - 0.5) * head, qSin(angle - 0.5) * head);
        const QPointF right = end - QPointF(qCos(angle + 0.5) * head, qSin(angle + 0.5) * head);
        painter.setBrush(accent);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF({end, left, right}));
        painter.setPen(border);
        painter.setBrush(fill);
        painter.drawEllipse(center, radius, radius);
        painter.setBrush(QColor(0, 0, 0, 140));
        painter.setPen(border);
        const double endRadius = qMax(7.0, radius * 0.38);
        painter.drawEllipse(end, endRadius, endRadius);
        if (control.showHint)
        {
            drawLabel(painter, QPointF(qMax(center.x() + radius, end.x() + endRadius),
                                       qMax(center.y() + radius, end.y() + endRadius)),
                      control.keySummary());
        }
        break;
    }
    case KeymapControl::Type::Joystick:
    {
        painter.setPen(border);
        painter.setBrush(fill);
        painter.drawEllipse(center, radius, radius);
        // 小圈是方向键按下时的起点轨迹，不再从正中心起笔。
        const double startRadius = qMax(3.0, radius * kJoystickStartFraction);
        painter.setPen(QPen(accent, 1.5));
        painter.setBrush(QColor(0, 0, 0, 90));
        painter.drawEllipse(center, startRadius, startRadius);
        painter.setPen(QPen(accent, 1.5));
        painter.drawLine(QPointF(center.x(), center.y() - radius * 0.78),
                         QPointF(center.x(), center.y() - radius * 0.62));
        painter.drawLine(QPointF(center.x(), center.y() + radius * 0.62),
                         QPointF(center.x(), center.y() + radius * 0.78));
        painter.drawLine(QPointF(center.x() - radius * 0.78, center.y()),
                         QPointF(center.x() - radius * 0.62, center.y()));
        painter.drawLine(QPointF(center.x() + radius * 0.62, center.y()),
                         QPointF(center.x() + radius * 0.78, center.y()));
        if (control.showHint)
        {
            drawLabel(painter, QPointF(center.x() + radius, center.y() + radius), control.keySummary());
        }
        break;
    }
    case KeymapControl::Type::Look:
        painter.setPen(QPen(accent, selected ? 3.0 : 2.0, Qt::DashLine));
        painter.setBrush(fill);
        painter.drawEllipse(center, radius, radius);
        painter.setPen(QPen(accent, 1.5));
        painter.drawLine(QPointF(center.x() - radius * 0.55, center.y()),
                         QPointF(center.x() + radius * 0.55, center.y()));
        painter.drawLine(QPointF(center.x(), center.y() - radius * 0.55),
                         QPointF(center.x(), center.y() + radius * 0.55));
        if (control.showHint)
        {
            drawLabel(painter, QPointF(center.x() + radius, center.y() + radius), control.keySummary());
        }
        break;
    }
    painter.restore();
}

void KeymapCanvas::drawSelectionFrame(QPainter& painter, int index, bool withHandles) const
{
    const QRectF bounds = selectionBounds(index);
    if (bounds.isEmpty())
    {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(0, 0, 0, 160), 2.4, Qt::DashLine));
    painter.drawRect(bounds);
    painter.setPen(QPen(QColor(255, 255, 255, 235), 1.2, Qt::DashLine));
    painter.drawRect(bounds);

    if (withHandles)
    {
        constexpr qreal kHandleSize = 9.0;
        painter.setPen(QPen(QColor(24, 24, 24, 230), 1.2));
        painter.setBrush(QColor(250, 250, 250));
        for (int i = 0; i < 8; ++i)
        {
            const QPointF center = handleCenter(bounds, static_cast<ResizeHandle>(i));
            const QRectF handle(center.x() - kHandleSize / 2.0, center.y() - kHandleSize / 2.0,
                                kHandleSize, kHandleSize);
            painter.drawRect(handle);
        }
    }
    painter.restore();
}

QRectF KeymapCanvas::marqueeRect() const
{
    return QRectF(m_marqueeStart, m_marqueeCurrent).normalized();
}

QList<int> KeymapCanvas::containedIndices(const QRectF& rect) const
{
    QList<int> result;
    if (rect.width() <= 0.0 && rect.height() <= 0.0)
    {
        return result;
    }
    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const QRectF bounds = controlBounds(i);
        if (!bounds.isEmpty() && rect.contains(bounds))
        {
            result.append(i);
        }
    }
    return expandGestureSelection(result);
}

void KeymapCanvas::showTransientHint(const QString& text, const QPointF& anchor)
{
    m_overlayHint = text;
    m_overlayHintAnchor = anchor;
    m_overlayHintVisible = true;
    if (m_overlayHintTimer)
    {
        m_overlayHintTimer->start(1500);
    }
    update();
}

void KeymapCanvas::drawOverlayHint(QPainter& painter) const
{
    if (!m_overlayHintVisible || m_overlayHint.isEmpty())
    {
        return;
    }
    QFont font = painter.font();
    font.setPixelSize(12);
    painter.save();
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    const QRectF textRect = metrics.boundingRect(m_overlayHint);
    const QSizeF bubbleSize(textRect.width() + 20.0, textRect.height() + 12.0);
    // 选中数量提示固定显示在整个编辑区域的左上角，不跟随选区/框选起点移动。
    QPointF topLeft(qBound(6.0, 12.0, qMax(6.0, width() - bubbleSize.width() - 6.0)),
                    qBound(6.0, 12.0, qMax(6.0, height() - bubbleSize.height() - 6.0)));
    const QRectF bubble(topLeft, bubbleSize);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(255, 255, 255, 60), 1.0));
    painter.setBrush(QColor(20, 22, 26, 225));
    painter.drawRoundedRect(bubble, 7.0, 7.0);
    painter.setPen(QColor(245, 247, 250, 245));
    painter.drawText(bubble, Qt::AlignCenter, m_overlayHint);
    painter.restore();
}

void KeymapCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.fillRect(rect(), QColor(16, 18, 22));

    const QRectF frame = snapshotRect();
    if (frame.isEmpty())
    {
        return;
    }

    if (m_snapshot.isNull())
    {
        painter.fillRect(frame, QColor(34, 37, 43));
        painter.setPen(QColor(165, 170, 180));
        painter.drawText(frame, Qt::AlignCenter,
                         QCoreApplication::translate("rs4a", "暂无画面快照\n仍可放置控件，位置按 16:9 参考画布保存"));
    }
    else
    {
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(frame, m_snapshot);
    }

    painter.setPen(QPen(QColor(255, 255, 255, 55), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(frame.adjusted(0.5, 0.5, -0.5, -0.5));

    painter.setPen(QPen(QColor(255, 255, 255, 32), 1.0, Qt::DashLine));
    painter.drawLine(QPointF(frame.center().x(), frame.top()),
                     QPointF(frame.center().x(), frame.bottom()));
    painter.drawLine(QPointF(frame.left(), frame.center().y()),
                     QPointF(frame.right(), frame.center().y()));

    for (int i = 0; i < m_profile.controls.size(); ++i)
    {
        const KeymapControl& control = m_profile.controls.at(i);
        drawControl(painter, frame, control, isSelected(i), visualRadiusAt(control, i));
    }

    if (m_showGuideX)
    {
        const qreal x = frame.left() + m_guideX * frame.width();
        painter.setPen(QPen(QColor(255, 64, 180), 1.0, Qt::DashLine));
        painter.drawLine(QPointF(x, frame.top()), QPointF(x, frame.bottom()));
    }
    if (m_showGuideY)
    {
        const qreal y = frame.top() + m_guideY * frame.height();
        painter.setPen(QPen(QColor(255, 64, 180), 1.0, Qt::DashLine));
        painter.drawLine(QPointF(frame.left(), y), QPointF(frame.right(), y));
    }

    const bool singleSelection = m_selectedIndices.size() == 1;
    for (int index : m_selectedIndices)
    {
        if (index >= 0 && index < m_profile.controls.size())
        {
            drawSelectionFrame(painter, index, singleSelection);
        }
    }

    if (m_marqueeActive)
    {
        const QRectF band = marqueeRect();
        if (band.width() > 1.0 || band.height() > 1.0)
        {
            painter.save();
            painter.setPen(QPen(QColor(0, 0, 0, 140), 2.0, Qt::DashLine));
            painter.setBrush(QColor(0, 153, 255, 42));
            painter.drawRect(band);
            painter.setPen(QPen(QColor(255, 255, 255, 230), 1.2, Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(band);
            painter.restore();
        }
    }

    drawOverlayHint(painter);
}

void KeymapCanvas::mousePressEvent(QMouseEvent* event)
{
    if (m_capturing)
    {
        const QString name = KeymapKeys::mouseButtonName(event->button());
        if (!name.isEmpty())
        {
            m_captureModifierKey = -1;
            m_captureModifierDirty = false;
            m_captureModifierMulti = false;
            acceptCapturedKey(KeymapKeys::withModifiers(name, event->modifiers()));
            event->accept();
            return;
        }
    }
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    const QPointF pos = event->position();
    if (m_overlayHintTimer)
    {
        m_overlayHintTimer->stop();
    }
    m_overlayHintVisible = false;
    const ResizeHandle handle = hitTestHandle(pos);
    if (handle != ResizeHandle::None && m_selectedIndices.size() == 1)
    {
        const int selected = m_selectedIndices.first();
        if (selected >= 0 && selected < m_profile.controls.size())
        {
            const KeymapControl& control = m_profile.controls.at(selected);
            m_dragIndex = selected;
            m_dragMode = DragMode::Resize;
            m_resizeHandle = handle;
            m_dragStartNorm = widgetToNormalized(pos);
            m_dragInitialX = control.x;
            m_dragInitialY = control.y;
            m_dragInitialToX = control.toX;
            m_dragInitialToY = control.toY;
            m_dragInitialRadius = control.radius;
            m_dragSelection.clear();
            m_dragInitialControls.clear();
            m_showGuideX = false;
            m_showGuideY = false;
            setCursor(cursorForResizeHandle(handle));
            update();
            event->accept();
            return;
        }
    }
    const Hit hit = hitTest(pos);
    if (hit.index < 0)
    {
        // 空白处按下：开始框选。只有被矩形完整包围的控件才会被选中。
        m_marqueeActive = true;
        m_marqueeStart = pos;
        m_marqueeCurrent = pos;
        m_dragMode = DragMode::None;
        m_dragIndex = -1;
        m_dragSelection.clear();
        m_dragInitialControls.clear();
        setSelectedIndices({});
        m_overlayHint = QCoreApplication::translate("rs4a", "选中: 0");
        m_overlayHintAnchor = pos;
        m_overlayHintVisible = true;
        setCursor(Qt::CrossCursor);
        update();
        event->accept();
        return;
    }

    if (hit.mode == DragMode::Move)
    {
        if (!isSelected(hit.index))
        {
            setSelectedIndex(hit.index);
        }
    }
    else
    {
        setSelectedIndex(hit.index);
    }
    const KeymapControl& control = m_profile.controls.at(hit.index);
    m_dragIndex = hit.index;
    m_dragMode = hit.mode;
    m_resizeHandle = ResizeHandle::None;
    m_dragStartNorm = widgetToNormalized(pos);
    m_dragInitialX = control.x;
    m_dragInitialY = control.y;
    m_dragInitialToX = control.toX;
    m_dragInitialToY = control.toY;
    m_dragInitialRadius = control.radius;
    m_dragSelection.clear();
    m_dragInitialControls.clear();
    if (m_dragMode == DragMode::Move)
    {
        m_dragSelection = m_selectedIndices;
        for (int index : m_dragSelection)
        {
            if (index >= 0 && index < m_profile.controls.size())
            {
                m_dragInitialControls.append(m_profile.controls.at(index));
            }
        }
    }
    m_showGuideX = false;
    m_showGuideY = false;
    setCursor(Qt::ClosedHandCursor);
    update();
    event->accept();
}

void KeymapCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (m_capturing)
    {
        event->accept();
        return;
    }
    const QPointF pos = event->position();
    if (m_marqueeActive)
    {
        m_marqueeCurrent = pos;
        const int count = containedIndices(marqueeRect()).size();
        m_overlayHint = QCoreApplication::translate("rs4a", "选中: %1").arg(count);
        m_overlayHintAnchor = m_marqueeStart;
        m_overlayHintVisible = true;
        if (m_overlayHintTimer)
        {
            m_overlayHintTimer->stop();
        }
        update();
        event->accept();
        return;
    }
    if (m_dragMode == DragMode::None || m_dragIndex < 0
        || m_dragIndex >= m_profile.controls.size())
    {
        const ResizeHandle hoverHandle = hitTestHandle(pos);
        if (hoverHandle != ResizeHandle::None)
        {
            setCursor(cursorForResizeHandle(hoverHandle));
        }
        else
        {
            const Hit hit = hitTest(pos);
            setCursor(hit.index >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
        }
        QWidget::mouseMoveEvent(event);
        return;
    }

    KeymapControl& control = m_profile.controls[m_dragIndex];
    const QPointF normalized = widgetToNormalized(pos);
    if (m_dragMode == DragMode::Resize)
    {
        m_showGuideX = false;
        m_showGuideY = false;
        if (control.type == KeymapControl::Type::Swipe)
        {
            const QPointF delta = normalized - m_dragStartNorm;
            const double dx = delta.x();
            const double dy = delta.y();
            double x = m_dragInitialX;
            double y = m_dragInitialY;
            double toX = m_dragInitialToX;
            double toY = m_dragInitialToY;
            const bool left = m_resizeHandle == ResizeHandle::Left
                || m_resizeHandle == ResizeHandle::TopLeft
                || m_resizeHandle == ResizeHandle::BottomLeft;
            const bool right = m_resizeHandle == ResizeHandle::Right
                || m_resizeHandle == ResizeHandle::TopRight
                || m_resizeHandle == ResizeHandle::BottomRight;
            const bool top = m_resizeHandle == ResizeHandle::Top
                || m_resizeHandle == ResizeHandle::TopLeft
                || m_resizeHandle == ResizeHandle::TopRight;
            const bool bottom = m_resizeHandle == ResizeHandle::Bottom
                || m_resizeHandle == ResizeHandle::BottomLeft
                || m_resizeHandle == ResizeHandle::BottomRight;
            const bool sameX = qAbs(m_dragInitialX - m_dragInitialToX) < 1e-6;
            const bool sameY = qAbs(m_dragInitialY - m_dragInitialToY) < 1e-6;
            if (left || right)
            {
                if (sameX)
                {
                    x += dx;
                    toX += dx;
                }
                else if ((left && m_dragInitialX < m_dragInitialToX)
                         || (right && m_dragInitialX > m_dragInitialToX))
                {
                    x += dx;
                }
                else
                {
                    toX += dx;
                }
            }
            if (top || bottom)
            {
                if (sameY)
                {
                    y += dy;
                    toY += dy;
                }
                else if ((top && m_dragInitialY < m_dragInitialToY)
                         || (bottom && m_dragInitialY > m_dragInitialToY))
                {
                    y += dy;
                }
                else
                {
                    toY += dy;
                }
            }
            control.x = qBound(0.02, x, 0.98);
            control.y = qBound(0.02, y, 0.98);
            control.toX = qBound(0.02, toX, 0.98);
            control.toY = qBound(0.02, toY, 0.98);
            const QSize frameSize = framePixelSize();
            control.syncMetricsFromNormalized(frameSize.width(), frameSize.height());
        }
        else
        {
            const QRectF frame = snapshotRect();
            const double frameHeight = qMax(1.0, frame.height());
            const QPointF center = frameToWidget(m_dragInitialX, m_dragInitialY);
            const double dx = qAbs(pos.x() - center.x());
            const double dy = qAbs(pos.y() - center.y());
            const bool horizontal = m_resizeHandle == ResizeHandle::Left
                || m_resizeHandle == ResizeHandle::Right
                || m_resizeHandle == ResizeHandle::TopLeft
                || m_resizeHandle == ResizeHandle::TopRight
                || m_resizeHandle == ResizeHandle::BottomLeft
                || m_resizeHandle == ResizeHandle::BottomRight;
            const bool vertical = m_resizeHandle == ResizeHandle::Top
                || m_resizeHandle == ResizeHandle::Bottom
                || m_resizeHandle == ResizeHandle::TopLeft
                || m_resizeHandle == ResizeHandle::TopRight
                || m_resizeHandle == ResizeHandle::BottomLeft
                || m_resizeHandle == ResizeHandle::BottomRight;
            double pixels = 0.0;
            if (horizontal && vertical)
            {
                pixels = qMax(dx, dy);
            }
            else if (horizontal)
            {
                pixels = dx;
            }
            else
            {
                pixels = dy;
            }
            const double radius = qMax(minimumVisualRadius(control), pixels) / frameHeight;
            control.radius = qBound(0.01, radius, 1.0);
            const QSize pixelFrame = framePixelSize();
            control.syncMetricsFromNormalized(pixelFrame.width(), pixelFrame.height());
        }
        update();
        emit profileChanged();
        event->accept();
        return;
    }

    if (control.type == KeymapControl::Type::Swipe && m_dragMode == DragMode::SwipeEnd)
    {
        double snappedX = normalized.x();
        double snappedY = normalized.y();
        bool guidedX = false;
        bool guidedY = false;
        snapPoint(snappedX, snappedY, m_dragIndex, &snappedX, &snappedY, &guidedX, &guidedY);
        control.toX = snappedX;
        control.toY = snappedY;
        {
            const QSize pixelFrame = framePixelSize();
            control.syncMetricsFromNormalized(pixelFrame.width(), pixelFrame.height());
        }
        m_guideX = snappedX;
        m_guideY = snappedY;
        m_showGuideX = guidedX;
        m_showGuideY = guidedY;
    }
    else
    {
        const QPointF delta = normalized - m_dragStartNorm;
        if (m_dragSelection.size() > 1
            && m_dragInitialControls.size() == m_dragSelection.size())
        {
            // 多选整体移动：保持各控件相对位置。
            for (int k = 0; k < m_dragSelection.size(); ++k)
            {
                const int index = m_dragSelection.at(k);
                if (index < 0 || index >= m_profile.controls.size())
                {
                    continue;
                }
                const KeymapControl& initial = m_dragInitialControls.at(k);
                KeymapControl& current = m_profile.controls[index];
                current.x = qBound(0.02, initial.x + delta.x(), 0.98);
                current.y = qBound(0.02, initial.y + delta.y(), 0.98);
                if (initial.type == KeymapControl::Type::Swipe)
                {
                    current.toX = qBound(0.02, initial.toX + delta.x(), 0.98);
                    current.toY = qBound(0.02, initial.toY + delta.y(), 0.98);
                }
                const QSize pixelFrame = framePixelSize();
                current.syncMetricsFromNormalized(pixelFrame.width(), pixelFrame.height());
            }
            m_showGuideX = false;
            m_showGuideY = false;
        }
        else
        {
            double targetX = m_dragInitialX + delta.x();
            double targetY = m_dragInitialY + delta.y();
            double snappedX = targetX;
            double snappedY = targetY;
            bool guidedX = false;
            bool guidedY = false;
            snapPoint(targetX, targetY, m_dragIndex, &snappedX, &snappedY, &guidedX, &guidedY);
            clampCenter(&snappedX, &snappedY);
            if (control.type == KeymapControl::Type::Swipe)
            {
                const double appliedX = snappedX - m_dragInitialX;
                const double appliedY = snappedY - m_dragInitialY;
                control.x = snappedX;
                control.y = snappedY;
                control.toX = qBound(0.02, m_dragInitialToX + appliedX, 0.98);
                control.toY = qBound(0.02, m_dragInitialToY + appliedY, 0.98);
            }
            else
            {
                control.x = snappedX;
                control.y = snappedY;
            }
            {
                const QSize pixelFrame = framePixelSize();
                control.syncMetricsFromNormalized(pixelFrame.width(), pixelFrame.height());
            }
            m_guideX = snappedX;
            m_guideY = snappedY;
            m_showGuideX = guidedX;
            m_showGuideY = guidedY;
        }
    }
    update();
    emit profileChanged();
    event->accept();
}

void KeymapCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_marqueeActive)
    {
        m_marqueeCurrent = event->position();
        const QRectF band = marqueeRect();
        const bool dragged = QLineF(m_marqueeStart, m_marqueeCurrent).length() > 3.0;
        m_marqueeActive = false;
        unsetCursor();
        if (dragged)
        {
            const QList<int> inside = containedIndices(band);
            setSelectedIndices(inside);
            showTransientHint(QCoreApplication::translate("rs4a", "选中: %1").arg(inside.size()), m_marqueeStart);
            emit statusMessage(QCoreApplication::translate("rs4a", "选中: %1").arg(inside.size()));
        }
        else
        {
            setSelectedIndices({});
            showTransientHint(QCoreApplication::translate("rs4a", "选中: 0"), m_marqueeStart);
        }
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && m_dragIndex >= 0)
    {
        m_dragIndex = -1;
        m_dragMode = DragMode::None;
        m_resizeHandle = ResizeHandle::None;
        m_dragSelection.clear();
        m_dragInitialControls.clear();
        m_showGuideX = false;
        m_showGuideY = false;
        unsetCursor();
        update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void KeymapCanvas::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }
    if (hitTestHandle(event->position()) != ResizeHandle::None)
    {
        event->accept();
        return;
    }
    const Hit hit = hitTest(event->position());
    if (hit.index >= 0)
    {
        setSelectedIndex(hit.index);
        beginKeyCapture(m_selectedIndices);
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void KeymapCanvas::wheelEvent(QWheelEvent* event)
{
    if (m_capturing && handleCaptureWheel(event))
    {
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void KeymapCanvas::beginKeyCapture(int index)
{
    beginKeyCapture(QList<int>{index});
}

void KeymapCanvas::beginKeyCapture(const QList<int>& indices)
{
    QList<int> targets;
    for (int index : expandGestureSelection(indices))
    {
        if (index >= 0 && index < m_profile.controls.size() && !targets.contains(index))
        {
            targets.append(index);
        }
    }
    if (targets.isEmpty())
    {
        return;
    }
    std::sort(targets.begin(), targets.end());
    if (m_capturing)
    {
        releaseKeyboard();
        releaseMouse();
    }
    if (m_escapeCancelTimer)
    {
        m_escapeCancelTimer->stop();
    }
    m_escapePending = false;
    m_capturing = true;
    m_captureUnlock = false;
    m_captureIndices = targets;
    m_captureKeys.clear();
    m_captureModifierKey = -1;
    m_captureModifierDirty = false;
    m_captureModifierMulti = false;
    if (targets.size() == 1)
    {
        setSelectedIndex(targets.first());
    }
    else
    {
        setSelectedIndices(targets);
    }
    setFocus(Qt::OtherFocusReason);
    grabKeyboard();
    grabMouse();
    if (qApp && !m_wheelCaptureFilter)
    {
        qApp->installEventFilter(this);
        m_wheelCaptureFilter = true;
    }
    emit keyCaptureChanged(true);

    bool allJoystick = true;
    bool allGestureGroup = targets.size() > 1;
    for (int index : targets)
    {
        if (m_profile.controls.at(index).type != KeymapControl::Type::Joystick)
        {
            allJoystick = false;
        }
        if (!m_profile.controls.at(index).gesture.sameGroup(
                m_profile.controls.at(targets.first()).gesture))
        {
            allGestureGroup = false;
        }
    }
    if (allJoystick)
    {
        const int count = qBound(0, m_profile.controls.at(targets.first()).keys.size(), 4);
        emit statusMessage(QCoreApplication::translate("rs4a", "摇杆：依次按下 上、左、下、右 四个键（%1/4）；支持鼠标按键，短按 Esc 绑定 Escape，长按 Esc 取消").arg(count));
    }
    else if (targets.size() == 1)
    {
        const KeymapControl& control = m_profile.controls.at(targets.first());
        emit statusMessage(QCoreApplication::translate("rs4a", "%1：按下键盘/鼠标组合（如 Ctrl+Q、Ctrl+LButton 或 Shift+WheelUp，当前 %2），短按 Esc 绑定 Escape，长按 Esc 取消")
                               .arg(KeymapControl::displayName(control.type), control.keySummary()));
    }
    else if (allGestureGroup)
    {
        emit statusMessage(QCoreApplication::translate("rs4a", "双指滑动：按下按键/鼠标按键或滚轮（如 E、Ctrl+Q 或 RButton），两个滑动将共用此按键，短按 Esc 绑定 Escape，长按 Esc 取消"));
    }
    else
    {
        emit statusMessage(QCoreApplication::translate("rs4a", "已选择 %1 个控件：按下按键/组合键、鼠标按键或滚轮，短按 Esc 绑定 Escape，长按 Esc 取消")
                               .arg(targets.size()));
    }
    update();
}

void KeymapCanvas::beginUnlockMouseCapture()
{
    if (m_capturing)
    {
        releaseKeyboard();
        releaseMouse();
    }
    if (m_escapeCancelTimer)
    {
        m_escapeCancelTimer->stop();
    }
    m_escapePending = false;
    m_capturing = true;
    m_captureUnlock = true;
    m_captureIndices.clear();
    m_captureKeys.clear();
    m_captureModifierKey = -1;
    m_captureModifierDirty = false;
    m_captureModifierMulti = false;
    setFocus(Qt::OtherFocusReason);
    grabKeyboard();
    grabMouse();
    if (qApp && !m_wheelCaptureFilter)
    {
        qApp->installEventFilter(this);
        m_wheelCaptureFilter = true;
    }
    emit keyCaptureChanged(true);
    emit statusMessage(QCoreApplication::translate(
        "rs4a", "解除鼠标锁定：按下键盘/鼠标按键或组合键（如 RButton、Ctrl+LButton），短按 Esc 绑定 Escape，长按 Esc 取消"));
    update();
}

void KeymapCanvas::cancelKeyCapture()
{
    if (!m_capturing)
    {
        return;
    }
    if (m_escapeCancelTimer)
    {
        m_escapeCancelTimer->stop();
    }
    m_escapePending = false;
    m_capturing = false;
    m_captureUnlock = false;
    m_captureIndices.clear();
    m_captureKeys.clear();
    m_captureModifierKey = -1;
    m_captureModifierDirty = false;
    m_captureModifierMulti = false;
    releaseKeyboard();
    releaseMouse();
    if (m_wheelCaptureFilter && qApp)
    {
        qApp->removeEventFilter(this);
        m_wheelCaptureFilter = false;
    }
    emit keyCaptureChanged(false);
    emit statusMessage(QCoreApplication::translate("rs4a", "已取消绑定"));
    update();
}

void KeymapCanvas::finishKeyCapture(bool applied)
{
    Q_UNUSED(applied);
    if (m_escapeCancelTimer)
    {
        m_escapeCancelTimer->stop();
    }
    m_escapePending = false;
    m_capturing = false;
    m_captureUnlock = false;
    m_captureIndices.clear();
    m_captureKeys.clear();
    m_captureModifierKey = -1;
    m_captureModifierDirty = false;
    m_captureModifierMulti = false;
    releaseKeyboard();
    releaseMouse();
    if (m_wheelCaptureFilter && qApp)
    {
        qApp->removeEventFilter(this);
        m_wheelCaptureFilter = false;
    }
    emit keyCaptureChanged(false);
    update();
}

void KeymapCanvas::acceptCapturedKey(const QString& rawName)
{
    const QString name = KeymapKeys::canonical(rawName);
    if (name.isEmpty())
    {
        finishKeyCapture(false);
        return;
    }
    if (m_captureUnlock)
    {
        m_profile.freeCursor = name;
        finishKeyCapture(true);
        emit profileChanged();
        emit statusMessage(QCoreApplication::translate("rs4a", "已绑定解除鼠标锁定：%1").arg(name));
        return;
    }
    QList<int> targets;
    for (int index : m_captureIndices)
    {
        if (index >= 0 && index < m_profile.controls.size())
        {
            targets.append(index);
        }
    }
    if (targets.isEmpty())
    {
        finishKeyCapture(false);
        return;
    }

    bool allJoystick = true;
    for (int index : targets)
    {
        if (m_profile.controls.at(index).type != KeymapControl::Type::Joystick)
        {
            allJoystick = false;
            break;
        }
    }
    if (allJoystick)
    {
        m_captureKeys.append(name);
        emit statusMessage(QCoreApplication::translate("rs4a", "摇杆按键 %1/4：%2").arg(m_captureKeys.size())
                               .arg(m_captureKeys.join(QStringLiteral(" / "))));
        if (m_captureKeys.size() >= 4)
        {
            for (int index : targets)
            {
                m_profile.controls[index].keys = m_captureKeys;
            }
            const QString summary = m_profile.controls.at(targets.first()).keySummary();
            finishKeyCapture(true);
            emit profileChanged();
            emit statusMessage(QCoreApplication::translate("rs4a", "摇杆按键已绑定：%1").arg(summary));
        }
        return;
    }

    int appliedCount = 0;
    QString firstType;
    for (int index : targets)
    {
        KeymapControl& control = m_profile.controls[index];
        if (control.type == KeymapControl::Type::Joystick)
        {
            continue;
        }
        control.key = name;
        if (appliedCount == 0)
        {
            firstType = KeymapControl::displayName(control.type);
        }
        ++appliedCount;
    }
    finishKeyCapture(true);
    emit profileChanged();
    if (appliedCount == 1)
    {
        emit statusMessage(QCoreApplication::translate("rs4a", "%1 已绑定到 %2").arg(firstType, name));
    }
    else
    {
        emit statusMessage(QCoreApplication::translate("rs4a", "已为 %1 个控件绑定 %2").arg(appliedCount).arg(name));
    }
}

void KeymapCanvas::keyPressEvent(QKeyEvent* event)
{
    if (m_capturing)
    {
        if (event->key() == Qt::Key_Escape)
        {
            m_captureModifierKey = -1;
            m_captureModifierDirty = false;
            m_captureModifierMulti = false;
            if (!event->isAutoRepeat() && !m_escapePending)
            {
                m_escapePending = true;
                if (m_escapeCancelTimer)
                {
                    m_escapeCancelTimer->start();
                }
                emit statusMessage(QCoreApplication::translate("rs4a", "松开绑定 Escape，长按取消"));
                update();
            }
            event->accept();
            return;
        }
        if (event->isAutoRepeat())
        {
            event->accept();
            return;
        }
        if (m_escapePending)
        {
            m_escapePending = false;
            if (m_escapeCancelTimer)
            {
                m_escapeCancelTimer->stop();
            }
        }
        if (isModifierOnlyKey(event->key()))
        {
            if (m_captureModifierKey < 0)
            {
                m_captureModifierKey = event->key();
                m_captureModifierDirty = false;
                m_captureModifierMulti = false;
            }
            else if (m_captureModifierKey != event->key())
            {
                m_captureModifierMulti = true;
            }
            emit statusMessage(QCoreApplication::translate("rs4a", "松开可单独绑定修饰键；按住再按其他键可绑定组合键"));
            event->accept();
            return;
        }
        m_captureModifierKey = -1;
        m_captureModifierDirty = false;
        m_captureModifierMulti = false;
        const QString baseName = keyNameForQtKey(event->key());
        if (baseName.isEmpty())
        {
            emit statusMessage(QCoreApplication::translate("rs4a", "该按键不支持绑定"));
            event->accept();
            return;
        }
        const QString name = KeymapKeys::withModifiers(baseName, event->modifiers());
        acceptCapturedKey(name);
        event->accept();
        return;
    }

    if ((event->modifiers() & Qt::ControlModifier) && event->key() == Qt::Key_A)
    {
        selectAll();
        emit statusMessage(QCoreApplication::translate("rs4a", "已选择全部 %1 个控件").arg(m_selectedIndices.size()));
        event->accept();
        return;
    }
    if (!m_selectedIndices.isEmpty())
    {
        switch (event->key())
        {
        case Qt::Key_Delete:
            if (removeSelected())
            {
                emit statusMessage(QCoreApplication::translate("rs4a", "已删除选中控件"));
            }
            event->accept();
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_selectedIndices.size() == 1 || selectionIsGestureGroup())
            {
                beginKeyCapture(m_selectedIndices);
            }
            event->accept();
            return;
        case Qt::Key_Left:
        case Qt::Key_Right:
        case Qt::Key_Up:
        case Qt::Key_Down:
        {
            const double step = (event->modifiers() & Qt::ShiftModifier) ? 0.02 : 0.005;
            double dx = 0.0;
            double dy = 0.0;
            if (event->key() == Qt::Key_Left) dx = -step;
            if (event->key() == Qt::Key_Right) dx = step;
            if (event->key() == Qt::Key_Up) dy = -step;
            if (event->key() == Qt::Key_Down) dy = step;
            nudgeSelected(dx, dy);
            event->accept();
            return;
        }
        case Qt::Key_Escape:
            setSelectedIndices({});
            event->accept();
            return;
        default:
            break;
        }
    }
    QWidget::keyPressEvent(event);
}

void KeymapCanvas::keyReleaseEvent(QKeyEvent* event)
{
    if (m_capturing)
    {
        if (event->key() == Qt::Key_Escape && m_escapePending && !event->isAutoRepeat())
        {
            m_escapePending = false;
            if (m_escapeCancelTimer)
            {
                m_escapeCancelTimer->stop();
            }
            acceptCapturedKey(QStringLiteral("Escape"));
        }
        else if (isModifierOnlyKey(event->key()) && !event->isAutoRepeat())
        {
            if (m_captureModifierKey == event->key() && !m_captureModifierDirty
                && !m_captureModifierMulti)
            {
                const QString name = keyNameForQtKey(event->key());
                if (!name.isEmpty())
                {
                    acceptCapturedKey(name);
                }
            }
            m_captureModifierKey = -1;
            m_captureModifierDirty = false;
            m_captureModifierMulti = false;
        }
        event->accept();
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void KeymapCanvas::nudgeSelected(double dx, double dy)
{
    if (m_selectedIndices.isEmpty())
    {
        return;
    }
    QString positionText;
    for (int index : m_selectedIndices)
    {
        if (index < 0 || index >= m_profile.controls.size())
        {
            continue;
        }
        KeymapControl& control = m_profile.controls[index];
        control.x = qBound(0.02, control.x + dx, 0.98);
        control.y = qBound(0.02, control.y + dy, 0.98);
        if (control.type == KeymapControl::Type::Swipe)
        {
            control.toX = qBound(0.02, control.toX + dx, 0.98);
            control.toY = qBound(0.02, control.toY + dy, 0.98);
        }
        const QSize pixelFrame = framePixelSize();
        control.syncMetricsFromNormalized(pixelFrame.width(), pixelFrame.height());
        positionText = QStringLiteral("%1%, %2%").arg(qRound(control.x * 100.0)).arg(qRound(control.y * 100.0));
    }
    update();
    emit profileChanged();
    emit statusMessage(m_selectedIndices.size() == 1
                           ? QCoreApplication::translate("rs4a", "位置：%1").arg(positionText)
                           : QCoreApplication::translate("rs4a", "已移动 %1 个控件").arg(m_selectedIndices.size()));
}

namespace {

QHash<QString, QPointer<KeymapEditorWindow>>& editorRegistry()
{
    static QHash<QString, QPointer<KeymapEditorWindow>> registry;
    return registry;
}

} // namespace

KeymapEditorWindow::KeymapEditorWindow(const QString& profileKey, const QImage& snapshot,
                                       const QString& targetKey, QWidget* parent)
    : ElaWidget(parent)
    , m_targetKey(targetKey.isEmpty() ? QString() : KeymapProfile::normalizeTarget(targetKey))
    , m_profileKey(!profileKey.isEmpty()
                       ? profileKey
                       : (!m_targetKey.isEmpty()
                              ? KeymapProfile::bindingForTarget(m_targetKey).profileKey
                              : KeymapProfile::desktopTarget()))
{
    setWindowTitle(QCoreApplication::translate("rs4a", "按键映射 - %1").arg(m_profileKey));
    if (qApp)
    {
        qApp->installEventFilter(this);
    }
    setAppBarHeight(kEditorAppBarHeight);
    setWindowButtonFlags(ElaAppBarType::MinimizeButtonHint
                         | ElaAppBarType::MaximizeButtonHint
                         | ElaAppBarType::CloseButtonHint);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, kEditorAppBarHeight + 10, 14, 14);
    layout->setSpacing(10);

    auto* profileBar = new QHBoxLayout();
    profileBar->setSpacing(8);
    m_enabledCheck = new ElaCheckBox(QCoreApplication::translate("rs4a", "启用"), this);
    m_enabledCheck->setObjectName(QStringLiteral("ProfileEnabledCheck"));
    m_enabledCheck->setToolTip(
        QCoreApplication::translate("rs4a", "仅对当前投屏窗口生效，切换后立即应用；配置内容修改仍需保存"));
    m_profileCombo = new ElaComboBox(this);
    m_profileCombo->setObjectName(QStringLiteral("ProfileCombo"));
    m_profileCombo->setMinimumWidth(170);
    m_profileCombo->setMaximumWidth(280);
    m_profileCombo->setPlaceholderText(QCoreApplication::translate("rs4a", "无配置"));
    m_profileCombo->setToolTip(QCoreApplication::translate("rs4a", "当前按键映射配置；* 表示有未保存修改"));
    m_importButton = new ElaPushButton(QCoreApplication::translate("rs4a", "导入..."), this);
    m_importButton->setObjectName(QStringLiteral("ImportProfileButton"));
    m_exportButton = new ElaPushButton(QCoreApplication::translate("rs4a", "导出..."), this);
    m_exportButton->setObjectName(QStringLiteral("ExportProfileButton"));
    m_saveButton = new ElaPushButton(QCoreApplication::translate("rs4a", "保存"), this);
    m_saveButton->setObjectName(QStringLiteral("SaveProfileButton"));
    m_saveAsButton = new ElaPushButton(QCoreApplication::translate("rs4a", "另存为..."), this);
    m_saveAsButton->setObjectName(QStringLiteral("SaveAsProfileButton"));
    m_deleteProfileButton = new ElaPushButton(QCoreApplication::translate("rs4a", "删除配置"), this);
    m_deleteProfileButton->setObjectName(QStringLiteral("DeleteProfileButton"));
    m_deleteProfileButton->setToolTip(QCoreApplication::translate("rs4a", "删除当前配置文件"));
    m_showHintsCheck = new ElaCheckBox(QCoreApplication::translate("rs4a", "显示按键提示"), this);
    m_showHintsCheck->setObjectName(QStringLiteral("ProfileShowHintsCheck"));
    m_showHintsCheck->setToolTip(QCoreApplication::translate("rs4a", "启用后默认显示所有控件的叠加提示；单个控件可选择反转显示状态"));
    for (ElaPushButton* button : {m_importButton, m_exportButton, m_saveButton, m_saveAsButton,
                                  m_deleteProfileButton})
    {
        button->setMinimumWidth(76);
    }
    profileBar->addWidget(m_enabledCheck);
    profileBar->addWidget(m_profileCombo);
    profileBar->addStretch(1);
    profileBar->addWidget(m_showHintsCheck);
    layout->addLayout(profileBar);

    auto* profileActionBar = new QHBoxLayout();
    profileActionBar->setSpacing(8);
    profileActionBar->addWidget(m_importButton);
    profileActionBar->addWidget(m_exportButton);
    profileActionBar->addWidget(m_saveButton);
    profileActionBar->addWidget(m_saveAsButton);
    profileActionBar->addWidget(m_deleteProfileButton);
    profileActionBar->addStretch(1);
    layout->addLayout(profileActionBar);

    auto* mouseLockBar = new QHBoxLayout();
    mouseLockBar->setSpacing(8);
    auto* unlockMouseLabel = new ElaText(QCoreApplication::translate("rs4a", "解除鼠标锁定"), 13, this);
    unlockMouseLabel->setWordWrap(false);
    unlockMouseLabel->setToolTip(QCoreApplication::translate(
        "rs4a", "鼠标视角生效时，光标会被锁定在鼠标视角区域内；设置此按键可解除锁定"));
    mouseLockBar->addWidget(unlockMouseLabel);
    m_unlockMouseButton = new ElaPushButton(this);
    m_unlockMouseButton->setObjectName(QStringLiteral("UnlockMouseButton"));
    m_unlockMouseButton->setMinimumWidth(120);
    m_unlockMouseButton->setToolTip(QCoreApplication::translate(
        "rs4a", "点击后按下要绑定的键盘按键或鼠标按键（如 LButton、RButton）；短按 Esc 绑定 Escape，长按 Esc 取消"));
    mouseLockBar->addWidget(m_unlockMouseButton);
    m_clearUnlockMouseButton = new ElaPushButton(QCoreApplication::translate("rs4a", "清除"), this);
    m_clearUnlockMouseButton->setObjectName(QStringLiteral("ClearUnlockMouseButton"));
    m_clearUnlockMouseButton->setToolTip(QCoreApplication::translate("rs4a", "清除解除鼠标锁定按键"));
    mouseLockBar->addWidget(m_clearUnlockMouseButton);
    mouseLockBar->addSpacing(8);
    auto* unlockModeLabel = new ElaText(QCoreApplication::translate("rs4a", "方式"), 13, this);
    unlockModeLabel->setWordWrap(false);
    mouseLockBar->addWidget(unlockModeLabel);
    m_unlockMouseModeCombo = new ElaComboBox(this);
    m_unlockMouseModeCombo->setObjectName(QStringLiteral("UnlockMouseModeCombo"));
    m_unlockMouseModeCombo->addItem(QCoreApplication::translate("rs4a", "按住"),
                                    static_cast<int>(FreeCursorMode::Hold));
    m_unlockMouseModeCombo->addItem(QCoreApplication::translate("rs4a", "切换"),
                                    static_cast<int>(FreeCursorMode::Toggle));
    m_unlockMouseModeCombo->setFixedWidth(96);
    m_unlockMouseModeCombo->setToolTip(QCoreApplication::translate(
        "rs4a", "按住：按住该键时解除锁定，松开后重新锁定；切换：按一下解除锁定，再按一下重新锁定"));
    mouseLockBar->addWidget(m_unlockMouseModeCombo);
    mouseLockBar->addSpacing(8);
    auto* mouseLockSeparator = new QFrame(this);
    mouseLockSeparator->setObjectName(QStringLiteral("MouseLockSeparator"));
    mouseLockSeparator->setFrameShape(QFrame::VLine);
    mouseLockSeparator->setFrameShadow(QFrame::Plain);
    mouseLockSeparator->setFixedHeight(22);
    mouseLockBar->addWidget(mouseLockSeparator);
    mouseLockBar->addSpacing(8);
    m_disableImeOnMouseLockCheck =
        new ElaCheckBox(QCoreApplication::translate("rs4a", "鼠标被捕获时禁用输入法"), this);
    m_disableImeOnMouseLockCheck->setObjectName(QStringLiteral("DisableImeOnMouseLockCheck"));
    m_disableImeOnMouseLockCheck->setToolTip(QCoreApplication::translate(
        "rs4a", "勾选后，鼠标视角锁定（捕获）期间关闭本机输入法；解除锁定后恢复"));
    mouseLockBar->addWidget(m_disableImeOnMouseLockCheck);
    mouseLockBar->addStretch(1);
    layout->addLayout(mouseLockBar);

    auto* toolbar = new QHBoxLayout();
    toolbar->setSpacing(8);
    auto* addTap = new ElaPushButton(QCoreApplication::translate("rs4a", "+ 点按"), this);
    addTap->setObjectName(QStringLiteral("AddTapButton"));
    addTap->setToolTip(QCoreApplication::translate("rs4a", "添加一个点按控件"));
    auto* addSwipe = new ElaPushButton(QCoreApplication::translate("rs4a", "+ 滑动"), this);
    addSwipe->setObjectName(QStringLiteral("AddSwipeButton"));
    addSwipe->setToolTip(QCoreApplication::translate("rs4a", "添加一个滑动控件"));
    auto* addPinch = new ElaPushButton(QCoreApplication::translate("rs4a", "+ 双指"), this);
    addPinch->setObjectName(QStringLiteral("AddPinchButton"));
    addPinch->setToolTip(QCoreApplication::translate(
        "rs4a", "添加双指滑动组合（两个同键滑动），添加后在右侧属性中选择内滑或外滑"));
    auto* addJoystick = new ElaPushButton(QCoreApplication::translate("rs4a", "+ 摇杆"), this);
    addJoystick->setObjectName(QStringLiteral("AddJoystickButton"));
    addJoystick->setToolTip(QCoreApplication::translate("rs4a", "添加一个 WASD 摇杆控件"));
    auto* addLook = new ElaPushButton(QCoreApplication::translate("rs4a", "+ 视角"), this);
    addLook->setObjectName(QStringLiteral("AddLookButton"));
    addLook->setToolTip(QCoreApplication::translate("rs4a", "添加一个鼠标视角区域"));
    m_deleteButton = new ElaPushButton(QCoreApplication::translate("rs4a", "删除选中"), this);
    m_deleteButton->setObjectName(QStringLiteral("DeleteControlButton"));

    for (ElaPushButton* button : {addTap, addSwipe, addPinch, addJoystick, addLook, m_deleteButton})
    {
        button->setMinimumWidth(76);
    }
    toolbar->addWidget(addTap);
    toolbar->addWidget(addSwipe);
    toolbar->addWidget(addPinch);
    toolbar->addWidget(addJoystick);
    toolbar->addWidget(addLook);
    toolbar->addSpacing(8);
    toolbar->addWidget(m_deleteButton);
    toolbar->addStretch(1);
    layout->addLayout(toolbar);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("KeymapSplitter"));
    splitter->setChildrenCollapsible(false);

    m_canvas = new KeymapCanvas(splitter);
    m_canvas->setSnapshot(snapshot);
    KeymapProfile profile = KeymapProfile::load(m_profileKey);
    if (profile.package.isEmpty())
    {
        profile.package = m_profileKey;
    }
    m_canvas->setProfile(profile);

    auto* propertyPanel = new QWidget(splitter);
    propertyPanel->setObjectName(QStringLiteral("PropertyPanel"));
    propertyPanel->setMinimumWidth(270);
    propertyPanel->setMaximumWidth(380);
    auto* panelLayout = new QVBoxLayout(propertyPanel);
    panelLayout->setContentsMargins(12, 4, 4, 4);
    panelLayout->setSpacing(8);

    auto* propertyHeader = new ElaText(QCoreApplication::translate("rs4a", "属性"), 15, propertyPanel);
    propertyHeader->setObjectName(QStringLiteral("PropertyHeader"));
    panelLayout->addWidget(propertyHeader);
    m_propertyType = new ElaText(QCoreApplication::translate("rs4a", "未选择控件"), 12, propertyPanel);
    m_propertyType->setObjectName(QStringLiteral("PropTypeLabel"));
    panelLayout->addWidget(m_propertyType);

    m_propertyForm = new QFormLayout();
    m_propertyForm->setContentsMargins(0, 0, 0, 0);
    m_propertyForm->setHorizontalSpacing(10);
    m_propertyForm->setVerticalSpacing(8);
    m_propertyForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    const auto makePercentSpin = [propertyPanel](const QString& name, double minimum,
                                                 double maximum, double step,
                                                 const QString& tooltip) {
        auto* spin = new ElaDoubleSpinBox(propertyPanel);
        spin->setObjectName(name);
        spin->setRange(minimum, maximum);
        spin->setDecimals(2);
        spin->setSingleStep(step);
        spin->setSuffix(QStringLiteral(" %"));
        spin->setToolTip(tooltip);
        return spin;
    };
    m_xSpin = makePercentSpin(QStringLiteral("PropXSpin"), -100.0, 100.0, 0.1,
                              QCoreApplication::translate("rs4a", "X 坐标：正数从左边缘，负数从右边缘计算"));
    m_ySpin = makePercentSpin(QStringLiteral("PropYSpin"), -100.0, 100.0, 0.1,
                              QCoreApplication::translate("rs4a", "Y 坐标：正数从上边缘，负数从下边缘计算"));
    m_toXSpin = makePercentSpin(QStringLiteral("PropToXSpin"), -100.0, 100.0, 0.1,
                                QCoreApplication::translate("rs4a", "滑动终点 X：正数从左边缘，负数从右边缘计算"));
    m_toYSpin = makePercentSpin(QStringLiteral("PropToYSpin"), -100.0, 100.0, 0.1,
                                QCoreApplication::translate("rs4a", "滑动终点 Y：正数从上边缘，负数从下边缘计算"));
    m_radiusSpin = makePercentSpin(QStringLiteral("PropRadiusSpin"), 0.1, 100.0, 0.5,
                                   QCoreApplication::translate("rs4a", "控件半径（高度百分比或像素）"));
    for (ElaDoubleSpinBox* spin : {m_xSpin, m_ySpin, m_toXSpin, m_toYSpin, m_radiusSpin})
    {
        spin->setSuffix(QString());
    }

    const auto makeUnitCombo = [propertyPanel](const QString& name) {
        auto* combo = new ElaComboBox(propertyPanel);
        combo->setObjectName(name);
        combo->addItem(QStringLiteral("%"), static_cast<int>(KeymapMetric::Unit::Percent));
        combo->addItem(QStringLiteral("px"), static_cast<int>(KeymapMetric::Unit::Pixel));
        combo->addItem(QCoreApplication::translate("rs4a", "[多个值...]"), -1);
        combo->setMinimumWidth(64);
        combo->setMaximumWidth(96);
        combo->setFixedHeight(35);
        combo->setToolTip(QCoreApplication::translate("rs4a", "坐标单位：% 兼容 WSA-Next（默认），px 为画面像素；负坐标表示从右/下边缘计算"));
        return combo;
    };
    m_xUnitCombo = makeUnitCombo(QStringLiteral("PropXUnitCombo"));
    m_yUnitCombo = makeUnitCombo(QStringLiteral("PropYUnitCombo"));
    m_toXUnitCombo = makeUnitCombo(QStringLiteral("PropToXUnitCombo"));
    m_toYUnitCombo = makeUnitCombo(QStringLiteral("PropToYUnitCombo"));
    m_radiusUnitCombo = makeUnitCombo(QStringLiteral("PropRadiusUnitCombo"));
    m_pinchDirectionCombo = new ElaComboBox(propertyPanel);
    m_pinchDirectionCombo->setObjectName(QStringLiteral("PropPinchDirectionCombo"));
    m_pinchDirectionCombo->addItem(QCoreApplication::translate("rs4a", "内滑"),
                                   static_cast<int>(PinchDirection::Inward));
    m_pinchDirectionCombo->addItem(QCoreApplication::translate("rs4a", "外滑"),
                                   static_cast<int>(PinchDirection::Outward));
    m_pinchDirectionCombo->setMinimumWidth(115);
    m_pinchDirectionCombo->setMaximumWidth(QWIDGETSIZE_MAX);
    m_pinchDirectionCombo->setFixedHeight(35);
    m_pinchDirectionCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_pinchDirectionCombo->setToolTip(QCoreApplication::translate(
        "rs4a", "双指滑动的方向：内滑为两指捏合，外滑为两指张开"));
    m_lookWheelCombo = new ElaComboBox(propertyPanel);
    m_lookWheelCombo->setObjectName(QStringLiteral("PropLookWheelCombo"));
    m_lookWheelCombo->addItem(QCoreApplication::translate("rs4a", "无"),
                              static_cast<int>(LookWheelMode::None));
    m_lookWheelCombo->addItem(QCoreApplication::translate("rs4a", "视角上/下"),
                              static_cast<int>(LookWheelMode::LookUpDown));
    m_lookWheelCombo->addItem(QCoreApplication::translate("rs4a", "放大/缩小"),
                              static_cast<int>(LookWheelMode::Zoom));
    m_lookWheelCombo->setMinimumWidth(115);
    m_lookWheelCombo->setMaximumWidth(QWIDGETSIZE_MAX);
    m_lookWheelCombo->setFixedHeight(35);
    m_lookWheelCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_lookWheelCombo->setToolTip(QCoreApplication::translate(
        "rs4a", "视角控件激活时鼠标滚轮的作用：无、单指视角上/下，或双指放大/缩小"));
    m_fireKeyCheck = new ElaCheckBox(QCoreApplication::translate("rs4a", "仅在鼠标捕获时触发"), propertyPanel);
    m_fireKeyCheck->setObjectName(QStringLiteral("PropFireKeyCheck"));
    m_fireKeyCheck->setTristate(true);
    m_fireKeyCheck->setToolTip(QCoreApplication::translate(
        "rs4a", "当鼠标未被捕获时不捕获，这独立于解除鼠标锁定"));
    m_unlockMouseCheck = new ElaCheckBox(
        QCoreApplication::translate("rs4a", "点击后解除"), propertyPanel);
    m_unlockMouseCheck->setObjectName(QStringLiteral("PropUnlockMouseCheck"));
    m_unlockMouseCheck->setTristate(true);
    m_unlockMouseCheck->setToolTip(QCoreApplication::translate(
        "rs4a", "点击后解除鼠标锁定并释放光标；按键自身的映射点击仍会正常执行"));
    m_sensitivitySpin = new ElaDoubleSpinBox(propertyPanel);
    m_sensitivitySpin->setObjectName(QStringLiteral("PropSensitivitySpin"));
    m_sensitivitySpin->setRange(0.05, 20.0);
    m_sensitivitySpin->setDecimals(2);
    m_sensitivitySpin->setSingleStep(0.05);
    m_sensitivitySpin->setToolTip(QCoreApplication::translate("rs4a", "鼠标视角灵敏度"));
    m_durationSpin = new ElaSpinBox(propertyPanel);
    m_durationSpin->setObjectName(QStringLiteral("PropDurationSpin"));
    m_durationSpin->setRange(10, 2000);
    m_durationSpin->setSingleStep(10);
    m_durationSpin->setSuffix(QStringLiteral(" ms"));
    m_durationSpin->setToolTip(QCoreApplication::translate("rs4a", "滑动持续时间（毫秒）"));
    m_opacitySpin = makePercentSpin(QStringLiteral("PropOpacitySpin"), 1.0, 100.0, 5.0,
                                    QCoreApplication::translate("rs4a", "控件与按键提示叠加层的透明度"));
    m_showHintCheck = new ElaCheckBox(QCoreApplication::translate("rs4a", "反转显示状态"), propertyPanel);
    m_showHintCheck->setObjectName(QStringLiteral("PropShowHintCheck"));
    m_showHintCheck->setTristate(true);
    m_showHintCheck->setToolTip(QCoreApplication::translate("rs4a", "启用叠加层且“显示按键提示”开启时默认显示；勾选后反转该控件的显示状态（隐藏）"));

    // ElaSpinBox/ElaDoubleSpinBox constructors call setFixedSize(115, 35);
    // release the maximum width and expand so every field reaches the panel's right edge.
    const auto stretchSpin = [](QAbstractSpinBox* spin) {
        spin->setMinimumWidth(115);
        spin->setMaximumWidth(QWIDGETSIZE_MAX);
        spin->setFixedHeight(35);
        spin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    };
    for (QAbstractSpinBox* spin : {static_cast<QAbstractSpinBox*>(m_xSpin),
                                   static_cast<QAbstractSpinBox*>(m_ySpin),
                                   static_cast<QAbstractSpinBox*>(m_toXSpin),
                                   static_cast<QAbstractSpinBox*>(m_toYSpin),
                                   static_cast<QAbstractSpinBox*>(m_radiusSpin),
                                   static_cast<QAbstractSpinBox*>(m_sensitivitySpin),
                                   static_cast<QAbstractSpinBox*>(m_durationSpin),
                                   static_cast<QAbstractSpinBox*>(m_opacitySpin)})
    {
        stretchSpin(spin);
    }

    m_keyEdit = new ElaLineEdit(propertyPanel);
    m_keyEdit->setObjectName(QStringLiteral("PropKeyEdit"));
    m_keyEdit->setPlaceholderText(QCoreApplication::translate("rs4a", "例如 F / Ctrl+Q / Ctrl+LButton / WheelUp；摇杆空格分隔四键"));
    m_keyEdit->setToolTip(QCoreApplication::translate("rs4a", "支持键盘修饰键+键盘/鼠标按键/滚轮组合（Ctrl+Shift+Q、Ctrl+LButton）；摇杆依次为上/左/下/右四键"));
    m_bindKeyButton = new ElaPushButton(QCoreApplication::translate("rs4a", "绑定..."), propertyPanel);
    m_bindKeyButton->setObjectName(QStringLiteral("PropBindKeyButton"));
    m_bindKeyButton->setToolTip(QCoreApplication::translate("rs4a", "捕获按键并绑定到当前控件（短按 Esc 绑定 Escape，长按 Esc 取消）"));
    m_keyRow = new QWidget(propertyPanel);
    m_keyRow->setObjectName(QStringLiteral("PropKeyRow"));
    auto* keyLayout = new QHBoxLayout(m_keyRow);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);
    keyLayout->addWidget(m_keyEdit, 1);
    keyLayout->addWidget(m_bindKeyButton);

    const auto wrapWithUnit = [propertyPanel](QWidget* spin, QWidget* combo) {
        auto* host = new QWidget(propertyPanel);
        auto* row = new QHBoxLayout(host);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(6);
        row->addWidget(spin, 1);
        row->addWidget(combo, 0);
        return host;
    };
    QWidget* xField = wrapWithUnit(m_xSpin, m_xUnitCombo);
    QWidget* yField = wrapWithUnit(m_ySpin, m_yUnitCombo);
    m_toXField = wrapWithUnit(m_toXSpin, m_toXUnitCombo);
    m_toYField = wrapWithUnit(m_toYSpin, m_toYUnitCombo);
    m_radiusField = wrapWithUnit(m_radiusSpin, m_radiusUnitCombo);

    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "方向"), 12, propertyPanel),
                           m_pinchDirectionCombo);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "鼠标滚轮"), 12, propertyPanel),
                           m_lookWheelCombo);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "X 坐标"), 12, propertyPanel), xField);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "Y 坐标"), 12, propertyPanel), yField);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "终点 X"), 12, propertyPanel), m_toXField);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "终点 Y"), 12, propertyPanel), m_toYField);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "半径"), 12, propertyPanel), m_radiusField);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "灵敏度"), 12, propertyPanel), m_sensitivitySpin);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "持续时间"), 12, propertyPanel), m_durationSpin);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "透明度"), 12, propertyPanel), m_opacitySpin);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "按键"), 12, propertyPanel), m_keyRow);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "叠加层"), 12, propertyPanel), m_showHintCheck);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "开火键"), 12, propertyPanel), m_fireKeyCheck);
    m_propertyForm->addRow(new ElaText(QCoreApplication::translate("rs4a", "解除鼠标锁定"), 12, propertyPanel),
                           m_unlockMouseCheck);
    panelLayout->addLayout(m_propertyForm);

    auto* propertyHint =
        new ElaText(QCoreApplication::translate("rs4a", "坐标与半径可切换 %或 px，其中 % 是兼容 WSA-Next 的方案；\n坐标填写负数表示从右/下边缘计算。\n画布拖动将会自动吸附边缘与中线。"), 11, propertyPanel);
    propertyHint->setWordWrap(true);
    panelLayout->addWidget(propertyHint);
    panelLayout->addStretch(1);

    splitter->addWidget(m_canvas);
    splitter->addWidget(propertyPanel);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    splitter->setSizes({820, 300});
    layout->addWidget(splitter, 1);

    m_statusLabel = new ElaText(this);
    m_statusLabel->setObjectName(QStringLiteral("KeymapStatusLabel"));
    m_statusLabel->setTextPixelSize(12);
    m_statusLabel->setText(QCoreApplication::translate("rs4a", "拖动控件调整位置；双击或 Enter 绑定按键；方向键微调；自动吸附边缘与中线；右侧可精确输入坐标/大小"));
    layout->addWidget(m_statusLabel);

    setMinimumSize(820, 600);
    QSize target(1220, 760);
    if (!snapshot.isNull())
    {
        QSizeF imageSize(snapshot.width(), snapshot.height());
        imageSize.scale(QSizeF(900.0, 640.0), Qt::KeepAspectRatio);
        target = QSize(qRound(imageSize.width()) + 300 + 6 + 28,
                       qRound(imageSize.height()) + kEditorAppBarHeight + 10 + 14 + 36 + 10 + 36 + 10 + 36 + 10 + 36 + 10 + 22 + 14);
    }
    if (const QScreen* primary = QGuiApplication::primaryScreen())
    {
        const QRect available = primary->availableGeometry();
        if (available.isValid())
        {
            target.setWidth(qMin(target.width(), qMax(820, available.width() - 40)));
            target.setHeight(qMin(target.height(), qMax(600, available.height() - 40)));
            resize(target);
            move(available.center() - QPoint(width() / 2, height() / 2));
        }
        else
        {
            resize(target);
        }
    }
    else
    {
        resize(target);
    }

    connect(addTap, &QPushButton::clicked, this, [this] {
        m_canvas->addControl(KeymapControl::Type::Tap);
        setStatus(QCoreApplication::translate("rs4a", "已添加点按控件，拖动到目标位置，双击绑定按键"));
    });
    connect(addSwipe, &QPushButton::clicked, this, [this] {
        m_canvas->addControl(KeymapControl::Type::Swipe);
        setStatus(QCoreApplication::translate("rs4a", "已添加滑动控件：拖动起点移动整体，拖动终点箭头改方向"));
    });
    connect(addPinch, &QPushButton::clicked, this, [this] {
        m_canvas->addPinchGesture();
        setStatus(QCoreApplication::translate(
            "rs4a", "已添加双指滑动组合：在右侧属性选择内滑或外滑；拖动起点移动整组，拖动单个终点箭头可分别调整两指轨迹，双击绑定共用按键"));
    });
    connect(addJoystick, &QPushButton::clicked, this, [this] {
        m_canvas->addControl(KeymapControl::Type::Joystick);
        setStatus(QCoreApplication::translate("rs4a", "已添加摇杆控件（默认 W/A/S/D），双击可依次绑定四个方向键"));
    });
    connect(addLook, &QPushButton::clicked, this, [this] {
        m_canvas->addControl(KeymapControl::Type::Look);
        setStatus(QCoreApplication::translate("rs4a", "已添加视角控件，拖动调整区域位置"));
    });
    connect(m_deleteButton, &QPushButton::clicked, this, [this] {
        if (m_canvas->removeSelected())
        {
            setStatus(QCoreApplication::translate("rs4a", "已删除选中控件"));
        }
    });
    connect(m_saveButton, &QPushButton::clicked, this, [this] { save(); });
    connect(m_saveAsButton, &QPushButton::clicked, this, [this] {
        const QString name = QInputDialog::getText(
            this, QCoreApplication::translate("rs4a", "另存为"), QCoreApplication::translate("rs4a", "配置名称："),
            QLineEdit::Normal, m_profileKey);
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty() || trimmed == m_profileKey)
        {
            return;
        }
        m_profileKey = trimmed;
        KeymapProfile profile = m_canvas->profile();
        profile.package = m_profileKey;
        m_canvas->setProfile(profile);
        writeCurrentProfile();
        refreshProfileBar();
    });
    connect(m_deleteProfileButton, &QPushButton::clicked, this, [this] {
        if (!KeymapProfile::exists(m_profileKey))
        {
            setStatus(QCoreApplication::translate("rs4a", "当前配置尚未保存，无需删除"));
            return;
        }
        const auto answer = QMessageBox::question(
            this, QCoreApplication::translate("rs4a", "删除配置"),
            QCoreApplication::translate("rs4a", "确定删除配置“%1”？").arg(m_profileKey),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes)
        {
            deleteCurrentProfile();
        }
    });
    connect(m_importButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QCoreApplication::translate("rs4a", "导入按键映射"), KeymapProfile::directoryPath(),
            QCoreApplication::translate("rs4a", "按键映射 (*.json);;所有文件 (*)"));
        if (!path.isEmpty())
        {
            importProfileFile(path);
        }
    });
    connect(m_exportButton, &QPushButton::clicked, this, [this] {
        const QString suggested = QDir(KeymapProfile::directoryPath())
            .filePath(m_profileKey + QStringLiteral(".json"));
        const QString path = QFileDialog::getSaveFileName(
            this, QCoreApplication::translate("rs4a", "导出按键映射"), suggested,
            QCoreApplication::translate("rs4a", "按键映射 (*.json);;所有文件 (*)"));
        if (!path.isEmpty())
        {
            exportProfileFile(path);
        }
    });
    connect(m_enabledCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_updatingProfileBar || !m_canvas || m_targetKey.isEmpty())
        {
            return;
        }
        if (checked && !KeymapProfile::exists(m_profileKey))
        {
            // “启用”属于窗口状态；但未保存的配置没有可绑定内容，先走名称确认与保存。
            const QScopedValueRollback<bool> guard(m_updatingProfileBar, true);
            m_enabledCheck->setChecked(false);
            if (!save())
            {
                refreshProfileBar();
                return;
            }
            if (!KeymapProfile::assignProfileToTarget(m_targetKey, m_profileKey))
            {
                setStatus(QCoreApplication::translate("rs4a", "启用失败：无法绑定当前配置"));
                refreshProfileBar();
                return;
            }
        }
        if (!KeymapProfile::setTargetEnabled(m_targetKey, checked))
        {
            setStatus(QCoreApplication::translate("rs4a", "启用失败：当前还没有已保存的配置"));
            refreshProfileBar();
            return;
        }
        setStatus(checked ? QCoreApplication::translate("rs4a", "已为当前窗口启用映射（立即生效）")
                          : QCoreApplication::translate("rs4a", "已为当前窗口禁用映射（立即生效）"));
        emit profileActivated(m_targetKey, m_profileKey);
        refreshProfileBar();
    });
    connect(m_showHintsCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_updatingProfileBar || !m_canvas)
        {
            return;
        }
        KeymapProfile profile = m_canvas->profile();
        profile.hints = checked;
        m_canvas->setProfile(profile);
        setDirty(true);
    });
    connect(m_unlockMouseButton, &ElaPushButton::clicked, this, [this] {
        if (m_canvas)
        {
            m_canvas->beginUnlockMouseCapture();
        }
    });
    connect(m_clearUnlockMouseButton, &ElaPushButton::clicked, this, [this] {
        if (!m_canvas || m_canvas->profile().freeCursor.isEmpty())
        {
            return;
        }
        KeymapProfile profile = m_canvas->profile();
        profile.freeCursor.clear();
        m_canvas->setProfile(profile);
        syncMouseLockControls();
        setDirty(true);
        setStatus(QCoreApplication::translate("rs4a", "已清除解除鼠标锁定按键"));
    });
    connect(m_unlockMouseModeCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) {
                if (m_updatingMouseLockControls || !m_canvas)
                {
                    return;
                }
                const auto mode = static_cast<FreeCursorMode>(
                    m_unlockMouseModeCombo->currentData().toInt());
                KeymapProfile profile = m_canvas->profile();
                if (profile.freeCursorMode == mode)
                {
                    return;
                }
                profile.freeCursorMode = mode;
                m_canvas->setProfile(profile);
                setDirty(true);
            });
    connect(m_disableImeOnMouseLockCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_updatingMouseLockControls || !m_canvas)
        {
            return;
        }
        KeymapProfile profile = m_canvas->profile();
        if (profile.disableImeOnMouseLock == checked)
        {
            return;
        }
        profile.disableImeOnMouseLock = checked;
        m_canvas->setProfile(profile);
        setDirty(true);
    });
    connect(m_profileCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        if (m_updatingProfileBar || index < 0)
        {
            return;
        }
        const QString key = m_profileCombo->itemData(index).toString();
        if (!key.isEmpty() && key != m_profileKey)
        {
            switchProfile(key);
        }
    });
    connect(m_xUnitCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyUnitChange(static_cast<int>(MetricField::X)); });
    connect(m_yUnitCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyUnitChange(static_cast<int>(MetricField::Y)); });
    connect(m_toXUnitCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyUnitChange(static_cast<int>(MetricField::ToX)); });
    connect(m_toYUnitCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyUnitChange(static_cast<int>(MetricField::ToY)); });
    connect(m_radiusUnitCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyUnitChange(static_cast<int>(MetricField::Radius)); });
    connect(m_pinchDirectionCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyPinchDirection(); });
    connect(m_lookWheelCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) { applyLookWheelFromPanel(); });
    connect(m_canvas, &KeymapCanvas::statusMessage, this, &KeymapEditorWindow::setStatus);
    connect(m_canvas, &KeymapCanvas::selectionChanged, this, [this](int) {
        updateActions();
        syncPropertyPanel();
    });
    connect(m_canvas, &KeymapCanvas::profileChanged, this, [this] {
        syncPropertyPanel();
        syncMouseLockControls();
        setDirty(true);
        setStatus(QCoreApplication::translate("rs4a", "布局已修改，点击“保存”写入配置"));
    });

    for (ElaDoubleSpinBox* spin : {m_xSpin, m_ySpin, m_toXSpin, m_toYSpin,
                                   m_radiusSpin, m_sensitivitySpin, m_opacitySpin})
    {
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                [this](double) { applyControlFromPanel(); });
        connect(spin, &QAbstractSpinBox::editingFinished, this,
                [this] { applyControlFromPanel(); });
    }
    connect(m_durationSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyControlFromPanel(); });
    connect(m_durationSpin, &QAbstractSpinBox::editingFinished, this,
            [this] { applyControlFromPanel(); });
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    connect(m_showHintCheck, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState state) {
        if (m_updatingProperties || state == Qt::PartiallyChecked)
        {
            return;
        }
        applyControlFromPanel();
    });
#else
    connect(m_showHintCheck, &QCheckBox::stateChanged, this, [this](int state) {
        if (m_updatingProperties || state == Qt::PartiallyChecked)
        {
            return;
        }
        applyControlFromPanel();
    });
#endif
    connect(m_showHintCheck, &QCheckBox::clicked, this, [this](bool) {
        if (m_updatingProperties)
        {
            return;
        }
        if (m_showHintCheck->checkState() == Qt::PartiallyChecked)
        {
            {
                const QScopedValueRollback<bool> guard(m_updatingProperties, true);
                m_showHintCheck->setCheckState(Qt::Checked);
            }
            applyControlFromPanel();
        }
    });
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    connect(m_fireKeyCheck, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState state) {
        if (m_updatingProperties || state == Qt::PartiallyChecked)
        {
            return;
        }
        applyControlFromPanel();
    });
#else
    connect(m_fireKeyCheck, &QCheckBox::stateChanged, this, [this](int state) {
        if (m_updatingProperties || state == Qt::PartiallyChecked)
        {
            return;
        }
        applyControlFromPanel();
    });
#endif
    connect(m_fireKeyCheck, &QCheckBox::clicked, this, [this](bool) {
        if (m_updatingProperties)
        {
            return;
        }
        if (m_fireKeyCheck->checkState() == Qt::PartiallyChecked)
        {
            {
                const QScopedValueRollback<bool> guard(m_updatingProperties, true);
                m_fireKeyCheck->setCheckState(Qt::Checked);
            }
            applyControlFromPanel();
        }
    });
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    connect(m_unlockMouseCheck, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState state) {
        if (m_updatingProperties || state == Qt::PartiallyChecked)
        {
            return;
        }
        applyControlFromPanel();
    });
#else
    connect(m_unlockMouseCheck, &QCheckBox::stateChanged, this, [this](int state) {
        if (m_updatingProperties || state == Qt::PartiallyChecked)
        {
            return;
        }
        applyControlFromPanel();
    });
#endif
    connect(m_unlockMouseCheck, &QCheckBox::clicked, this, [this](bool) {
        if (m_updatingProperties)
        {
            return;
        }
        if (m_unlockMouseCheck->checkState() == Qt::PartiallyChecked)
        {
            {
                const QScopedValueRollback<bool> guard(m_updatingProperties, true);
                m_unlockMouseCheck->setCheckState(Qt::Checked);
            }
            applyControlFromPanel();
        }
    });
    connect(m_keyEdit, &QLineEdit::editingFinished, this, &KeymapEditorWindow::applyKeyFromPanel);
    connect(m_bindKeyButton, &QPushButton::clicked, this, [this] {
        if (m_canvas && !m_canvas->selectedIndices().isEmpty())
        {
            m_canvas->beginKeyCapture(m_canvas->selectedIndices());
        }
    });

    updateActions();
    syncPropertyPanel();
    refreshProfileBar();
    syncMouseLockControls();
}

KeymapEditorWindow::~KeymapEditorWindow()
{
    if (qApp)
    {
        qApp->removeEventFilter(this);
    }
}

bool KeymapEditorWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress && isVisible() && m_canvas
        && !m_canvas->isCapturingKey() && !QApplication::activeModalWidget())
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        auto* target = qobject_cast<QWidget*>(watched);
        if (keyEvent->key() == Qt::Key_Escape && !keyEvent->isAutoRepeat()
            && target && (target == this || isAncestorOf(target)))
        {
            close();
            keyEvent->accept();
            return true;
        }
    }
    return ElaWidget::eventFilter(watched, event);
}

void KeymapEditorWindow::setDirty(bool dirty)
{
    m_dirty = dirty;
    setWindowTitle(QCoreApplication::translate("rs4a", "按键映射 - %1%2")
                       .arg(m_profileKey, m_dirty ? QStringLiteral(" *") : QString()));
    refreshProfileBar();
}

void KeymapEditorWindow::closeEvent(QCloseEvent* event)
{
    if (!m_dirty)
    {
        ElaWidget::closeEvent(event);
        return;
    }

    ElaContentDialog dialog(this);
    dialog.setWindowTitle(QCoreApplication::translate("rs4a", "按键映射"));
    auto* body = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 24, 20, 14);
    layout->setSpacing(10);
    auto* title = new ElaText(QCoreApplication::translate("rs4a", "未保存的更改"), UiStyle::FontDialogTitle, body);
    title->setWordWrap(false);
    auto* message = new ElaText(
        QCoreApplication::translate("rs4a", "配置“%1”有未保存的更改，关闭前是否保存？").arg(m_profileKey),
        UiStyle::FontItemTitle, body);
    message->setWordWrap(false);
    layout->addWidget(title);
    layout->addWidget(message);
    layout->addStretch();
    dialog.setCentralWidget(body);
    dialog.setLeftButtonText(QCoreApplication::translate("rs4a", "取消"));
    dialog.setMiddleButtonText(QCoreApplication::translate("rs4a", "不保存"));
    dialog.setRightButtonText(QCoreApplication::translate("rs4a", "保存"));

    bool discard = false;
    connect(&dialog, &ElaContentDialog::middleButtonClicked, &dialog, [&dialog, &discard]() {
        discard = true;
        dialog.close();
    });
    const bool accepted = dialog.exec() == QDialog::Accepted;
    if (accepted)
    {
        if (!save())
        {
            event->ignore();
            return;
        }
        ElaWidget::closeEvent(event);
        return;
    }
    if (!discard)
    {
        event->ignore();
        return;
    }
    ElaWidget::closeEvent(event);
}

void KeymapEditorWindow::refreshProfileBar()
{
    if (!m_canvas || !m_profileCombo)
    {
        return;
    }
    const QScopedValueRollback<bool> guard(m_updatingProfileBar, true);
    QStringList keys = KeymapProfile::profileNames();
    if (KeymapProfile::exists(m_profileKey) && !keys.contains(m_profileKey))
    {
        keys.prepend(m_profileKey);
    }
    m_profileCombo->clear();
    int currentIndex = -1;
    for (const QString& key : keys)
    {
        const QString text = (key == m_profileKey && m_dirty)
            ? key + QStringLiteral(" *")
            : key;
        m_profileCombo->addItem(text, key);
        if (key == m_profileKey)
        {
            currentIndex = m_profileCombo->count() - 1;
        }
    }
    m_profileCombo->setCurrentIndex(currentIndex);
    const bool hasTarget = !m_targetKey.isEmpty();
    const KeymapBinding binding =
        hasTarget ? KeymapProfile::bindingForTarget(m_targetKey) : KeymapBinding{};
    m_enabledCheck->setEnabled(hasTarget);
    m_enabledCheck->setChecked(hasTarget && binding.enabled
                               && binding.profileKey == m_profileKey);
    const KeymapProfile& profile = m_canvas->profile();
    m_showHintsCheck->setChecked(profile.hints);
}

void KeymapEditorWindow::switchProfile(const QString& key)
{
    if (key.isEmpty() || key == m_profileKey || !m_canvas)
    {
        return;
    }
    m_profileKey = key;
    KeymapProfile profile = KeymapProfile::load(m_profileKey);
    if (profile.package.isEmpty())
    {
        profile.package = m_profileKey;
    }
    m_canvas->setProfile(profile);
    m_canvas->setSelectedIndex(-1);
    m_dirty = false;
    setWindowTitle(QCoreApplication::translate("rs4a", "按键映射 - %1").arg(m_profileKey));
    syncPropertyPanel();
    syncMouseLockControls();
    if (!m_targetKey.isEmpty())
    {
        KeymapProfile::assignProfileToTarget(m_targetKey, m_profileKey);
    }
    refreshProfileBar();
    if (!m_targetKey.isEmpty())
    {
        emit profileActivated(m_targetKey, m_profileKey);
    }
}

bool KeymapEditorWindow::importProfileFile(const QString& path)
{
    if (!QFileInfo::exists(path) || !m_canvas)
    {
        return false;
    }
    KeymapProfile profile = KeymapProfile::loadFromFile(path);
    profile.package = m_profileKey;
    m_canvas->setProfile(profile);
    m_canvas->setSelectedIndex(-1);
    syncPropertyPanel();
    syncMouseLockControls();
    setDirty(true);
    setStatus(QCoreApplication::translate("rs4a", "已导入：%1").arg(QDir::toNativeSeparators(path)));
    return true;
}

bool KeymapEditorWindow::exportProfileFile(const QString& path) const
{
    if (!m_canvas || path.isEmpty())
    {
        return false;
    }
    KeymapProfile profile = m_canvas->profile();
    profile.package = m_profileKey;
    return profile.saveToFile(path);
}

bool KeymapEditorWindow::deleteCurrentProfile()
{
    if (!KeymapProfile::exists(m_profileKey))
    {
        return false;
    }
    const QString deletedKey = m_profileKey;
    if (!KeymapProfile::remove(deletedKey))
    {
        setStatus(QCoreApplication::translate("rs4a", "删除失败：%1").arg(deletedKey));
        return false;
    }
    if (!m_targetKey.isEmpty())
    {
        const KeymapBinding fallback = KeymapProfile::bindingForTarget(m_targetKey);
        m_profileKey = fallback.profileKey;
    }
    KeymapProfile fresh = KeymapProfile::load(m_profileKey);
    if (fresh.package.isEmpty())
    {
        fresh.package = m_profileKey;
    }
    m_canvas->setProfile(fresh);
    m_canvas->setSelectedIndex(-1);
    m_dirty = false;
    setWindowTitle(QCoreApplication::translate("rs4a", "按键映射 - %1").arg(m_profileKey));
    syncPropertyPanel();
    syncMouseLockControls();
    refreshProfileBar();
    if (!m_targetKey.isEmpty())
    {
        emit profileActivated(m_targetKey, m_profileKey);
    }
    setStatus(QCoreApplication::translate("rs4a", "已删除配置：%1").arg(deletedKey));
    return true;
}

void KeymapEditorWindow::setStatus(const QString& message)
{
    if (m_statusLabel)
    {
        m_statusLabel->setText(message);
    }
}

void KeymapEditorWindow::updateActions()
{
    if (m_deleteButton)
    {
        m_deleteButton->setEnabled(m_canvas && !m_canvas->selectedIndices().isEmpty());
    }
}

void KeymapEditorWindow::syncPropertyPanel()
{
    if (!m_canvas || !m_propertyForm || !m_propertyType)
    {
        return;
    }
    const QScopedValueRollback<bool> guard(m_updatingProperties, true);
    const QList<int>& selected = m_canvas->selectedIndices();
    const QList<KeymapControl>& controls = m_canvas->profile().controls;
    QList<const KeymapControl*> sel;
    for (int index : selected)
    {
        if (index >= 0 && index < controls.size())
        {
            sel.append(&controls.at(index));
        }
    }
    const bool valid = !sel.isEmpty();
    const QString mixedText = QCoreApplication::translate("rs4a", "[多个值...]");

    const QList<ElaDoubleSpinBox*> allSpins{m_xSpin, m_ySpin, m_toXSpin, m_toYSpin,
                                            m_radiusSpin, m_sensitivitySpin, m_opacitySpin};
    for (ElaDoubleSpinBox* spin : allSpins)
    {
        spin->setEnabled(valid);
    }
    m_durationSpin->setEnabled(valid);
    m_keyEdit->setEnabled(valid);
    m_showHintCheck->setEnabled(valid);
    m_bindKeyButton->setEnabled(valid);
    m_xUnitCombo->setEnabled(valid);
    m_yUnitCombo->setEnabled(valid);
    m_pinchDirectionCombo->setEnabled(valid);

    if (!valid)
    {
        m_toXUnitCombo->setEnabled(false);
        m_toYUnitCombo->setEnabled(false);
        m_radiusUnitCombo->setEnabled(false);
        m_pinchDirectionCombo->setEnabled(false);
        m_pinchDirectionCombo->setCurrentIndex(-1);
        m_lookWheelCombo->setEnabled(false);
        m_lookWheelCombo->setCurrentIndex(-1);
        m_fireKeyCheck->setEnabled(false);
        m_fireKeyCheck->setCheckState(Qt::Unchecked);
        m_unlockMouseCheck->setEnabled(false);
        m_unlockMouseCheck->setCheckState(Qt::Unchecked);
        m_propertyType->setText(QCoreApplication::translate("rs4a", "未选择控件"));
        m_xSpin->setValue(0.0);
        m_ySpin->setValue(0.0);
        m_toXSpin->setValue(0.0);
        m_toYSpin->setValue(0.0);
        m_radiusSpin->setValue(14.0);
        m_sensitivitySpin->setValue(1.0);
        m_durationSpin->setValue(150);
        m_opacitySpin->setValue(100.0);
        m_showHintCheck->setCheckState(Qt::Unchecked);
        m_keyEdit->clear();
        m_propertyForm->setRowVisible(m_toXField, false);
        m_propertyForm->setRowVisible(m_toYField, false);
        m_propertyForm->setRowVisible(m_radiusField, false);
        m_propertyForm->setRowVisible(m_sensitivitySpin, false);
        m_propertyForm->setRowVisible(m_durationSpin, false);
        m_propertyForm->setRowVisible(m_opacitySpin, false);
        m_propertyForm->setRowVisible(m_showHintCheck, false);
        m_propertyForm->setRowVisible(m_pinchDirectionCombo, false);
        m_propertyForm->setRowVisible(m_lookWheelCombo, false);
        m_propertyForm->setRowVisible(m_keyRow, false);
        m_propertyForm->setRowVisible(m_fireKeyCheck, false);
        m_propertyForm->setRowVisible(m_unlockMouseCheck, false);
        return;
    }

    bool pinchGroup = sel.size() >= 2
        && sel.first()->gesture.kind == QStringLiteral("pinch")
        && sel.first()->gesture.isValid();
    for (const KeymapControl* control : sel)
    {
        if (!control->gesture.sameGroup(sel.first()->gesture))
        {
            pinchGroup = false;
            break;
        }
    }
    int pinchDirection = -1;
    if (pinchGroup && sel.size() == 2)
    {
        const QSize frame = m_canvas->framePixelSize();
        const double w = qMax(1, frame.width());
        const double h = qMax(1, frame.height());
        const QLineF starts(QPointF(sel.at(0)->x * w, sel.at(0)->y * h),
                            QPointF(sel.at(1)->x * w, sel.at(1)->y * h));
        const QLineF ends(QPointF(sel.at(0)->toX * w, sel.at(0)->toY * h),
                          QPointF(sel.at(1)->toX * w, sel.at(1)->toY * h));
        if (ends.length() < starts.length() - 0.5)
        {
            pinchDirection = static_cast<int>(PinchDirection::Inward);
        }
        else if (ends.length() > starts.length() + 0.5)
        {
            pinchDirection = static_cast<int>(PinchDirection::Outward);
        }
    }

    if (sel.size() == 1)
    {
        m_propertyType->setText(QStringLiteral("%1 · #%2")
                                    .arg(KeymapControl::displayName(sel.first()->type))
                                    .arg(selected.first() + 1));
    }
    else if (pinchGroup)
    {
        QString label = QCoreApplication::translate("rs4a", "双指滑动");
        if (pinchDirection == static_cast<int>(PinchDirection::Inward))
        {
            label = QCoreApplication::translate("rs4a", "双指内滑");
        }
        else if (pinchDirection == static_cast<int>(PinchDirection::Outward))
        {
            label = QCoreApplication::translate("rs4a", "双指外滑");
        }
        QStringList numbers;
        for (int index : selected)
        {
            numbers.append(QStringLiteral("#%1").arg(index + 1));
        }
        m_propertyType->setText(QStringLiteral("%1 · %2").arg(label, numbers.join(QLatin1Char('/'))));
    }
    else
    {
        m_propertyType->setText(QCoreApplication::translate("rs4a", "已选择 %1 个控件").arg(sel.size()));
    }

    bool allSwipe = true;
    bool allNonSwipe = true;
    bool allLook = true;
    bool allAction = true;
    for (const KeymapControl* control : sel)
    {
        if (control->type != KeymapControl::Type::Swipe)
        {
            allSwipe = false;
        }
        else
        {
            allNonSwipe = false;
        }
        if (control->type != KeymapControl::Type::Look)
        {
            allLook = false;
        }
        if (control->type != KeymapControl::Type::Tap
            && control->type != KeymapControl::Type::Swipe)
        {
            allAction = false;
        }
    }
    m_toXUnitCombo->setEnabled(allSwipe);
    m_toYUnitCombo->setEnabled(allSwipe);
    m_radiusUnitCombo->setEnabled(allNonSwipe);
    m_propertyForm->setRowVisible(m_toXField, allSwipe);
    m_propertyForm->setRowVisible(m_toYField, allSwipe);
    m_propertyForm->setRowVisible(m_radiusField, allNonSwipe);
    m_propertyForm->setRowVisible(m_sensitivitySpin, allLook);
    m_propertyForm->setRowVisible(m_durationSpin, allSwipe);
    m_propertyForm->setRowVisible(m_opacitySpin, true);
    m_propertyForm->setRowVisible(m_showHintCheck, true);
    m_propertyForm->setRowVisible(m_pinchDirectionCombo, pinchGroup);
    m_pinchDirectionCombo->setEnabled(pinchGroup);
    m_pinchDirectionCombo->setCurrentIndex(pinchGroup
        ? m_pinchDirectionCombo->findData(pinchDirection)
        : -1);

    m_propertyForm->setRowVisible(m_keyRow, !allLook);
    m_keyEdit->setEnabled(!allLook);
    m_bindKeyButton->setEnabled(!allLook);
    m_propertyForm->setRowVisible(m_lookWheelCombo, allLook);
    m_lookWheelCombo->setEnabled(allLook);
    if (allLook)
    {
        const int firstWheel = static_cast<int>(sel.first()->lookWheelMode);
        bool mixedWheel = false;
        for (const KeymapControl* control : sel)
        {
            if (static_cast<int>(control->lookWheelMode) != firstWheel)
            {
                mixedWheel = true;
                break;
            }
        }
        m_lookWheelCombo->setCurrentIndex(mixedWheel
            ? -1 : m_lookWheelCombo->findData(firstWheel));
    }
    else
    {
        m_lookWheelCombo->setCurrentIndex(-1);
    }

    m_propertyForm->setRowVisible(m_fireKeyCheck, allAction);
    m_fireKeyCheck->setEnabled(allAction);
    if (allAction)
    {
        const bool firstFire = sel.first()->fireKey;
        bool mixedFire = false;
        for (const KeymapControl* control : sel)
        {
            if (control->fireKey != firstFire)
            {
                mixedFire = true;
                break;
            }
        }
        m_fireKeyCheck->setCheckState(mixedFire ? Qt::PartiallyChecked
                                                : (firstFire ? Qt::Checked : Qt::Unchecked));
    }
    else
    {
        m_fireKeyCheck->setCheckState(Qt::Unchecked);
    }

    m_propertyForm->setRowVisible(m_unlockMouseCheck, allAction);
    m_unlockMouseCheck->setEnabled(allAction);
    if (allAction)
    {
        const bool firstUnlock = sel.first()->unlockMouse;
        bool mixedUnlock = false;
        for (const KeymapControl* control : sel)
        {
            if (control->unlockMouse != firstUnlock)
            {
                mixedUnlock = true;
                break;
            }
        }
        m_unlockMouseCheck->setCheckState(mixedUnlock ? Qt::PartiallyChecked
                                                      : (firstUnlock ? Qt::Checked : Qt::Unchecked));
    }
    else
    {
        m_unlockMouseCheck->setCheckState(Qt::Unchecked);
    }

    const auto mixedDouble = [&sel](auto getter, double* common) -> bool {
        const double first = getter(*sel.first());
        for (const KeymapControl* control : sel)
        {
            if (qAbs(getter(*control) - first) > 1e-6)
            {
                if (common)
                {
                    *common = first;
                }
                return true;
            }
        }
        if (common)
        {
            *common = first;
        }
        return false;
    };
    const auto readMetric = [](const KeymapControl& control, MetricField field,
                               double* raw, KeymapMetric::Unit* unit) {
        switch (field)
        {
        case MetricField::X:
            *raw = metricDisplayRaw(control.xMetric, control.x);
            *unit = metricDisplayUnit(control.xMetric);
            break;
        case MetricField::Y:
            *raw = metricDisplayRaw(control.yMetric, control.y);
            *unit = metricDisplayUnit(control.yMetric);
            break;
        case MetricField::ToX:
            *raw = metricDisplayRaw(control.toXMetric, control.toX);
            *unit = metricDisplayUnit(control.toXMetric);
            break;
        case MetricField::ToY:
            *raw = metricDisplayRaw(control.toYMetric, control.toY);
            *unit = metricDisplayUnit(control.toYMetric);
            break;
        case MetricField::Radius:
            *raw = metricDisplayRaw(control.radiusMetric, control.radius);
            *unit = metricDisplayUnit(control.radiusMetric);
            break;
        }
    };
    const auto mixedMetric = [&sel, &readMetric](MetricField field, double* rawOut,
                                                  KeymapMetric::Unit* unitOut,
                                                  bool* unitDiffOut) -> bool {
        double firstRaw = 0.0;
        KeymapMetric::Unit firstUnit = KeymapMetric::Unit::Percent;
        readMetric(*sel.first(), field, &firstRaw, &firstUnit);
        bool mixed = false;
        bool unitDiff = false;
        for (const KeymapControl* control : sel)
        {
            double raw = 0.0;
            KeymapMetric::Unit unit = KeymapMetric::Unit::Percent;
            readMetric(*control, field, &raw, &unit);
            if (qAbs(raw - firstRaw) > 1e-6)
            {
                mixed = true;
            }
            if (unit != firstUnit)
            {
                unitDiff = true;
                mixed = true;
            }
        }
        *rawOut = firstRaw;
        *unitOut = firstUnit;
        if (unitDiffOut)
        {
            *unitDiffOut = unitDiff;
        }
        return mixed;
    };

    const auto configureMetricSpin = [this](ElaDoubleSpinBox* spin, MetricField field,
                                            KeymapMetric::Unit unit) {
        const QSize frame = m_canvas->framePixelSize();
        const bool horizontal = field == MetricField::X || field == MetricField::ToX;
        const double extent = horizontal ? qMax(1.0, double(frame.width()))
                                         : qMax(1.0, double(frame.height()));
        if (field == MetricField::Radius)
        {
            if (unit == KeymapMetric::Unit::Pixel)
            {
                spin->setDecimals(1);
                spin->setSingleStep(1.0);
                spin->setRange(0.1, extent);
            }
            else
            {
                spin->setDecimals(2);
                spin->setSingleStep(0.5);
                spin->setRange(0.1, 100.0);
            }
        }
        else if (unit == KeymapMetric::Unit::Pixel)
        {
            spin->setDecimals(1);
            spin->setSingleStep(1.0);
            spin->setRange(-extent, extent);
        }
        else
        {
            spin->setDecimals(2);
            spin->setSingleStep(0.1);
            spin->setRange(-100.0, 100.0);
        }
    };
    const auto setMixedLine = [&mixedText](ElaDoubleSpinBox* spin, bool mixed, double raw) {
        spin->setValue(raw);
        if (mixed)
        {
            if (QLineEdit* edit = spin->findChild<QLineEdit*>())
            {
                edit->setText(mixedText);
            }
        }
    };
    const auto setUnitCombo = [](ElaComboBox* combo, KeymapMetric::Unit unit, bool unitDiff) {
        combo->setCurrentIndex(unitDiff ? 2
                                        : (unit == KeymapMetric::Unit::Pixel ? 1 : 0));
    };

    double rawX = 0.0, rawY = 0.0, rawToX = 0.0, rawToY = 0.0, rawRadius = 0.0;
    KeymapMetric::Unit unitX = KeymapMetric::Unit::Percent;
    KeymapMetric::Unit unitY = KeymapMetric::Unit::Percent;
    KeymapMetric::Unit unitToX = KeymapMetric::Unit::Percent;
    KeymapMetric::Unit unitToY = KeymapMetric::Unit::Percent;
    KeymapMetric::Unit unitRadius = KeymapMetric::Unit::Percent;
    bool unitDiffX = false, unitDiffY = false, unitDiffToX = false;
    bool unitDiffToY = false, unitDiffRadius = false;
    const bool mixX = mixedMetric(MetricField::X, &rawX, &unitX, &unitDiffX);
    const bool mixY = mixedMetric(MetricField::Y, &rawY, &unitY, &unitDiffY);
    bool mixToX = false, mixToY = false, mixRadius = false;
    if (allSwipe)
    {
        mixToX = mixedMetric(MetricField::ToX, &rawToX, &unitToX, &unitDiffToX);
        mixToY = mixedMetric(MetricField::ToY, &rawToY, &unitToY, &unitDiffToY);
    }
    if (allNonSwipe)
    {
        mixRadius = mixedMetric(MetricField::Radius, &rawRadius, &unitRadius, &unitDiffRadius);
    }
    configureMetricSpin(m_xSpin, MetricField::X, unitX);
    setMixedLine(m_xSpin, mixX, rawX);
    setUnitCombo(m_xUnitCombo, unitX, unitDiffX);
    configureMetricSpin(m_ySpin, MetricField::Y, unitY);
    setMixedLine(m_ySpin, mixY, rawY);
    setUnitCombo(m_yUnitCombo, unitY, unitDiffY);
    if (allSwipe)
    {
        configureMetricSpin(m_toXSpin, MetricField::ToX, unitToX);
        setMixedLine(m_toXSpin, mixToX, rawToX);
        setUnitCombo(m_toXUnitCombo, unitToX, unitDiffToX);
        configureMetricSpin(m_toYSpin, MetricField::ToY, unitToY);
        setMixedLine(m_toYSpin, mixToY, rawToY);
        setUnitCombo(m_toYUnitCombo, unitToY, unitDiffToY);
    }
    if (allNonSwipe)
    {
        configureMetricSpin(m_radiusSpin, MetricField::Radius, unitRadius);
        setMixedLine(m_radiusSpin, mixRadius, rawRadius);
        setUnitCombo(m_radiusUnitCombo, unitRadius, unitDiffRadius);
    }

    double sensitivity = 0.0;
    double duration = 0.0;
    double opacity = 0.0;
    const bool mixOpacity = mixedDouble([](const KeymapControl& c) { return c.opacity; }, &opacity);
    bool mixSensitivity = false;
    bool mixDuration = false;
    if (allSwipe)
    {
        mixDuration = mixedDouble([](const KeymapControl& c) { return double(c.duration); }, &duration);
    }
    if (allLook)
    {
        mixSensitivity = mixedDouble([](const KeymapControl& c) { return c.sensitivity; }, &sensitivity);
    }
    m_sensitivitySpin->setValue(sensitivity);
    if (mixSensitivity)
    {
        if (QLineEdit* edit = m_sensitivitySpin->findChild<QLineEdit*>())
        {
            edit->setText(mixedText);
        }
    }
    m_opacitySpin->setValue(opacity * 100.0);
    if (mixOpacity)
    {
        if (QLineEdit* edit = m_opacitySpin->findChild<QLineEdit*>())
        {
            edit->setText(mixedText);
        }
    }
    m_durationSpin->setValue(qRound(duration));
    if (mixDuration)
    {
        if (QLineEdit* edit = m_durationSpin->findChild<QLineEdit*>())
        {
            edit->setText(mixedText);
        }
    }

    bool firstInvert = !sel.first()->showHint;
    bool mixInvert = false;
    for (const KeymapControl* control : sel)
    {
        if ((!control->showHint) != firstInvert)
        {
            mixInvert = true;
            break;
        }
    }
    m_showHintCheck->setCheckState(mixInvert ? Qt::PartiallyChecked
                                             : (firstInvert ? Qt::Checked : Qt::Unchecked));

    const auto keyText = [](const KeymapControl& control) {
        return control.type == KeymapControl::Type::Joystick
            ? control.keys.join(QLatin1Char(' '))
            : control.key;
    };
    const QString firstKey = keyText(*sel.first());
    bool mixKey = false;
    for (const KeymapControl* control : sel)
    {
        if (keyText(*control) != firstKey)
        {
            mixKey = true;
            break;
        }
    }
    m_keyEdit->setText(mixKey ? mixedText : firstKey);
}

void KeymapEditorWindow::syncMouseLockControls()
{
    if (!m_canvas || !m_unlockMouseButton || !m_unlockMouseModeCombo)
    {
        return;
    }
    const QScopedValueRollback<bool> guard(m_updatingMouseLockControls, true);
    const KeymapProfile& profile = m_canvas->profile();
    m_unlockMouseButton->setText(profile.freeCursor.isEmpty()
                                     ? QCoreApplication::translate("rs4a", "未设置")
                                     : profile.freeCursor);
    m_clearUnlockMouseButton->setEnabled(!profile.freeCursor.isEmpty());
    const int modeIndex = m_unlockMouseModeCombo->findData(
        static_cast<int>(profile.freeCursorMode));
    if (modeIndex >= 0)
    {
        m_unlockMouseModeCombo->setCurrentIndex(modeIndex);
    }
    if (m_disableImeOnMouseLockCheck)
    {
        m_disableImeOnMouseLockCheck->setChecked(profile.disableImeOnMouseLock);
    }
}

void KeymapEditorWindow::applyControlFromPanel()
{
    if (m_updatingProperties || !m_canvas)
    {
        return;
    }
    const QList<int> selected = m_canvas->selectedIndices();
    if (selected.isEmpty())
    {
        return;
    }
    const QList<KeymapControl>& controls = m_canvas->profile().controls;
    bool allSwipe = true;
    bool allNonSwipe = true;
    bool allLook = true;
    bool allAction = true;
    for (int index : selected)
    {
        if (index < 0 || index >= controls.size())
        {
            continue;
        }
        const KeymapControl& control = controls.at(index);
        if (control.type != KeymapControl::Type::Swipe)
        {
            allSwipe = false;
        }
        else
        {
            allNonSwipe = false;
        }
        if (control.type != KeymapControl::Type::Look)
        {
            allLook = false;
        }
        if (control.type != KeymapControl::Type::Tap
            && control.type != KeymapControl::Type::Swipe)
        {
            allAction = false;
        }
    }
    const Qt::CheckState invertState = m_showHintCheck->checkState();
    const bool applyInvert = invertState != Qt::PartiallyChecked;
    const Qt::CheckState fireState = m_fireKeyCheck->checkState();
    const bool applyFire = allAction && fireState != Qt::PartiallyChecked;
    const Qt::CheckState unlockState = m_unlockMouseCheck->checkState();
    const bool applyUnlock = allAction && unlockState != Qt::PartiallyChecked;
    const QString mixedText = QCoreApplication::translate("rs4a", "[多个值...]");
    const auto spinIsMixed = [&mixedText](QAbstractSpinBox* spin) {
        const QLineEdit* edit = spin ? spin->findChild<QLineEdit*>() : nullptr;
        return edit && edit->text() == mixedText;
    };
    const bool xMixed = spinIsMixed(m_xSpin);
    const bool yMixed = spinIsMixed(m_ySpin);
    const bool toXMixed = spinIsMixed(m_toXSpin);
    const bool toYMixed = spinIsMixed(m_toYSpin);
    const bool radiusMixed = spinIsMixed(m_radiusSpin);
    const bool sensitivityMixed = spinIsMixed(m_sensitivitySpin);
    const bool durationMixed = spinIsMixed(m_durationSpin);
    const bool opacityMixed = spinIsMixed(m_opacitySpin);

    const QSize frame = m_canvas->framePixelSize();
    const auto comboUnit = [](ElaComboBox* combo) {
        return combo && combo->currentData().toInt() == static_cast<int>(KeymapMetric::Unit::Pixel)
            ? KeymapMetric::Unit::Pixel
            : KeymapMetric::Unit::Percent;
    };
    const KeymapMetric::Unit unitX = comboUnit(m_xUnitCombo);
    const KeymapMetric::Unit unitY = comboUnit(m_yUnitCombo);
    const KeymapMetric::Unit unitToX = comboUnit(m_toXUnitCombo);
    const KeymapMetric::Unit unitToY = comboUnit(m_toYUnitCombo);
    const KeymapMetric::Unit unitRadius = comboUnit(m_radiusUnitCombo);
    const auto setPosition = [&frame](MetricField field, KeymapMetric& metric,
                                      double& normalized, double raw,
                                      KeymapMetric::Unit unit) {
        metric.unit = unit;
        metric.value = raw;
        metric.explicitValue = true;
        normalized = metricNormalizedFromRaw(field, raw, unit, frame);
    };

    QList<KeymapControl> updated;
    for (int index : selected)
    {
        if (index < 0 || index >= controls.size())
        {
            continue;
        }
        KeymapControl control = controls.at(index);
        if (!xMixed)
        {
            setPosition(MetricField::X, control.xMetric, control.x, m_xSpin->value(), unitX);
        }
        if (!yMixed)
        {
            setPosition(MetricField::Y, control.yMetric, control.y, m_ySpin->value(), unitY);
        }
        if (!opacityMixed)
        {
            control.opacity = m_opacitySpin->value() / 100.0;
        }
        if (applyInvert)
        {
            control.showHint = invertState != Qt::Checked;
        }
        if (applyFire)
        {
            control.fireKey = fireState == Qt::Checked;
        }
        if (applyUnlock)
        {
            control.unlockMouse = unlockState == Qt::Checked;
        }
        if (allSwipe)
        {
            if (!toXMixed)
            {
                setPosition(MetricField::ToX, control.toXMetric, control.toX,
                            m_toXSpin->value(), unitToX);
            }
            if (!toYMixed)
            {
                setPosition(MetricField::ToY, control.toYMetric, control.toY,
                            m_toYSpin->value(), unitToY);
            }
            if (!durationMixed)
            {
                control.duration = m_durationSpin->value();
            }
        }
        if (allNonSwipe)
        {
            if (!radiusMixed)
            {
                setPosition(MetricField::Radius, control.radiusMetric, control.radius,
                            m_radiusSpin->value(), unitRadius);
            }
            if (allLook && !sensitivityMixed)
            {
                control.sensitivity = m_sensitivitySpin->value();
            }
        }
        updated.append(control);
    }
    m_canvas->setControls(selected, updated);
}

void KeymapEditorWindow::applyUnitChange(int fieldInt)
{
    if (m_updatingProperties || !m_canvas)
    {
        return;
    }
    const MetricField field = static_cast<MetricField>(fieldInt);
    ElaComboBox* combo = nullptr;
    switch (field)
    {
    case MetricField::X: combo = m_xUnitCombo; break;
    case MetricField::Y: combo = m_yUnitCombo; break;
    case MetricField::ToX: combo = m_toXUnitCombo; break;
    case MetricField::ToY: combo = m_toYUnitCombo; break;
    case MetricField::Radius: combo = m_radiusUnitCombo; break;
    }
    if (!combo || combo->currentData().toInt() < 0)
    {
        syncPropertyPanel();
        return;
    }
    const KeymapMetric::Unit newUnit = combo->currentData().toInt()
            == static_cast<int>(KeymapMetric::Unit::Pixel)
        ? KeymapMetric::Unit::Pixel
        : KeymapMetric::Unit::Percent;
    const QSize frame = m_canvas->framePixelSize();
    const QList<int> selected = m_canvas->selectedIndices();
    const QList<KeymapControl>& controls = m_canvas->profile().controls;
    QList<KeymapControl> updated;
    for (int index : selected)
    {
        if (index < 0 || index >= controls.size())
        {
            continue;
        }
        KeymapControl control = controls.at(index);
        double normalized = 0.0;
        KeymapMetric* metric = nullptr;
        bool allowFromEnd = true;
        switch (field)
        {
        case MetricField::X:
            normalized = control.x;
            metric = &control.xMetric;
            break;
        case MetricField::Y:
            normalized = control.y;
            metric = &control.yMetric;
            break;
        case MetricField::ToX:
            normalized = control.toX;
            metric = &control.toXMetric;
            break;
        case MetricField::ToY:
            normalized = control.toY;
            metric = &control.toYMetric;
            break;
        case MetricField::Radius:
            normalized = control.radius;
            metric = &control.radiusMetric;
            allowFromEnd = false;
            break;
        }
        const double oldRaw = metricDisplayRaw(*metric, normalized);
        const bool fromEnd = allowFromEnd && oldRaw < 0.0;
        const double newRaw = metricRawForDisplay(field, normalized, newUnit, fromEnd, frame);
        metric->unit = newUnit;
        metric->value = newRaw;
        metric->explicitValue = true;
        updated.append(control);
    }
    m_canvas->setControls(selected, updated);
}

void KeymapEditorWindow::applyPinchDirection()
{
    if (m_updatingProperties || !m_canvas || !m_pinchDirectionCombo)
    {
        return;
    }
    const QList<int> selected = m_canvas->selectedIndices();
    const QList<KeymapControl>& controls = m_canvas->profile().controls;
    if (selected.size() != 2)
    {
        syncPropertyPanel();
        return;
    }
    const int first = selected.at(0);
    const int second = selected.at(1);
    if (first < 0 || second < 0 || first >= controls.size() || second >= controls.size())
    {
        syncPropertyPanel();
        return;
    }
    const KeymapGestureMeta& gesture = controls.at(first).gesture;
    if (gesture.kind != QStringLiteral("pinch") || !gesture.isValid()
        || !controls.at(second).gesture.sameGroup(gesture))
    {
        syncPropertyPanel();
        return;
    }
    const int target = m_pinchDirectionCombo->currentData().toInt();
    const bool targetInward = target == static_cast<int>(PinchDirection::Inward);
    const bool targetOutward = target == static_cast<int>(PinchDirection::Outward);
    if (!targetInward && !targetOutward)
    {
        syncPropertyPanel();
        return;
    }

    const QSize frame = m_canvas->framePixelSize();
    const double w = qMax(1, frame.width());
    const double h = qMax(1, frame.height());
    const QLineF starts(QPointF(controls.at(first).x * w, controls.at(first).y * h),
                        QPointF(controls.at(second).x * w, controls.at(second).y * h));
    const QLineF ends(QPointF(controls.at(first).toX * w, controls.at(first).toY * h),
                      QPointF(controls.at(second).toX * w, controls.at(second).toY * h));
    constexpr double kTolerance = 0.5;
    const bool already = targetInward ? ends.length() < starts.length() - kTolerance
                                      : ends.length() > starts.length() + kTolerance;
    if (already)
    {
        syncPropertyPanel();
        return;
    }

    QList<KeymapControl> updated;
    const bool opposite = targetInward ? ends.length() > starts.length() + kTolerance
                                       : ends.length() < starts.length() - kTolerance;
    if (opposite)
    {
        // 反向即可保持现有两指轨迹，只把每根手指的起点和终点互换。
        for (int index : selected)
        {
            KeymapControl control = controls.at(index);
            std::swap(control.x, control.toX);
            std::swap(control.y, control.toY);
            control.syncMetricsFromNormalized(w, h);
            updated.append(control);
        }
    }
    else
    {
        // 起止间距恰好相等时无法判断方向，围绕两指终点中点按目标方向重新展开。
        KeymapControl left = controls.at(first);
        KeymapControl right = controls.at(second);
        QPointF e0(left.toX * w, left.toY * h);
        QPointF e1(right.toX * w, right.toY * h);
        const QPointF mid = (e0 + e1) * 0.5;
        const QPointF axis = ends.length() > 1.0 ? (e1 - e0) / ends.length() : QPointF(1.0, 0.0);
        const double base = starts.length() > 1.0 ? starts.length() : w * 0.20;
        const double desired = base * (targetInward ? 0.45 : 1.5);
        const QPointF newE0 = mid - axis * (desired * 0.5);
        const QPointF newE1 = mid + axis * (desired * 0.5);
        left.toX = qBound(0.02, newE0.x() / w, 0.98);
        left.toY = qBound(0.02, newE0.y() / h, 0.98);
        right.toX = qBound(0.02, newE1.x() / w, 0.98);
        right.toY = qBound(0.02, newE1.y() / h, 0.98);
        left.syncMetricsFromNormalized(w, h);
        right.syncMetricsFromNormalized(w, h);
        updated.append(left);
        updated.append(right);
    }
    m_canvas->setControls(selected, updated);
}

void KeymapEditorWindow::applyLookWheelFromPanel()
{
    if (m_updatingProperties || !m_canvas || !m_lookWheelCombo)
    {
        return;
    }
    const QVariant data = m_lookWheelCombo->currentData();
    if (!data.isValid())
    {
        syncPropertyPanel();
        return;
    }
    const int modeValue = data.toInt();
    if (modeValue < static_cast<int>(LookWheelMode::None)
        || modeValue > static_cast<int>(LookWheelMode::Zoom))
    {
        syncPropertyPanel();
        return;
    }
    const QList<int> selected = m_canvas->selectedIndices();
    const QList<KeymapControl>& controls = m_canvas->profile().controls;
    QList<int> updatedIndices;
    QList<KeymapControl> updated;
    for (int index : selected)
    {
        if (index < 0 || index >= controls.size()
            || controls.at(index).type != KeymapControl::Type::Look)
        {
            continue;
        }
        KeymapControl control = controls.at(index);
        control.lookWheelMode = static_cast<LookWheelMode>(modeValue);
        updatedIndices.append(index);
        updated.append(control);
    }
    if (updated.isEmpty())
    {
        syncPropertyPanel();
        return;
    }
    m_canvas->setControls(updatedIndices, updated);
}

void KeymapEditorWindow::applyKeyFromPanel()
{
    if (m_updatingProperties || !m_canvas)
    {
        return;
    }
    const QList<int> selected = m_canvas->selectedIndices();
    if (selected.isEmpty())
    {
        return;
    }
    const QString text = m_keyEdit->text().trimmed();
    if (text == QCoreApplication::translate("rs4a", "[多个值...]"))
    {
        return;
    }
    const QList<KeymapControl>& controls = m_canvas->profile().controls;
    bool allJoystick = true;
    for (int index : selected)
    {
        if (index < 0 || index >= controls.size()
            || controls.at(index).type != KeymapControl::Type::Joystick)
        {
            allJoystick = false;
            break;
        }
    }
    QList<KeymapControl> updated;
    if (allJoystick)
    {
        QStringList keys = text.split(QRegularExpression(QStringLiteral("[\\s,/:]+")),
                                      Qt::SkipEmptyParts);
        if (keys.size() != 4)
        {
            setStatus(QCoreApplication::translate("rs4a", "摇杆需要四个按键（上/左/下/右），请用空格分隔"));
            syncPropertyPanel();
            return;
        }
        for (QString& key : keys)
        {
            key = KeymapKeys::canonical(key);
        }
        for (int index : selected)
        {
            KeymapControl control = controls.at(index);
            control.keys = keys;
            updated.append(control);
        }
    }
    else
    {
        for (int index : selected)
        {
            if (index < 0 || index >= controls.size())
            {
                continue;
            }
            KeymapControl control = controls.at(index);
            if (control.type != KeymapControl::Type::Joystick)
            {
                control.key = text.isEmpty() ? QString() : KeymapKeys::canonical(text);
            }
            updated.append(control);
        }
    }
    m_canvas->setControls(selected, updated);
    setStatus(QCoreApplication::translate("rs4a", "按键已更新"));
}

bool KeymapEditorWindow::save()
{
    if (!KeymapProfile::exists(m_profileKey))
    {
        const QString name = QInputDialog::getText(
            this, QCoreApplication::translate("rs4a", "保存配置"), QCoreApplication::translate("rs4a", "配置名称："),
            QLineEdit::Normal, m_profileKey);
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty())
        {
            setStatus(QCoreApplication::translate("rs4a", "已取消保存"));
            return false;
        }
        m_profileKey = trimmed;
    }
    return writeCurrentProfile();
}

bool KeymapEditorWindow::writeCurrentProfile()
{
    KeymapProfile profile = m_canvas->profile();
    profile.package = m_profileKey;
    const bool ok = profile.save(m_profileKey);
    if (ok)
    {
        const bool assigned = m_targetKey.isEmpty()
            || KeymapProfile::assignProfileToTarget(m_targetKey, m_profileKey);
        m_canvas->setProfile(profile);
        setStatus(assigned ? QCoreApplication::translate("rs4a", "已保存：%1").arg(m_profileKey)
                           : QCoreApplication::translate("rs4a", "已保存配置，但绑定窗口失败：%1").arg(m_profileKey));
        setDirty(false);
        emit profileSaved(m_profileKey);
    }
    else
    {
        setStatus(QCoreApplication::translate("rs4a", "保存失败：%1").arg(m_profileKey));
    }
    return ok;
}

KeymapEditorWindow* KeymapEditorWindow::openForProfile(const QString& targetKey,
                                                        const QImage& snapshot)
{
    const QString target = KeymapProfile::normalizeTarget(targetKey);
    auto& registry = editorRegistry();
    if (KeymapEditorWindow* existing = registry.value(target).data())
    {
        if (existing->isMinimized())
        {
            existing->showNormal();
        }
        existing->show();
        existing->raise();
        existing->activateWindow();
        return existing;
    }

    auto* editor = new KeymapEditorWindow(KeymapProfile::profileKeyForTarget(target), snapshot,
                                          target);
    editor->setAttribute(Qt::WA_DeleteOnClose, true);
    registry.insert(target, editor);
    QObject::connect(editor, &QObject::destroyed, [target] {
        editorRegistry().remove(target);
    });
    editor->show();
    editor->raise();
    editor->activateWindow();
    return editor;
}
