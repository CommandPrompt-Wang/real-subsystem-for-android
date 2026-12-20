// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MIRRORWINDOW_H
#define MIRRORWINDOW_H

#include <QImage>
#include <QMap>
#include <QString>
#include "ElaWidget.h"
#include "ElaAppBar.h"
#include "ElaTheme.h"
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QWindow>

#include "scrcpy/videodecoder.h"

class QLineEdit;
class QAction;
class QMenu;
class ElaToolButton;

class GpuMirrorView;
class CpuMirrorView;
class KeymapOverlay;
class QWidget;

/**
 * 一路投屏画面的承载窗口 —— 每路会话一个，独立顶层窗口。
 *
 * ## 为什么先不做 GPU 渲染
 *
 * 解码出来是 YUV 平面（见 videodecoder.h）。正经做法是把平面传成纹理、
 * 在 shader 里做色彩矩阵与上采样（scrcpy 就这么干）。但那要引 QRhi / OpenGL /
 * D3D，代码量与风险都上一个量级。
 *
 * **原型阶段先在 CPU 上转 RGB**：一次 1080p 转换在几毫秒量级，配合 60fps 够用，
 * 而且完全不引入渲染 API 依赖。等画面链路整体跑通了，再把 presentFrame() 内部
 * 换成 GPU 路径即可 —— **本类的对外接口不用动**（这正是让解码层只吐 YUV 的收益）。
 *
 * ## 缩放策略
 *
 * 保持宽高比（letterbox）：黑边填充、不拉伸。`KeepAspectRatio` 缩放。
 * 缩放模式（适应 / 铺满 / 原始尺寸）是后面要补的功能，接口预留在这里。
 */
class MirrorWindow : public ElaWidget
{
    Q_OBJECT

public:
    explicit MirrorWindow(QWidget* parent = nullptr, bool gpuRendering = false);
    ~MirrorWindow() override;

    /// 送一帧进来显示。YUV 平面上传到 GPU纹理，由片段着色器转换。
    void presentFrame(const QImage& frame);
    void presentFrameYuv(const Scrcpy::VideoFrame& frame);

    /// 还没有画面时显示的一行提示（例如"正在连接…"）。
    void setStatusText(const QString& text);
    /// Assign a stable Windows taskbar group for an Android package.
    QString setTaskbarAppPackage(const QString& package);
    /// 按键映射目标 key：应用窗口为包名，桌面窗口为 DESKTOP。
    void setKeymapProfileKey(const QString& key);
    /// 当前最近一帧设备画面的静态快照（用于独立按键映射编辑器）。
    QImage captureSnapshot(int maxLongSide = 1600) const;
    /// 当前用于输入映射的设备画面像素尺寸（与 mapFramePoint 使用的一致）。
    QSize inputFrameSize() const { return frameSizeForInput(); }

    /// 启用 flex display 后，窗口客户区尺寸变化时通知会话同步虚拟屏尺寸。
    void setFlexDisplay(bool flex);
    void setStreamClientResized(bool resized) { m_streamClientResized = resized; }
    void finishResizeMask();
    /// 扣除标题栏后的客户区物理像素尺寸，用于同步 flex 虚拟屏。
    QSize physicalContentSize() const;

