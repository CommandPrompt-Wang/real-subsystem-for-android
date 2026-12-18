// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef KEYMAPEDITOR_H
#define KEYMAPEDITOR_H

#include <QImage>
#include <QWidget>

#include "ElaWidget.h"
#include "keymapprofile.h"

class ElaPushButton;
class ElaText;
class ElaDoubleSpinBox;
class ElaSpinBox;
class ElaLineEdit;
class ElaCheckBox;
class ElaComboBox;
class QFormLayout;
class QPainter;
class QTimer;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;
class QPaintEvent;
class QCloseEvent;

/// 在快照上叠加并编辑按键控件的画布。
/// 坐标与 Profile 一样保存为归一化 0..1，画布只负责显示和鼠标交互。
class KeymapCanvas : public QWidget
{
    Q_OBJECT

public:
    explicit KeymapCanvas(QWidget* parent = nullptr);
    ~KeymapCanvas() override;

    void setSnapshot(const QImage& snapshot);
    QImage snapshot() const { return m_snapshot; }
    QSize framePixelSize() const { return m_snapshot.isNull() ? QSize(1600, 900) : m_snapshot.size(); }

    void setProfile(const KeymapProfile& profile);
    const KeymapProfile& profile() const { return m_profile; }

    void setSelectedIndex(int index);
    int selectedIndex() const { return m_selectedIndices.size() == 1 ? m_selectedIndices.first() : -1; }
    /// 多选（框选）后的全部选中索引；单选时只有一个，无选中为空。
    const QList<int>& selectedIndices() const { return m_selectedIndices; }
    void setSelectedIndices(const QList<int>& indices);
    bool isSelected(int index) const { return m_selectedIndices.contains(index); }
    void selectAll();
    bool isMarqueeActive() const { return m_marqueeActive; }
    QString overlayHintText() const { return m_overlayHintVisible ? m_overlayHint : QString(); }

    int addControl(KeymapControl::Type type);
    /// 添加双指滑动组合：默认向内滑动，可在属性中切换内/外。
    /// 返回第一个控件的索引；组合内是两个同 key 的普通 Swipe。
    int addPinchGesture(bool inward = true);
    bool setControl(int index, const KeymapControl& control);
    bool setControls(const QList<int>& indices, const QList<KeymapControl>& controls);
    bool removeSelected();

    QRectF snapshotRect() const;
    QPointF frameToWidget(double x, double y) const;
    QPointF widgetToNormalized(const QPointF& widgetPos) const;
    /// 选中状态下的 8 个缩放手柄所在外框（窗口坐标）。
    QRectF controlBounds(int index) const;

    bool isCapturingKey() const { return m_capturing; }
    bool isCapturingUnlockMouse() const { return m_capturing && m_captureUnlock; }
    void beginKeyCapture(int index);
    void beginKeyCapture(const QList<int>& indices);
    /// 捕获编辑器顶部的“解除鼠标锁定”独立按键（支持鼠标按键与组合键）。
    void beginUnlockMouseCapture();
    void cancelKeyCapture();

signals:
    void profileChanged();
    void selectionChanged(int index);
    void statusMessage(const QString& message);
    void keyCaptureChanged(bool active);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    enum class DragMode
    {
        None,
        Move,
        SwipeEnd,
        Resize
    };

    enum class ResizeHandle
    {
        None = -1,
        TopLeft = 0,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left
    };

    struct Hit
    {
        int index = -1;
        DragMode mode = DragMode::None;
        ResizeHandle handle = ResizeHandle::None;
    };

    Hit hitTest(const QPointF& pos) const;
    ResizeHandle hitTestHandle(const QPointF& pos) const;
    QRectF selectionBounds(int index) const;
    QPointF handleCenter(const QRectF& bounds, ResizeHandle handle) const;
    Qt::CursorShape cursorForResizeHandle(ResizeHandle handle) const;
    double minimumVisualRadius(const KeymapControl& control) const;
    double visualRadius(const KeymapControl& control) const;
    double visualRadiusAt(const KeymapControl& control, int index) const;
    void snapPoint(double x, double y, int skipIndex,
                   double* outX, double* outY, bool* snappedX, bool* snappedY) const;
    void clampCenter(double* x, double* y) const;
    void drawControl(QPainter& painter, const QRectF& frame, const KeymapControl& control,
                     bool selected, double radius) const;
    void drawSelectionFrame(QPainter& painter, int index, bool withHandles) const;
    void drawOverlayHint(QPainter& painter) const;
    void drawLabel(QPainter& painter, const QPointF& center, const QString& text) const;
    bool handleCaptureWheel(QWheelEvent* event);
    void acceptCapturedKey(const QString& name);
    void finishKeyCapture(bool applied);
    void nudgeSelected(double dx, double dy);
    QList<int> containedIndices(const QRectF& rect) const;
    /// 返回与 index 同属一个组合手势的全部控件索引（含自身）；普通控件返回空。
    QList<int> gestureGroupIndices(int index) const;
    QList<int> expandGestureSelection(const QList<int>& indices) const;
    bool selectionIsGestureGroup() const;
    QRectF marqueeRect() const;
    void showTransientHint(const QString& text, const QPointF& anchor);

    QImage m_snapshot;
    KeymapProfile m_profile;
    QList<int> m_selectedIndices;

    int m_dragIndex = -1;
    DragMode m_dragMode = DragMode::None;
    ResizeHandle m_resizeHandle = ResizeHandle::None;
    QPointF m_dragStartNorm;
    double m_dragInitialX = 0.5;
    double m_dragInitialY = 0.5;
    double m_dragInitialToX = 0.5;
    double m_dragInitialToY = 0.5;
    double m_dragInitialRadius = 0.14;
    QList<int> m_dragSelection;
    QList<KeymapControl> m_dragInitialControls;

    bool m_marqueeActive = false;
    QPointF m_marqueeStart;
    QPointF m_marqueeCurrent;
    QString m_overlayHint;
    QPointF m_overlayHintAnchor;
    bool m_overlayHintVisible = false;
    QTimer* m_overlayHintTimer = nullptr;

    bool m_showGuideX = false;
    bool m_showGuideY = false;
    double m_guideX = 0.5;
    double m_guideY = 0.5;

    bool m_capturing = false;
    bool m_captureUnlock = false;
    bool m_wheelCaptureFilter = false;
    bool m_escapePending = false;
    QTimer* m_escapeCancelTimer = nullptr;
    QList<int> m_captureIndices;
    QStringList m_captureKeys;
    int m_captureModifierKey = -1;
    bool m_captureModifierDirty = false;
    bool m_captureModifierMulti = false;
};

/// 独立顶层按键映射编辑器窗口（不嵌入投屏窗口）。
class KeymapEditorWindow : public ElaWidget
{
    Q_OBJECT

public:
    explicit KeymapEditorWindow(const QString& profileKey, const QImage& snapshot,
                                const QString& targetKey = QString(),
                                QWidget* parent = nullptr);
    ~KeymapEditorWindow() override;

    /// 同一投屏目标只保留一个编辑器窗口；已打开时激活并复用。
    static KeymapEditorWindow* openForProfile(const QString& targetKey, const QImage& snapshot);

    QString profileKey() const { return m_profileKey; }
    QString targetKey() const { return m_targetKey; }
    KeymapCanvas* canvas() const { return m_canvas; }
    bool save();
    bool importProfileFile(const QString& path);
    bool exportProfileFile(const QString& path) const;
    bool deleteCurrentProfile();

signals:
    void profileSaved(const QString& profileKey);
    void profileActivated(const QString& targetKey, const QString& profileKey);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void setStatus(const QString& message);
    void updateActions();
    void syncPropertyPanel();
    void syncMouseLockControls();
    void applyControlFromPanel();
    void applyPinchDirection();
    void applyLookWheelFromPanel();
    void applyKeyFromPanel();
    void setDirty(bool dirty);
    void refreshProfileBar();
    void switchProfile(const QString& key);
    void applyUnitChange(int field);
    bool writeCurrentProfile();

    QString m_targetKey;
    QString m_profileKey;
    KeymapCanvas* m_canvas = nullptr;
    ElaCheckBox* m_enabledCheck = nullptr;
    ElaComboBox* m_profileCombo = nullptr;
    ElaPushButton* m_importButton = nullptr;
    ElaPushButton* m_exportButton = nullptr;
    ElaPushButton* m_saveButton = nullptr;
    ElaPushButton* m_saveAsButton = nullptr;
    ElaPushButton* m_deleteProfileButton = nullptr;
    ElaCheckBox* m_showHintsCheck = nullptr;
    ElaPushButton* m_unlockMouseButton = nullptr;
    ElaPushButton* m_clearUnlockMouseButton = nullptr;
    ElaComboBox* m_unlockMouseModeCombo = nullptr;
    ElaCheckBox* m_disableImeOnMouseLockCheck = nullptr;
    ElaPushButton* m_deleteButton = nullptr;
    ElaText* m_statusLabel = nullptr;
    bool m_dirty = false;
    bool m_updatingProfileBar = false;
    bool m_updatingMouseLockControls = false;

    QFormLayout* m_propertyForm = nullptr;
    ElaText* m_propertyType = nullptr;
    ElaDoubleSpinBox* m_xSpin = nullptr;
    ElaDoubleSpinBox* m_ySpin = nullptr;
    ElaDoubleSpinBox* m_toXSpin = nullptr;
    ElaDoubleSpinBox* m_toYSpin = nullptr;
    ElaDoubleSpinBox* m_radiusSpin = nullptr;
    ElaDoubleSpinBox* m_sensitivitySpin = nullptr;
    ElaDoubleSpinBox* m_opacitySpin = nullptr;
    ElaSpinBox* m_durationSpin = nullptr;
    ElaComboBox* m_xUnitCombo = nullptr;
    ElaComboBox* m_yUnitCombo = nullptr;
    ElaComboBox* m_toXUnitCombo = nullptr;
    ElaComboBox* m_toYUnitCombo = nullptr;
    ElaComboBox* m_radiusUnitCombo = nullptr;
    ElaComboBox* m_pinchDirectionCombo = nullptr;
    ElaComboBox* m_lookWheelCombo = nullptr;
    ElaCheckBox* m_fireKeyCheck = nullptr;
    ElaCheckBox* m_unlockMouseCheck = nullptr;
    QWidget* m_toXField = nullptr;
    QWidget* m_toYField = nullptr;
    QWidget* m_radiusField = nullptr;
    QWidget* m_keyRow = nullptr;
    ElaLineEdit* m_keyEdit = nullptr;
    ElaCheckBox* m_showHintCheck = nullptr;
    ElaPushButton* m_bindKeyButton = nullptr;
    bool m_updatingProperties = false;
};

#endif // KEYMAPEDITOR_H