    /// PC 输入法桥：设备侧焦点输入框的矩形（设备像素坐标，对应 frameSizeForInput()）。
    /// 传空矩形 = 当前没有输入框（失焦 / 非输入框）。
    void setImeFocusRect(const QRect& deviceRect);
    void setLocalImeEnabled(bool enabled);
    void releaseTouches();
    void setBackgroundAvailable(bool available);
    int minimizeForBackground();
    /// 当前是否按设置把 Windows 键交给投屏目标（禁用/仅全屏/始终）。
    bool windowsKeyPassthroughActive() const;
    /// 鼠标视角锁定：把系统光标固定在视角区域内并改为发送相对位移；false 时释放。
    void setKeymapMouseLock(bool locked, const QPointF& frameCenter, qreal frameRadius,
                            const QSize& frameSize);
    bool isKeymapMouseLocked() const { return m_keymapMouseLocked; }
    QPointF keymapMouseLockAnchor() const { return m_keymapLockAnchorWindow; }
    /// 低层键盘钩子捕获到 Windows 键后送入正常键盘通路；测试可直接调用。
    void deliverHookedWindowsKey(bool down);

signals:
    void inputsReleased();
    void localImeComposingChanged(bool composing);
    void penInput(quint8 action, quint8 tool, QPoint position, QSize size,
                  quint16 pressure, qint16 xTilt, qint16 yTilt, qint32 buttons);
    void touchInput(quint8 action, quint64 id, quint16 pressure, QPoint pos, QSize frameSize);
    void resizedTo(const QSize& size);
    void mouseInput(int action, int actionButton, int buttons,
                    const QPoint& position, const QSize& frameSize,
                    Qt::MouseButton qtButton, Qt::KeyboardModifiers modifiers);
    /// 鼠标锁定期间的相对移动（设备像素）；用于驱动视角手指。
    void mouseDeltaInput(const QPointF& frameDelta, const QSize& frameSize);
    void scrollInput(const QPoint& position, const QSize& frameSize,
                     float hScroll, float vScroll, int buttons,
                     Qt::KeyboardModifiers modifiers);
    void textInput(const QString& text);
    void keyInput(bool down, int qtKey, Qt::KeyboardModifiers modifiers, const QString& text);
    void backRequested();
    void rotateRequested();
    void backgroundRequested();
    /// PC 输入法组字提交（commitString）。会话应把它写进设备端焦点输入框。
    void imeCommit(const QString& text);
    /// 用户关掉了窗口 —— 会话应据此收尾，而不是留一个没有出口的流在跑。
    void closed();
    /// 当前按键映射配置被设置或编辑器保存后发出，会话据此重载映射引擎。
    void keymapProfileChanged(const QString& key);
    void keymapManualPauseChanged(bool paused);

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

private:
    void releaseTouchContacts();
    void reloadKeymapOverlay();
    void toggleKeymapEnabled();
    void showWindowMenu();
    void toggleFullScreen();
    void applyWindowMode();
    void updateAppBarVisibility();
    void updateFullScreenChromeHover(const QPoint& globalPos);
    bool suppressSynthesizedMouse(QMouseEvent* event);
    void releasePen();
    void updateResizeMask();
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    QWidget* m_resizeMask{nullptr};
    bool m_windowsKeyHookRegistered = false;
    bool m_interactiveResize = false;
    bool m_resizeFrameReady = false;
    void clearTaskbarAppId();
    QPoint mapFramePoint(const QPoint& windowPoint, bool allowOutside = false) const;
    void updateKeymapMouseLockGeometry();
    void releaseKeymapMouseLock();
    Qt::MouseButtons m_pressedMouseButtons = Qt::NoButton;
    bool m_keymapMouseLocked = false;
    bool m_keymapMouseGrabbed = false;
    QPointF m_keymapLockFrameCenter;
    qreal m_keymapLockFrameRadius = 0.0;
    QSize m_keymapLockFrameSize;
    QPointF m_keymapLockAnchorWindow;
    qreal m_keymapLockScaleX = 1.0;
    qreal m_keymapLockScaleY = 1.0;
    int m_wheelRestX = 0;
    int m_wheelRestY = 0;
    QSize frameSizeForInput() const;
    QRect contentRect() const;
    /// 设备矩形 → 窗口坐标（用于 inputMethodQuery(ImCursorRectangle)）。
    QRect mapDeviceRectToWindow(const QRect& deviceRect) const;

    GpuMirrorView* m_gpuView{nullptr};
    CpuMirrorView* m_cpuView{nullptr};
    KeymapOverlay* m_keymapOverlay{nullptr};
    QWidget* m_contentHost{nullptr};
    ElaAppBar* m_appBar{nullptr};
    QWidget* m_fullScreenAppBarBackdrop{nullptr};
    ElaToolButton* m_windowMenuButton{nullptr};
    QWidget* m_windowMenuButtonHost{nullptr};
    QPointer<QMenu> m_windowMenu;
    ElaToolButton* m_backgroundButton{nullptr};
    QWidget* m_backgroundButtonHost{nullptr};
    bool m_backgroundAvailable{false};
    bool m_fullScreenMode{false};
    bool m_fullScreenActionsVisible{false};
    bool m_maximizedBeforeFullScreen{false};
    qint64 m_fullScreenShortcutArmedAt{-1};
    qint64 m_keymapShortcutArmedAt{-1};
    int m_keymapToggleHeldKey{-1};
    QAction* m_keymapPauseAction{nullptr};
    QImage m_image;
    QString m_status;     ///< 无画面时的提示文字
    QString m_keymapProfileKey{QStringLiteral("DESKTOP")};
    void adjustForFrameRotation(const QSize& next);
    bool m_streamClientResized = false;
    bool m_adjustingFrameGeometry = false;
    QSize m_frameSize;
    QMap<int, QPoint> m_touches;
    Qt::MouseButtons m_suppressedMouseButtons = Qt::NoButton;
    bool m_penDown = false;
    bool m_penHover = false;
    quint8 m_penTool = 2;
    QPoint m_penPosition;
    bool m_flexDisplay = false;
    bool m_taskbarAppIdSet = false;
    ElaThemeType::ThemeMode m_themeMode{ElaThemeType::Light};

    /// PC 输入法桥：设备坐标下的焦点输入框矩形；空 = 没有可用输入框。
    QRect m_imeDeviceRect;
    bool m_imeComposing = false;
    void setImeComposing(bool composing);

    quint64 m_frames = 0;
};

#endif // MIRRORWINDOW_H
