// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include <QScopedValueRollback>
#include <QCoreApplication>
#include <QVBoxLayout>
#include <QIconEngine>
#include <QFontInfo>
#include "ElaMenu.h"
#include "ElaToolButton.h"
#include "mirrorwindow.h"
#include "keymapeditor.h"
#include "keymapoverlay.h"
#include "widgets/toast.h"

#include "scrcpy/scrcpyprotocol.h"
#include "scrcpy/yuvconvert.h"
#include "app/appconfig.h"
#include "app/logbus.h"
#include <QElapsedTimer>
#include <QHash>
#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#include <shellapi.h>
#include <propsys.h>
#include <propkey.h>
#include <propvarutil.h>
#endif

#include <QCloseEvent>
#include <QCryptographicHash>
#include <QCursor>
#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QLineEdit>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QPainter>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QTabletEvent>
#include <QKeyEvent>
#include <QInputMethodEvent>
#include <QWheelEvent>
#include <QGuiApplication>
#include <QApplication>
#include <QInputMethod>
#include <QScreen>
#include <QShowEvent>
#include <QtMath>

namespace {
// Fluent glyphs use the icon path: Ela's TextOnly path is deliberately left aligned.
class FluentTitleIcon final : public QIconEngine {
public:
    explicit FluentTitleIcon(char16_t glyph) : m_glyph(glyph) { }
    QIconEngine* clone() const override { return new FluentTitleIcon(m_glyph); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return result;
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        painter->save();
        QFont font(QStringLiteral("Segoe Fluent Icons"));
        if (QFontInfo(font).family().compare(font.family(), Qt::CaseInsensitive) != 0)
            font.setFamily(QStringLiteral("Segoe MDL2 Assets"));
        font.setPixelSize(qMax(1, qRound(rect.height() * 16.0 / 22.0)));
        painter->setFont(font);
        painter->setPen(eTheme->getThemeColor(eTheme->getThemeMode(), mode == QIcon::Disabled
            ? ElaThemeType::BasicTextDisable : ElaThemeType::BasicText));
        painter->drawText(rect, Qt::AlignCenter, QString(QChar(m_glyph)));
        painter->restore();
    }
private:
    char16_t m_glyph;
};
void setFluentTitleIcon(ElaToolButton* button, char16_t glyph)
{
    button->setProperty("ElaIconType", QVariant());
    button->setText(QString());
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIcon(QIcon(new FluentTitleIcon(glyph)));
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, button, [button, glyph] {
        button->setIcon(QIcon(new FluentTitleIcon(glyph)));
    });
}
// Opt-in diagnostic capture. No files are opened during normal execution.
void traceInput(const QString& line)
{
    const auto path = qEnvironmentVariable("RS4A_INPUT_TRACE");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) return;
    file.write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
                + QLatin1Char(' ') + line + QLatin1Char('\n')).toUtf8());
}
}


namespace {

qint32 qtKeyToAndroid(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return 29 + (key - Qt::Key_A);
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        if (key == Qt::Key_0) return 7;
        return 8 + (key - Qt::Key_1);
    }
    switch (key)
    {
    case Qt::Key_Space: return 62;
    case Qt::Key_Backspace: return 67;
    case Qt::Key_Tab: return 61;
    case Qt::Key_Return:
    case Qt::Key_Enter: return 66;
    case Qt::Key_Escape: return 111;
    case Qt::Key_Delete: return 112;
    case Qt::Key_Insert: return 124;
    case Qt::Key_Home: return 122;
    case Qt::Key_End: return 123;
    case Qt::Key_PageUp: return 92;
    case Qt::Key_PageDown: return 93;
    case Qt::Key_Left: return 21;
    case Qt::Key_Right: return 22;
    case Qt::Key_Up: return 19;
    case Qt::Key_Down: return 20;
    case Qt::Key_Shift: return 59;
    case Qt::Key_Control: return 113;
    case Qt::Key_Alt: return 57;
    case Qt::Key_Meta: return 117;
    case Qt::Key_CapsLock: return 115;
    case Qt::Key_NumLock: return 143;
    case Qt::Key_ScrollLock: return 116;
    case Qt::Key_F1: return 131;
    case Qt::Key_F2: return 132;
    case Qt::Key_F3: return 133;
    case Qt::Key_F4: return 134;
    case Qt::Key_F5: return 135;
    case Qt::Key_F6: return 136;
    case Qt::Key_F7: return 137;
    case Qt::Key_F8: return 138;
    case Qt::Key_F9: return 139;
    case Qt::Key_F10: return 140;
    case Qt::Key_F11: return 141;
    case Qt::Key_F12: return 142;
    case Qt::Key_Minus: return 69;
    case Qt::Key_Plus: return 70;
    case Qt::Key_Equal: return 70;
    case Qt::Key_Comma: return 55;
    case Qt::Key_Period: return 56;
    case Qt::Key_Slash: return 76;
    case Qt::Key_Backslash: return 73;
    case Qt::Key_Semicolon: return 74;
    case Qt::Key_Apostrophe: return 75;
    case Qt::Key_BracketLeft: return 71;
    case Qt::Key_BracketRight: return 72;
    case Qt::Key_Back: return 4;
    default: return 0;
    }
}

qint32 androidMetaState(Qt::KeyboardModifiers mods)
{
    qint32 state = 0;
    if (mods & Qt::ShiftModifier) state |= 1;
    if (mods & Qt::AltModifier) state |= 2;
    if (mods & Qt::ControlModifier) state |= 4096;
    if (mods & Qt::MetaModifier) state |= 65536;
    return state;
}

} // namespace

class CpuMirrorView : public QWidget
{
public:
    explicit CpuMirrorView(QWidget* parent = nullptr)
        : QWidget(parent)
    {
    setAttribute(Qt::WA_OpaquePaintEvent, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAutoFillBackground(false);
    }

    void presentFrame(const QImage& frame)
    {
        QMutexLocker locker(&m_mutex);
        m_frame = frame;
        update();
    }

    QImage snapshot() const
    {
        QMutexLocker locker(&m_mutex);
        return m_frame;
    }

    void setFlexDisplay(bool flex)
    {
        m_flexDisplay = flex;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QMutexLocker locker(&m_mutex);
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (m_frame.isNull())
        {
            return;
        }
        QSize scaled = m_frame.size();
        scaled.scale(rect().size(), Qt::KeepAspectRatio);
        QRect target(QPoint(0, 0), scaled);
        target.moveCenter(rect().center());
        painter.drawImage(target, m_frame);
    }

private:
    mutable QMutex m_mutex;
    QImage m_frame;
    bool m_flexDisplay = false;
};

class GpuMirrorView : public QOpenGLWidget, protected QOpenGLFunctions
{
public:
    explicit GpuMirrorView(QWidget* parent = nullptr)
        : QOpenGLWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void presentFrameYuv(const Scrcpy::VideoFrame& frame)
    {
        if (AppConfig::framePerformanceLog) m_presentTimer.start();
        QMutexLocker locker(&m_frameMutex);
        m_frame = frame;
        m_hasFrame = true;
        update();
    }

    QImage snapshotRgb(int maxLongSide) const
    {
        Scrcpy::VideoFrame frame;
        {
            QMutexLocker locker(&m_frameMutex);
            if (!m_hasFrame || !m_frame.isValid())
            {
                return {};
            }
            frame = m_frame;
        }
        QSize target = frame.size;
        if (maxLongSide > 0 && qMax(target.width(), target.height()) > maxLongSide)
        {
            target = target.scaled(maxLongSide, maxLongSide, Qt::KeepAspectRatio);
        }
        if (target.isEmpty())
        {
            return {};
        }
        QImage image(target, QImage::Format_RGB32);
        if (!Yuv::nv12ToRgb32(frame, image))
        {
            return {};
        }
        return image;
    }

    void setFlexDisplay(bool flex)
    {
        m_flexDisplay = flex;
    }

protected:
    void initializeGL() override
    {
        initializeOpenGLFunctions();
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glGenTextures(2, m_textures);

        m_shader = new QOpenGLShaderProgram(this);
        m_shader->addShaderFromSourceCode(QOpenGLShader::Vertex,
            "attribute vec4 aPosition;\n"
            "attribute vec2 aTexCoord;\n"
            "varying vec2 vTexCoord;\n"
            "void main() { gl_Position = aPosition; vTexCoord = aTexCoord; }\n");
        m_shader->addShaderFromSourceCode(QOpenGLShader::Fragment,
            "precision mediump float;\n"
            "varying vec2 vTexCoord;\n"
            "uniform sampler2D texY;\n"
            "uniform sampler2D texUV;\n"
            "void main() {\n"
            " float y = texture2D(texY, vTexCoord).r;\n"
            // GL_LUMINANCE_ALPHA 把交错 UV 的第一字节放到 .r、第二字节放到 .a。
            " vec4 uv = texture2D(texUV, vTexCoord);\n"
            " float u = uv.r - 0.5;\n"
            " float v = uv.a - 0.5;\n"
            " gl_FragColor = vec4(y + 1.403*v, y - 0.344*u - 0.714*v, y + 1.770*u, 1.0);\n"
            "}\n");
        m_shader->link();
    }

    void paintGL() override
    {
        QElapsedTimer paintTimer;
        paintTimer.start();
        glClear(GL_COLOR_BUFFER_BIT);
        // FFmpeg 的 Y/U/V 平面按实际像素宽度紧密打包；OpenGL 默认按 4 字节
        // 对齐解读纹理行，奇数宽度会让每一行偏移，表现为画面分块错位。
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (!m_hasFrame)
        {
            return;
        }

        Scrcpy::VideoFrame frame;
        {
            QMutexLocker locker(&m_frameMutex);
            frame = m_frame;
        }

        const int chromaWidth = (frame.size.width() + 1) / 2;
        const int chromaHeight = (frame.size.height() + 1) / 2;
        const bool resized = (m_textureSize != frame.size);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_textures[0]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (resized)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, frame.size.width(),
                         frame.size.height(), 0, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                         frame.yData());
        }
        else
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.size.width(),
                            frame.size.height(), GL_LUMINANCE, GL_UNSIGNED_BYTE,
                            frame.yData());
        }

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textures[1]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (resized)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA, chromaWidth,
                         chromaHeight, 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE,
                         frame.uvData());
        }
        else
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, chromaWidth, chromaHeight,
                            GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, frame.uvData());
        }
        m_textureSize = frame.size;

        m_shader->bind();
        m_shader->setUniformValue("texY", 0);
        m_shader->setUniformValue("texUV", 1);

        QSize scaled = frame.size;
        scaled.scale(size(), Qt::KeepAspectRatio);
        const float rw = float(scaled.width()) / float(qMax(1, width()));
        const float rh = float(scaled.height()) / float(qMax(1, height()));
        const GLfloat vertices[] = {
            -rw, -rh, 0.f, 1.f,
             rw, -rh, 1.f, 1.f,
            -rw,  rh, 0.f, 0.f,
             rw,  rh, 1.f, 0.f
        };
        m_shader->enableAttributeArray("aPosition");
        m_shader->setAttributeArray("aPosition", GL_FLOAT, vertices, 2, 4 * sizeof(GLfloat));
        m_shader->enableAttributeArray("aTexCoord");
        m_shader->setAttributeArray("aTexCoord", GL_FLOAT, vertices + 2, 2, 4 * sizeof(GLfloat));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        m_shader->disableAttributeArray("aPosition");
        m_shader->disableAttributeArray("aTexCoord");
        m_shader->release();
        if (AppConfig::framePerformanceLog) {
            m_paintMax = qMax(m_paintMax, paintTimer.elapsed());
            if (m_presentTimer.isValid()) m_presentMax = qMax(m_presentMax, m_presentTimer.elapsed());
            if (!m_reportTimer.isValid()) m_reportTimer.start();
            if (m_reportTimer.elapsed() >= 2000) {
                LogBus::instance()->append(QStringLiteral("D_FRAME render paintMax=%1ms presentToPaintMax=%2ms")
                    .arg(m_paintMax).arg(m_presentMax));
                m_paintMax = m_presentMax = 0;
                m_reportTimer.restart();
            }
        }
    }

private:
    mutable QMutex m_frameMutex;
    Scrcpy::VideoFrame m_frame;
    bool m_hasFrame = false;
    bool m_flexDisplay = false;
    GLuint m_textures[2]{};
    QOpenGLShaderProgram* m_shader = nullptr;
    QSize m_textureSize;
    QElapsedTimer m_presentTimer, m_reportTimer;
    qint64 m_paintMax = 0, m_presentMax = 0;
};

class WindowMenu final : public ElaMenu
{
public:
    explicit WindowMenu(QWidget* parent) : ElaMenu(parent) { }

protected:
    void showEvent(QShowEvent* event) override
    {
        // ElaMenu slides a pixmap in from outside its popup window. For a menu
        // anchored to the title bar that reads as a delayed or buried popup;
        // show the window menu immediately instead.
        move(pos().x() - 6, pos().y());
        QMenu::showEvent(event);
    }
};

class WindowBackdrop final : public QWidget
{
public:
    explicit WindowBackdrop(QWidget* parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), ElaThemeColor(eTheme->getThemeMode(), WindowBase));
    }
};

#ifdef Q_OS_WIN
namespace {

QHash<HWND, MirrorWindow*>& windowsKeyHookWindows()
{
    static QHash<HWND, MirrorWindow*> windows;
    return windows;
}

HHOOK g_windowsKeyHook = nullptr;
QPointer<MirrorWindow> g_windowsKeyDownWindow;

LRESULT CALLBACK mirrorKeyboardHookProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION)
    {
        const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (info && !(info->flags & LLKHF_INJECTED))
        {
            const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
            HWND foreground = GetForegroundWindow();
            MirrorWindow* window = windowsKeyHookWindows().value(foreground, nullptr);
            const bool active = window && window->windowsKeyPassthroughActive();
            if (!active)
            {
                if (g_windowsKeyDownWindow)
                {
                    const QPointer<MirrorWindow> old = g_windowsKeyDownWindow;
                    g_windowsKeyDownWindow = nullptr;
                    if (old)
                    {
                        old->deliverHookedWindowsKey(false);
                    }
                }
                return CallNextHookEx(g_windowsKeyHook, code, wParam, lParam);
            }
            if (g_windowsKeyDownWindow && g_windowsKeyDownWindow != window)
            {
                const QPointer<MirrorWindow> old = g_windowsKeyDownWindow;
                g_windowsKeyDownWindow = nullptr;
                if (old)
                {
                    old->deliverHookedWindowsKey(false);
                }
            }
            if (info->vkCode == VK_LWIN || info->vkCode == VK_RWIN)
            {
                if (down)
                {
                    if (!g_windowsKeyDownWindow)
                    {
                        g_windowsKeyDownWindow = window;
                        window->deliverHookedWindowsKey(true);
                    }
                }
                else if (g_windowsKeyDownWindow)
                {
                    const QPointer<MirrorWindow> old = g_windowsKeyDownWindow;
                    g_windowsKeyDownWindow = nullptr;
                    if (old)
                    {
                        old->deliverHookedWindowsKey(false);
                    }
                }
                return 1;
            }
        }
    }
    return CallNextHookEx(g_windowsKeyHook, code, wParam, lParam);
}

void registerWindowsKeyHook(HWND hwnd, MirrorWindow* window)
{
    if (!hwnd || !window)
    {
        return;
    }
    windowsKeyHookWindows().insert(hwnd, window);
    if (!g_windowsKeyHook)
    {
        g_windowsKeyHook = SetWindowsHookExW(WH_KEYBOARD_LL, mirrorKeyboardHookProc,
                                              GetModuleHandleW(nullptr), 0);
    }
}

void unregisterWindowsKeyHook(HWND hwnd, MirrorWindow* window)
{
    if (windowsKeyHookWindows().value(hwnd) == window)
    {
        windowsKeyHookWindows().remove(hwnd);
    }
    if (g_windowsKeyDownWindow == window)
    {
        g_windowsKeyDownWindow = nullptr;
    }
    if (windowsKeyHookWindows().isEmpty() && g_windowsKeyHook)
    {
        UnhookWindowsHookEx(g_windowsKeyHook);
        g_windowsKeyHook = nullptr;
    }
}

} // namespace
#endif

MirrorWindow::MirrorWindow(QWidget* parent, bool gpuRendering)
    : ElaWidget(parent)
{
#ifdef Q_OS_WIN
    // QOpenGLWidget 通过顶层窗口合成。在 Mica 扩展到客户区时，DWM 可能把
    // OpenGL 的黑色清屏层合成到自定义标题栏上。投屏窗口只用普通
    // 窗口背景，避免影响其余窗口。
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    const DWORD backdropNone = 1; // DWMSBT_NONE
    DwmSetWindowAttribute(hwnd, 38, &backdropNone, sizeof(backdropNone)); // DWMWA_SYSTEMBACKDROP_TYPE
    const BOOL micaOff = FALSE;
    DwmSetWindowAttribute(hwnd, 1029, &micaOff, sizeof(micaOff)); // DWMWA_MICA_EFFECT
    const MARGINS margins = {0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd, &margins);
#endif
    setWindowTitle(QCoreApplication::translate("rs4a", "桌面"));
    setAppBarHeight(45);
    m_appBar = findChild<ElaAppBar*>();

    m_themeMode = eTheme->getThemeMode();
    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode mode) {
                m_themeMode = mode;
                if (m_gpuView)
                {
                    m_gpuView->update();
                }
                if (m_fullScreenAppBarBackdrop)
                {
                    m_fullScreenAppBarBackdrop->update();
                }
                update();
            });
    setWindowButtonFlags(ElaAppBarType::RouteBackButtonHint
                         | ElaAppBarType::RouteForwardButtonHint
                         | ElaAppBarType::MinimizeButtonHint
                         | ElaAppBarType::MaximizeButtonHint
                         | ElaAppBarType::CloseButtonHint);
    if (ElaAppBar* appBar = findChild<ElaAppBar*>())
    {
        appBar->setRouteBackButtonEnable(true);
        appBar->setRouteForwardButtonEnable(true);
        for (auto* button : appBar->findChildren<ElaToolButton*>()) {
            if (button->property("ElaIconType").toString() != QString(QChar(static_cast<char32_t>(ElaIconType::ArrowRight)))) continue;
            button->setObjectName(QStringLiteral("RotateScreenButton"));
            button->setAccessibleName(QCoreApplication::translate("rs4a", "旋转屏幕"));
            button->setToolTip(QCoreApplication::translate("rs4a", "旋转屏幕"));
            button->setStyleSheet(QStringLiteral("#RotateScreenButton{background-color:transparent;}"));
            setFluentTitleIcon(button, 0xe895);
        }
    }
    connect(this, &ElaWidget::routeBackButtonClicked,
            this, &MirrorWindow::backRequested);
    connect(m_appBar, &ElaAppBar::routeForwardButtonClicked, this, &MirrorWindow::rotateRequested);
    m_backgroundButtonHost = new QWidget(m_appBar);
    m_backgroundButtonHost->setFixedWidth(40);
    auto* backgroundLayout = new QVBoxLayout(m_backgroundButtonHost);
    backgroundLayout->setContentsMargins(0, 0, 0, 0);
    backgroundLayout->setSpacing(0);
    m_backgroundButton = new ElaToolButton(m_backgroundButtonHost);
    m_backgroundButton->setObjectName(QStringLiteral("BackgroundTaskButton"));
    m_backgroundButton->setStyleSheet(QStringLiteral("#BackgroundTaskButton{background-color:transparent;}"));
    setFluentTitleIcon(m_backgroundButton, 0xe972);
    m_backgroundButton->setAccessibleName(QCoreApplication::translate("rs4a", "切到 Android 后台"));
    m_backgroundButton->setToolTip(QCoreApplication::translate("rs4a", "切至后台"));
    m_backgroundButton->setFixedSize(40, 30);
    // Match ElaAppBarPrivate::_createVLayout(): top aligned with stretch below.
    backgroundLayout->addWidget(m_backgroundButton);
    backgroundLayout->addStretch();
    m_appBar->setCustomWidget(ElaAppBarType::RightArea, m_backgroundButtonHost);
    m_backgroundButtonHost->hide();
    connect(m_backgroundButton, &ElaToolButton::clicked, this, &MirrorWindow::backgroundRequested);

    m_windowMenuButtonHost = new QWidget(m_appBar);
    m_windowMenuButtonHost->setFixedWidth(32);
    auto* windowMenuLayout = new QVBoxLayout(m_windowMenuButtonHost);
    windowMenuLayout->setContentsMargins(0, 0, 0, 0);
    windowMenuLayout->setSpacing(0);
    m_windowMenuButton = new ElaToolButton(m_windowMenuButtonHost);
    m_windowMenuButton->setObjectName(QStringLiteral("WindowMenuButton"));
    m_windowMenuButton->setStyleSheet(QStringLiteral("#WindowMenuButton{background-color:transparent;}"));
    setFluentTitleIcon(m_windowMenuButton, 0xe700);
    m_windowMenuButton->setAccessibleName(QCoreApplication::translate("rs4a", "窗口菜单"));
    m_windowMenuButton->setToolTip(QCoreApplication::translate("rs4a", "窗口菜单"));
    m_windowMenuButton->setFixedSize(32, 30);
    windowMenuLayout->addWidget(m_windowMenuButton);
    windowMenuLayout->addStretch();
    m_appBar->setCustomWidget(ElaAppBarType::LeftArea, m_windowMenuButtonHost);
    connect(m_windowMenuButton, &ElaToolButton::clicked, this, &MirrorWindow::showWindowMenu);

    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAutoFillBackground(false);
    resize(640, 400);
    setMinimumSize(320, 200);
    setMouseTracking(true);
    setTabletTracking(true);
    setAttribute(Qt::WA_AcceptTouchEvents);
    qApp->installEventFilter(this);
    setFocusPolicy(Qt::StrongFocus);
    m_contentHost = new QWidget(this);
    m_contentHost->setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_contentHost->setAttribute(Qt::WA_NoSystemBackground, true);
    m_contentHost->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_contentHost->setAutoFillBackground(true);
    m_contentHost->setStyleSheet(QStringLiteral("background-color: black;"));
    m_contentHost->setGeometry(contentRect());
    m_contentHost->raise();
    if (gpuRendering)
    {
        m_gpuView = new GpuMirrorView(m_contentHost);
        m_gpuView->setGeometry(m_contentHost->rect());
        m_gpuView->show();
        if (m_appBar)
        {
            m_appBar->raise();
        }
    }
    else
    {
        m_cpuView = new CpuMirrorView(m_contentHost);
        m_cpuView->setGeometry(m_contentHost->rect());
        m_cpuView->show();
        if (m_appBar)
        {
            m_appBar->raise();
        }
    }
    m_fullScreenAppBarBackdrop = new WindowBackdrop(this);
    m_fullScreenAppBarBackdrop->setObjectName(QStringLiteral("FullScreenAppBarBackdrop"));
    m_fullScreenAppBarBackdrop->hide();

    m_keymapOverlay = new KeymapOverlay(m_contentHost);
    m_keymapOverlay->setGeometry(m_contentHost->rect());
    m_keymapOverlay->show();
    m_keymapOverlay->raise();
    if (m_appBar)
    {
        m_appBar->raise();
    }
    m_keymapPauseAction = new QAction(QCoreApplication::translate("rs4a", "暂停按键映射"), this);
    m_keymapPauseAction->setObjectName(QStringLiteral("KeymapManualPause"));
    m_keymapPauseAction->setCheckable(true);
    m_keymapPauseAction->setShortcut(QKeySequence(Qt::Key_Pause));
    m_keymapPauseAction->setShortcutContext(Qt::WindowShortcut);
    m_keymapPauseAction->setAutoRepeat(false);
    addAction(m_keymapPauseAction);
    connect(m_keymapPauseAction, &QAction::toggled, this, [this](bool paused) {
        emit keymapManualPauseChanged(paused);
        Toast::show(this, Toast::Info, QCoreApplication::translate("rs4a", "按键映射"),
            paused ? QCoreApplication::translate("rs4a", "已暂停按键映射")
                   : QCoreApplication::translate("rs4a", "已恢复按键映射"));
    });
    reloadKeymapOverlay();
#ifdef Q_OS_WIN
    registerWindowsKeyHook(reinterpret_cast<HWND>(winId()), this);
    m_windowsKeyHookRegistered = true;
#endif
}

namespace {
class ResizeMask final : public QWidget
{
public:
    explicit ResizeMask(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("resizeMask"));
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        const int side = qMin(80, qMin(width(), height()));
        window()->windowIcon().paint(&painter,
            QRect((width() - side) / 2, (height() - side) / 2, side, side));
    }
};
}

void MirrorWindow::finishResizeMask()
{
    m_resizeFrameReady = true;
    updateResizeMask();
}

void MirrorWindow::updateResizeMask()
{
    if (m_resizeMask && m_resizeFrameReady && !m_interactiveResize)
    {
        m_resizeMask->hide();
    }
}

bool MirrorWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    const auto* msg = static_cast<MSG*>(message);
    if (msg->message == WM_ENTERSIZEMOVE)
    {
        m_interactiveResize = true;
    }
    else if (msg->message == WM_EXITSIZEMOVE)
    {
        m_interactiveResize = false;
        updateResizeMask();
    }
#endif
    return ElaWidget::nativeEvent(eventType, message, result);
}

MirrorWindow::~MirrorWindow()
{
    releaseKeymapMouseLock();
#ifdef Q_OS_WIN
    if (m_windowsKeyHookRegistered)
    {
        unregisterWindowsKeyHook(reinterpret_cast<HWND>(winId()), this);
        m_windowsKeyHookRegistered = false;
    }
#endif
    clearTaskbarAppId();
}

void MirrorWindow::updateKeymapMouseLockGeometry()
{
    if (m_keymapLockFrameSize.isEmpty())
    {
        return;
    }
    const QRect content = contentRect();
    QSizeF scaled(m_keymapLockFrameSize);
    scaled.scale(QSizeF(content.size()), Qt::KeepAspectRatio);
    QRectF target(QPointF(content.topLeft()), scaled);
    target.moveCenter(QRectF(content).center());
    m_keymapLockScaleX = scaled.width() > 0.0 ? m_keymapLockFrameSize.width() / scaled.width() : 1.0;
    m_keymapLockScaleY = scaled.height() > 0.0 ? m_keymapLockFrameSize.height() / scaled.height() : 1.0;
    m_keymapLockAnchorWindow = QPointF(
        target.left() + m_keymapLockFrameCenter.x() * scaled.width() / qMax(1, m_keymapLockFrameSize.width()),
        target.top() + m_keymapLockFrameCenter.y() * scaled.height() / qMax(1, m_keymapLockFrameSize.height()));
}

void MirrorWindow::releaseKeymapMouseLock()
{
    const bool wasLocked = m_keymapMouseLocked;
    m_keymapMouseLocked = false;
    if (m_keymapMouseGrabbed)
    {
        releaseMouse();
        m_keymapMouseGrabbed = false;
    }
    if (wasLocked)
    {
        unsetCursor();
    }
}

void MirrorWindow::setKeymapMouseLock(bool locked, const QPointF& frameCenter, qreal frameRadius,
                                      const QSize& frameSize)
{
    if (!locked)
    {
        releaseKeymapMouseLock();
        return;
    }
    if (frameSize.isEmpty())
    {
        releaseKeymapMouseLock();
        return;
    }
    m_keymapLockFrameCenter = frameCenter;
    m_keymapLockFrameRadius = frameRadius;
    m_keymapLockFrameSize = frameSize;
    updateKeymapMouseLockGeometry();
    m_keymapMouseLocked = true;
    setCursor(Qt::BlankCursor);
    if (isVisible() && !m_keymapMouseGrabbed)
    {
        grabMouse();
        m_keymapMouseGrabbed = true;
    }
    if (isVisible())
    {
        QCursor::setPos(mapToGlobal(m_keymapLockAnchorWindow.toPoint()));
    }
}

bool MirrorWindow::windowsKeyPassthroughActive() const
{
    switch (AppConfig::windowsKeyPassthrough)
    {
    case AppConfig::WindowsKeyPassthrough::Always:
        return true;
    case AppConfig::WindowsKeyPassthrough::FullscreenOnly:
        return m_fullScreenMode || isFullScreen();
    case AppConfig::WindowsKeyPassthrough::Disabled:
    default:
        return false;
    }
}

void MirrorWindow::deliverHookedWindowsKey(bool down)
{
    emit keyInput(down, Qt::Key_Meta, down ? Qt::MetaModifier : Qt::NoModifier, QString());
}

QString MirrorWindow::setTaskbarAppPackage(const QString& package)
{
#ifdef Q_OS_WIN
    const QString appId = QStringLiteral("RS4A.Android.") +
        QString::fromLatin1(QCryptographicHash::hash(package.toUtf8(), QCryptographicHash::Sha256).toHex());
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE)
    {
        return QCoreApplication::translate("rs4a", "COM 初始化失败：0x%1").arg(quint32(initialized), 8, 16, QLatin1Char('0'));
    }

    IPropertyStore* store = nullptr;
    HRESULT result = SHGetPropertyStoreForWindow(reinterpret_cast<HWND>(winId()),
                                                  IID_IPropertyStore, reinterpret_cast<void**>(&store));
    if (SUCCEEDED(result))
    {
        PROPVARIANT value;
        PropVariantInit(&value);
        const std::wstring id = appId.toStdWString();
        result = InitPropVariantFromString(id.c_str(), &value);
        if (SUCCEEDED(result))
        {
            result = store->SetValue(PKEY_AppUserModel_ID, value);
            PropVariantClear(&value);
        }
        store->Release();
    }
    if (SUCCEEDED(initialized)) CoUninitialize();
    if (FAILED(result))
    {
        return QCoreApplication::translate("rs4a", "设置任务栏分组失败：0x%1").arg(quint32(result), 8, 16, QLatin1Char('0'));
    }
    m_taskbarAppIdSet = true;
#else
    Q_UNUSED(package);
#endif
    return {};
}

void MirrorWindow::setKeymapProfileKey(const QString& key)
{
    m_keymapProfileKey = KeymapProfile::normalizeTarget(key);
    reloadKeymapOverlay();
}

void MirrorWindow::reloadKeymapOverlay()
{
    if (!m_keymapOverlay)
    {
        return;
    }
    KeymapProfile profile = KeymapProfile::loadForTarget(m_keymapProfileKey);
    m_keymapOverlay->setFrameSize(m_frameSize);
    m_keymapOverlay->setProfile(profile);
    m_keymapShortcutArmedAt = -1;
    if (m_keymapPauseAction) {
        m_keymapPauseAction->setChecked(false);
        m_keymapPauseAction->setEnabled(profile.enabled);
    }
    emit keymapProfileChanged(m_keymapProfileKey);
}

void MirrorWindow::toggleKeymapEnabled()
{
    const bool enable = !(m_keymapOverlay && m_keymapOverlay->profile().enabled);
    if (!KeymapProfile::setTargetEnabled(m_keymapProfileKey, enable))
    {
        Toast::show(this, Toast::Warning, QCoreApplication::translate("rs4a", "按键映射"),
                    enable ? QCoreApplication::translate(
                                 "rs4a", "当前窗口还没有已保存的按键映射配置，无法启用")
                           : QCoreApplication::translate("rs4a", "无法保存按键映射状态"));
        return;
    }
    reloadKeymapOverlay();
    Toast::show(this, Toast::Success, QCoreApplication::translate("rs4a", "按键映射"),
                enable ? QCoreApplication::translate("rs4a", "已启用按键映射")
                       : QCoreApplication::translate("rs4a", "已禁用按键映射"));
}

QImage MirrorWindow::captureSnapshot(int maxLongSide) const
{
    QImage image;
    if (m_gpuView)
    {
        image = m_gpuView->snapshotRgb(maxLongSide);
    }
    else if (m_cpuView)
    {
        image = m_cpuView->snapshot();
    }
    else
    {
        image = m_image;
    }
    if (!image.isNull() && maxLongSide > 0
        && qMax(image.width(), image.height()) > maxLongSide)
    {
        image = image.scaled(maxLongSide, maxLongSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

void MirrorWindow::clearTaskbarAppId()
{
#ifdef Q_OS_WIN
    if (!m_taskbarAppIdSet) return;
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE)
    {
        qWarning() << "Cannot initialize COM to clear taskbar identity:" << Qt::hex << initialized;
        return;
    }
    IPropertyStore* store = nullptr;
    HRESULT result = SHGetPropertyStoreForWindow(reinterpret_cast<HWND>(winId()),
                                                  IID_IPropertyStore, reinterpret_cast<void**>(&store));
    if (SUCCEEDED(result))
    {
        PROPVARIANT value;
        PropVariantInit(&value);
        result = store->SetValue(PKEY_AppUserModel_ID, value);
        store->Release();
    }
    if (SUCCEEDED(initialized)) CoUninitialize();
    if (FAILED(result))
    {
        qWarning() << "Cannot clear taskbar identity:" << Qt::hex << result;
    }
    else
    {
        m_taskbarAppIdSet = false;
    }
#endif
}

namespace {

QSize fitFrameInDesktop(const QSize& frameSize)
{
    if (frameSize.isEmpty())
    {
        return QSize(640, 400);
    }

    const QRect available = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry()
                                : QRect(0, 0, 1280, 800);
    const QSize limit = QSize(qRound(available.width() * 0.90),
                              qRound(available.height() * 0.90));
    QSize target = frameSize.scaled(limit, Qt::KeepAspectRatio);
    if (target.width() < 320)
    {
        target = target.expandedTo(QSize(320, target.height()));
    }
    if (target.height() < 200)
    {
        target = target.expandedTo(QSize(target.width(), 200));
    }
    return target;
}

} // namespace

void MirrorWindow::setStatusText(const QString& text)
{
    m_status = text;
    update();
}

void MirrorWindow::setFlexDisplay(bool flex)
{
    m_flexDisplay = flex;
    if (m_gpuView)
    {
        m_gpuView->setFlexDisplay(flex);
    }
    if (m_cpuView)
    {
        m_cpuView->setFlexDisplay(flex);
    }
}

QSize MirrorWindow::frameSizeForInput() const
{
    if (!m_frameSize.isEmpty())
    {
        return m_frameSize;
    }
    const qreal dpr = devicePixelRatioF();
    const QRect content = contentRect();
    return QSize(qRound(content.width() * dpr), qRound(content.height() * dpr));
}

QRect MirrorWindow::contentRect() const
{
    QRect r = rect();
    if (m_fullScreenMode)
    {
        r.setTop(0);
    }
    else if (m_appBar)
    {
        const QRect appBarRect = m_appBar->geometry();
        r.setTop(qBound(0, appBarRect.bottom() + 1, r.height()));
    }
    else
    {
        r.setTop(qMax(0, getAppBarHeight()));
    }
    return r;
}

void MirrorWindow::updateAppBarVisibility()
{
    if (!m_appBar)
    {
        return;
    }
    const bool visible = !m_fullScreenMode || m_fullScreenActionsVisible;
    if (m_fullScreenAppBarBackdrop)
    {
        const bool backdropVisible = m_fullScreenMode && m_fullScreenActionsVisible;
        if (backdropVisible)
        {
            m_fullScreenAppBarBackdrop->setGeometry(0, 0, width(), m_appBar->height());
            m_fullScreenAppBarBackdrop->show();
            m_fullScreenAppBarBackdrop->raise();
        }
        else
        {
            m_fullScreenAppBarBackdrop->hide();
        }
    }
    if (m_appBar->isVisible() != visible)
    {
        m_appBar->setVisible(visible);
    }
    if (visible)
    {
        m_appBar->raise();
    }
}

void MirrorWindow::updateFullScreenChromeHover(const QPoint& globalPos)
{
    if (!m_fullScreenMode || !m_appBar)
    {
        return;
    }
    const bool menuOpen = m_windowMenu && m_windowMenu->isVisible();
    const QRect appBarGlobal(m_appBar->mapToGlobal(QPoint(0, 0)), m_appBar->size());
    const QRect windowGlobal(mapToGlobal(QPoint(0, 0)), size());
    bool visible = m_fullScreenActionsVisible;
    if (!visible)
    {
        constexpr int kRevealHeight = 6;
        visible = windowGlobal.contains(globalPos)
            && globalPos.y() <= windowGlobal.top() + kRevealHeight;
    }
    else if (!menuOpen)
    {
        visible = appBarGlobal.contains(globalPos);
    }
    if (visible != m_fullScreenActionsVisible)
    {
        m_fullScreenActionsVisible = visible;
        updateAppBarVisibility();
    }
}

void MirrorWindow::applyWindowMode()
{
    if (!m_appBar)
    {
        return;
    }
    if (!m_fullScreenMode)
    {
        m_fullScreenActionsVisible = false;
    }
    updateAppBarVisibility();
    if (m_contentHost)
    {
        m_contentHost->setGeometry(contentRect());
        if (m_gpuView)
        {
            m_gpuView->setGeometry(m_contentHost->rect());
        }
        if (m_cpuView)
        {
            m_cpuView->setGeometry(m_contentHost->rect());
        }
        if (m_keymapOverlay)
        {
            m_keymapOverlay->setGeometry(m_contentHost->rect());
        }
    }
#ifdef Q_OS_WIN
    if (m_fullScreenMode && isFullScreen())
    {
        // Qt for Windows: a full-screen OpenGL-based window (QOpenGLWidget)
        // loses DWM compositing with other top-level windows, hiding menus.
        // Keeping WS_BORDER on the full-screen window restores correct z-order.
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        if (hwnd)
        {
            const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            if (!(style & WS_BORDER))
            {
                SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_BORDER);
            }
        }
    }
#endif
}

void MirrorWindow::changeEvent(QEvent* event)
{
    ElaWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
    {
        const bool fullScreen = isFullScreen();
        if (fullScreen != m_fullScreenMode)
        {
            m_fullScreenMode = fullScreen;
            m_fullScreenActionsVisible = false;
        }
        applyWindowMode();
    }
}

void MirrorWindow::toggleFullScreen()
{
    m_fullScreenShortcutArmedAt = -1;
    if (isFullScreen())
    {
#ifdef Q_OS_WIN
        // Qt's Windows QPA restores the saved normal frame before calling
        // ShowWindow(SW_MAXIMIZE). With DWM transitions enabled that briefly
        // shows the normal window and then animates it to maximized.
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        if (hwnd)
        {
            const BOOL disableTransitions = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED,
                                  &disableTransitions, sizeof(disableTransitions));
        }
#endif
        if (m_maximizedBeforeFullScreen)
        {
            showMaximized();
        }
        else
        {
            showNormal();
        }
#ifdef Q_OS_WIN
        if (hwnd)
        {
            const BOOL enableTransitions = FALSE;
            DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED,
                                  &enableTransitions, sizeof(enableTransitions));
        }
#endif
        m_fullScreenMode = false;
        m_fullScreenActionsVisible = false;
        applyWindowMode();
    }
    else
    {
        m_maximizedBeforeFullScreen = isMaximized();
        m_fullScreenMode = true;
        m_fullScreenActionsVisible = false;
        applyWindowMode();
        showFullScreen();
        applyWindowMode();
    }
}

void MirrorWindow::showWindowMenu()
{
    if (!m_windowMenuButton)
    {
        return;
    }
    if (m_windowMenu)
    {
        m_windowMenu->close();
    }

    auto* menu = new WindowMenu(this);
    menu->setObjectName(QStringLiteral("MirrorWindowMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setWindowFlag(Qt::WindowStaysOnTopHint, true);
    menu->setMenuItemHeight(32);

    const auto icon = [](char16_t glyph) {
        return QIcon(new FluentTitleIcon(glyph));
    };

    QAction* fullScreen = menu->addAction(
        icon(isFullScreen() ? 0xe73f : 0xe740),
        (isFullScreen() ? QCoreApplication::translate("rs4a", "退出全屏")
                        : QCoreApplication::translate("rs4a", "全屏"))
            + QStringLiteral("\tF11"));
    connect(fullScreen, &QAction::triggered, this, &MirrorWindow::toggleFullScreen);

    QAction* keyMapping = menu->addAction(
        icon(0xe765), QCoreApplication::translate("rs4a", "按键映射……"));
    connect(keyMapping, &QAction::triggered, this, [this] {
        const QImage snapshot = captureSnapshot();
        KeymapEditorWindow* editor = KeymapEditorWindow::openForProfile(m_keymapProfileKey, snapshot);
        if (editor)
        {
            connect(editor, &KeymapEditorWindow::profileSaved, this,
                    &MirrorWindow::reloadKeymapOverlay, Qt::UniqueConnection);
            connect(editor, &KeymapEditorWindow::profileActivated, this,
                    &MirrorWindow::reloadKeymapOverlay, Qt::UniqueConnection);
            editor->show();
            editor->raise();
            editor->activateWindow();
        }
    });

    menu->addAction(m_keymapPauseAction);

    QAction* background = menu->addAction(
        icon(0xe972), QCoreApplication::translate("rs4a", "切换到后台"));
    background->setEnabled(m_backgroundAvailable);
    connect(background, &QAction::triggered, this, &MirrorWindow::backgroundRequested);

    QAction* closeAction = menu->addAction(
        icon(0xe8bb), QCoreApplication::translate("rs4a", "关闭"));
    connect(closeAction, &QAction::triggered, this, &MirrorWindow::close);

    m_windowMenu = menu;
    connect(menu, &QMenu::aboutToHide, this, [this, menu] {
        if (m_windowMenu == menu)
        {
            m_windowMenu = nullptr;
        }
        updateFullScreenChromeHover(QCursor::pos());
    });
    menu->popup(m_windowMenuButton->mapToGlobal(QPoint(0, m_windowMenuButton->height())));
    menu->raise();
}

QSize MirrorWindow::physicalContentSize() const
{
    const qreal dpr = devicePixelRatioF();
    const QRect content = contentRect();
    return QSize(qRound(content.width() * dpr),
                 qRound(content.height() * dpr));
}

QPoint MirrorWindow::mapFramePoint(const QPoint& windowPoint, bool allowOutside) const
{
    const QSize frameSize = frameSizeForInput();
    QRect target = contentRect();
    if (!m_frameSize.isEmpty())
    {
        QSize scaled = m_frameSize;
        scaled.scale(contentRect().size(), Qt::KeepAspectRatio);
        target = QRect(contentRect().topLeft(), scaled);
        target.moveCenter(contentRect().center());
    }
    if (!allowOutside && !target.contains(windowPoint))
    {
        return QPoint(-1, -1);
    }
    const int x = (windowPoint.x() - target.left()) * frameSize.width()
                  / qMax(1, target.width());
    const int y = (windowPoint.y() - target.top()) * frameSize.height()
                  / qMax(1, target.height());
    if (allowOutside) return QPoint(x, y);
    return QPoint(qBound(0, x, frameSize.width() - 1),
                  qBound(0, y, frameSize.height() - 1));
}

void MirrorWindow::setLocalImeEnabled(bool enabled)
{
    setAttribute(Qt::WA_InputMethodEnabled, enabled);
    if (!enabled)
    {
        setImeComposing(false);
    }
    if (QApplication::focusWidget() == this)
    {
        if (!enabled)
        {
            QGuiApplication::inputMethod()->reset();
        }
        QGuiApplication::inputMethod()->update(Qt::ImEnabled);
    }
}

void MirrorWindow::setImeComposing(bool composing)
{
    if (m_imeComposing == composing)
    {
        return;
    }
    m_imeComposing = composing;
    emit localImeComposingChanged(composing);
}

void MirrorWindow::setImeFocusRect(const QRect& deviceRect)
{
    // 只记录设备输入框的位置：inputMethodQuery(ImCursorRectangle) 会把它映射成窗口坐标，
    // Qt 的 Windows 插件据此摆组字窗/候选窗。不显示任何本地控件。
    m_imeDeviceRect = deviceRect;
}

QRect MirrorWindow::mapDeviceRectToWindow(const QRect& deviceRect) const
{
    if (deviceRect.isEmpty() || m_imeDeviceRect.isEmpty())
    {
        return QRect();
    }
    const QSize frame = frameSizeForInput();
    if (frame.isEmpty())
    {
        return QRect();
    }
    QRect target = contentRect();
    if (!m_frameSize.isEmpty())
    {
        QSize scaled = m_frameSize;
        scaled.scale(contentRect().size(), Qt::KeepAspectRatio);
        target = QRect(contentRect().topLeft(), scaled);
        target.moveCenter(contentRect().center());
    }
    if (target.isEmpty())
    {
        return QRect();
    }
    const int x = target.left() + deviceRect.left() * target.width() / qMax(1, frame.width());
    const int y = target.top() + deviceRect.top() * target.height() / qMax(1, frame.height());
    const int w = qMax(1, deviceRect.width() * target.width() / qMax(1, frame.width()));
    const int h = qMax(1, deviceRect.height() * target.height() / qMax(1, frame.height()));
    return QRect(x, y, w, h);
}

void MirrorWindow::inputMethodEvent(QInputMethodEvent* event)
{
    if (!event)
    {
        return;
    }
    // 组字过程（preedit）不画：候选窗由 Windows 输入法自己绘制；只追踪组字状态并在提交时转发结果。
    const bool enabled = testAttribute(Qt::WA_InputMethodEnabled);
    setImeComposing(enabled && !event->preeditString().isEmpty());
    if (enabled && !event->commitString().isEmpty())
    {
        emit imeCommit(event->commitString());
    }
    event->accept();
}

QVariant MirrorWindow::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle)
    {
        // Windows 平台插件用这个矩形摆组字窗/候选窗；没有输入框信息时退回无效矩形，
        // 由系统放在光标附近。
        return mapDeviceRectToWindow(m_imeDeviceRect);
    }
    return ElaWidget::inputMethodQuery(query);
}

void MirrorWindow::adjustForFrameRotation(const QSize& next)
{
    if (next.isEmpty() || m_frameSize.isEmpty() || !isVisible() || isMinimized() || isMaximized() || isFullScreen()) return;
    const auto orientation = [](const QSize& size) {
        return (size.width() > size.height()) - (size.width() < size.height());
    };
    // Client-driven flex resizes already reflect the user's chosen window size.
    if ((m_flexDisplay && m_streamClientResized)
        || orientation(next) * orientation(m_frameSize) != -1) return;

    const int chrome = height() - contentRect().height();
    const int contentHeight = qMax(1, contentRect().height());
    QSize content(qMax(1, qRound(double(contentHeight) * next.width() / next.height())), contentHeight);
    const double minimumScale = qMax(double(minimumWidth()) / content.width(),
        double(qMax(1, minimumHeight() - chrome)) / content.height());
    if (minimumScale > 1.0)
        content = QSize(qRound(content.width() * minimumScale), qRound(content.height() * minimumScale));
    const QScreen* currentScreen = screen();
    const QRect available = currentScreen ? currentScreen->availableGeometry() : QRect();
    if (available.isValid()) {
        const QSize limit(available.width(), qMax(1, available.height() - chrome));
        if (content.width() > limit.width() || content.height() > limit.height())
            content.scale(limit, Qt::KeepAspectRatio);
    }
    const QScopedValueRollback<bool> applying(m_adjustingFrameGeometry, true);
    resize(QSize(content.width(), content.height() + chrome).expandedTo(minimumSize()));
    if (available.isValid()) {
        const QPoint bounded(qBound(available.left(), x(), qMax(available.left(), available.right() - width() + 1)),
                             qBound(available.top(), y(), qMax(available.top(), available.bottom() - height() + 1)));
        move(bounded);
    }
}

void MirrorWindow::presentFrameYuv(const Scrcpy::VideoFrame& frame)
{
    if (m_gpuView)
    {
        adjustForFrameRotation(frame.size);
        m_gpuView->presentFrameYuv(frame);
        ++m_frames;
        if (!m_flexDisplay && m_frames == 1 && !isFullScreen())
        {
            m_frameSize = frame.size;
            const QSize target = fitFrameInDesktop(frame.size);
            resize(target);
            if (const QScreen* screen = QGuiApplication::primaryScreen())
            {
                move(screen->availableGeometry().center() - rect().center());
            }
            m_status.clear();
        }
        else
        {
            m_frameSize = frame.size;
            m_status.clear();
        }
        if (m_keymapOverlay)
        {
            m_keymapOverlay->setFrameSize(m_frameSize);
        }
    }
}

void MirrorWindow::presentFrame(const QImage& frame)
{
    if (m_gpuView)
    {
        // 不应走到此处：GPU 模式由 presentFrameYuv() 直接发送 YUV。
        ++m_frames;
        if (m_frames == 1)
        {
            resize(frame.size().boundedTo(QSize(1280, 800)));
            m_status.clear();
        }
        return;
    }

    adjustForFrameRotation(frame.size());
    m_image = frame;
    m_frameSize = frame.size();
    ++m_frames;
    if (m_keymapOverlay)
    {
        m_keymapOverlay->setFrameSize(m_frameSize);
    }
    if (m_cpuView)
    {
        m_cpuView->presentFrame(frame);
    }

    if (!m_flexDisplay && m_frames == 1 && !isFullScreen())
    {
        m_frameSize = frame.size();
        const QSize target = fitFrameInDesktop(frame.size());
        resize(target);
        if (const QScreen* screen = QGuiApplication::primaryScreen())
        {
            move(screen->availableGeometry().center() - rect().center());
        }
        m_status.clear();
    }


    update();
}

void MirrorWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), ElaThemeColor(m_themeMode, WindowBase));
    // CPU/GPU 两条画面都由同一个 m_contentHost 内的专用 view 绘制。
    // 不再在 Ela 根窗口上重复画一份，避免标题栏被根画布/旧 m_image 覆盖。
}

void MirrorWindow::moveEvent(QMoveEvent* event)
{
    QWidget::moveEvent(event);
    // 输入法候选窗的位置由 inputMethodQuery 在 IME 每次需要时重新取，这里不用做事。
}

void MirrorWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const bool resizingDisplay = !m_adjustingFrameGeometry && m_flexDisplay && event->oldSize().isValid()
        && event->oldSize() != event->size();
    if (resizingDisplay && !m_resizeMask)
    {
        m_resizeMask = new ResizeMask(m_contentHost);
    }
    if (resizingDisplay)
    {
        m_resizeFrameReady = false;
        m_resizeMask->setGeometry(QRect(QPoint(), contentRect().size()));
        m_resizeMask->show();
        m_resizeMask->raise();
    }
    if (m_contentHost)
    {
        m_contentHost->setGeometry(contentRect());
        if (m_gpuView)
        {
            m_gpuView->setGeometry(m_contentHost->rect());
        }
        if (m_cpuView)
        {
            m_cpuView->setGeometry(m_contentHost->rect());
        }
        if (m_keymapOverlay)
        {
            m_keymapOverlay->setGeometry(m_contentHost->rect());
        }
        if (m_keymapMouseLocked)
        {
            updateKeymapMouseLockGeometry();
            if (isVisible())
            {
                QCursor::setPos(mapToGlobal(m_keymapLockAnchorWindow.toPoint()));
            }
        }
    }
    if (m_appBar)
    {
        if (m_fullScreenAppBarBackdrop && m_fullScreenAppBarBackdrop->isVisible())
        {
            m_fullScreenAppBarBackdrop->setGeometry(0, 0, width(), m_appBar->height());
            m_fullScreenAppBarBackdrop->raise();
        }
        m_appBar->raise();
    }
    if (resizingDisplay)
    {
        emit resizedTo(physicalContentSize());
    }
}

void MirrorWindow::releasePen()
{
    if (m_penDown) {
        emit penInput(ScrcpyProtocol::kMotionActionUp, m_penTool, m_penPosition,
                      frameSizeForInput(), 0, 0, 0, 0);
        m_penDown = false;
    }
    if (m_penHover) {
        emit penInput(ScrcpyProtocol::kMotionActionHoverExit, m_penTool, m_penPosition,
                      frameSizeForInput(), 0, 0, 0, 0);
        m_penHover = false;
    }
}

void MirrorWindow::releaseTouches()
{
    releaseKeymapMouseLock();
    m_pressedMouseButtons = Qt::NoButton;
    m_suppressedMouseButtons = Qt::NoButton;
    m_wheelRestX = 0;
    m_wheelRestY = 0;
    setImeComposing(false);
    releasePen();
    releaseTouchContacts();
    emit inputsReleased();
}

void MirrorWindow::releaseTouchContacts()
{
    QMap<int, QPoint> active;
    active.swap(m_touches);
    for (auto it = active.cbegin(); it != active.cend(); ++it)
        emit touchInput(ScrcpyProtocol::kMotionActionUp, it.key(), 0, it.value(), frameSizeForInput());
}

bool MirrorWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (m_fullScreenMode && event->type() == QEvent::MouseMove)
    {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        updateFullScreenChromeHover(mouse->globalPosition().toPoint());
    }
    else if (m_fullScreenMode && event->type() == QEvent::Leave
             && (watched == this || watched == m_appBar)
             && !(m_windowMenu && m_windowMenu->isVisible()))
    {
        updateFullScreenChromeHover(QPoint(-1, -1));
    }
    if (watched == this && !qEnvironmentVariableIsEmpty("RS4A_INPUT_TRACE")) {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseMove: {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            traceInput(QStringLiteral("mouse type=%1 source=%2 buttons=%3 pos=%4,%5 activeTouches=%6 timestamp=%7")
                .arg(event->type()).arg(mouse->source()).arg(int(mouse->buttons()))
                .arg(mouse->position().x()).arg(mouse->position().y()).arg(m_touches.size()).arg(mouse->timestamp()));
            break;
        }
        case QEvent::FocusOut:
        case QEvent::WindowDeactivate:
        case QEvent::TouchCancel:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
            traceInput(QStringLiteral("event type=%1 activeTouches=%2").arg(event->type()).arg(m_touches.size()));
            break;
        default: break;
        }
    }
    if (watched == qApp && event->type() == QEvent::TabletLeaveProximity)
        releasePen();
    return ElaWidget::eventFilter(watched, event);
}

void MirrorWindow::tabletEvent(QTabletEvent* event)
{
    traceInput(QStringLiteral("tablet rawType=%1 button=%2 buttons=%3 pressure=%4 timestamp=%5")
        .arg(event->type()).arg(int(event->button())).arg(int(event->buttons()))
        .arg(event->pressure()).arg(event->timestamp()));
    const bool wasDown = m_penDown;
    // Pressure is an axis value, not a contact transition. Some drivers report
    // a default pressure while hovering after release.
    const bool down = event->type() == QEvent::TabletPress
        ? event->buttons().testFlag(Qt::LeftButton)
        : event->type() == QEvent::TabletRelease
            ? event->buttons().testFlag(Qt::LeftButton) : m_penDown;
    const QSize size = frameSizeForInput();
    QPoint position = mapFramePoint(event->position().toPoint(), wasDown);
    if (size.isEmpty() || (!wasDown && position.x() < 0)) {
        releasePen();
        event->accept();
        return;
    }
    position.setX(qBound(0, position.x(), size.width() - 1));
    position.setY(qBound(0, position.y(), size.height() - 1));
    const quint8 tool = event->pointerType() == QPointingDevice::PointerType::Eraser
        ? ScrcpyProtocol::kToolEraser : ScrcpyProtocol::kToolStylus;
    if (m_penTool != tool) releasePen();
    if (down && !m_penDown) setFocus(Qt::OtherFocusReason);
    m_penTool = tool;
    m_penPosition = position;
    if (down && m_penHover) {
        emit penInput(ScrcpyProtocol::kMotionActionHoverExit, tool, position, size, 0, 0, 0, 0);
        m_penHover = false;
    }
    const quint8 action = down ? (m_penDown ? ScrcpyProtocol::kMotionActionMove : ScrcpyProtocol::kMotionActionDown)
        : m_penDown ? ScrcpyProtocol::kMotionActionUp
        : m_penHover ? ScrcpyProtocol::kMotionActionHoverMove : ScrcpyProtocol::kMotionActionHoverEnter;
    m_penDown = down;
    m_penHover = !down && action != ScrcpyProtocol::kMotionActionUp;
    const quint16 pressure = down ? qRound(qBound(0.0, event->pressure(), 1.0) * 65535) : 0;
    const qint32 buttons = (event->buttons().testFlag(Qt::RightButton) ? 32 : 0)
        | (event->buttons().testFlag(Qt::MiddleButton) ? 64 : 0);
    traceInput(QStringLiteral("pen action=%1 tool=%2 pressure=%3 pos=%4,%5 buttons=%6")
        .arg(action).arg(tool).arg(pressure).arg(position.x()).arg(position.y()).arg(buttons));
    emit penInput(action, tool, position, size, pressure,
                  qRound(qBound(-90.0, event->xTilt(), 90.0) * 100),
                  qRound(qBound(-90.0, event->yTilt(), 90.0) * 100), buttons);
    event->accept();
}

bool MirrorWindow::event(QEvent* event)
{
    switch (event->type()) {
    case QEvent::TouchCancel:
        releaseTouchContacts();
        event->accept();
        return true;
    case QEvent::FocusOut:
    case QEvent::WindowDeactivate:
    case QEvent::Hide:
    case QEvent::Close:
        releaseTouches();
        return ElaWidget::event(event);
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        break;
    default:
        return ElaWidget::event(event);
    }

    const auto* touch = static_cast<QTouchEvent*>(event);
    const QSize size = frameSizeForInput();
    for (const auto& point : touch->points()) {
        using State = QEventPoint::State;
        const int id = point.id();
        const bool press = point.state() == State::Pressed;
        const bool release = point.state() == State::Released;
        if (!press && !release && point.state() != State::Updated) continue;
        if (press == m_touches.contains(id)) continue;

        // 只允许从画面内按下。拖出黑边后继续跟踪到抬起，避免负坐标转为无符号数。
        QPoint pos = mapFramePoint(point.position().toPoint(), !press);
        if (press && (pos.x() < 0 || size.isEmpty())) continue;
        if (press && m_touches.size() >= 10) {
            qWarning() << "Too many touch points";
            continue;
        }
        if (!size.isEmpty()) {
            pos.setX(qBound(0, pos.x(), size.width() - 1));
            pos.setY(qBound(0, pos.y(), size.height() - 1));
        }
        if (press && m_touches.isEmpty()) setFocus(Qt::OtherFocusReason);
        if (release) m_touches.remove(id);
        else m_touches.insert(id, pos);
        const auto action = press ? ScrcpyProtocol::kMotionActionDown
            : release ? ScrcpyProtocol::kMotionActionUp : ScrcpyProtocol::kMotionActionMove;
        const quint16 pressure = release ? 0 : point.pressure() > 0
            ? qRound(qMin(1.0, point.pressure()) * 65535) : 0xffff;
        traceInput(QStringLiteral("touch action=%1 id=%2 pressure=%3 pos=%4,%5 size=%6x%7 count=%8")
            .arg(action).arg(id).arg(pressure).arg(pos.x()).arg(pos.y())
            .arg(size.width()).arg(size.height()).arg(m_touches.size()));
        emit touchInput(action, id, pressure, pos, size);
    }
    if (event->type() == QEvent::TouchEnd) releaseTouchContacts();
    if (event->type() == QEvent::TouchBegin && m_touches.isEmpty())
        return ElaWidget::event(event);
    event->accept(); // 阻止 Qt 将同一触点再次合成为鼠标点击。
    return true;
}

bool MirrorWindow::suppressSynthesizedMouse(QMouseEvent* event)
{
    if (event->source() == Qt::MouseEventNotSynthesized) return false;
    const bool nativeInput = !m_touches.isEmpty() || m_penDown || m_penHover;
    bool suppress = nativeInput;
    if (event->type() == QEvent::MouseButtonPress) {
        if (nativeInput) m_suppressedMouseButtons |= event->button();
        else m_suppressedMouseButtons &= ~event->button();
    } else if (event->type() == QEvent::MouseButtonRelease) {
        suppress |= m_suppressedMouseButtons.testFlag(event->button());
        m_suppressedMouseButtons &= ~event->button();
    } else {
        suppress |= m_suppressedMouseButtons != Qt::NoButton;
    }
    if (suppress) {
        traceInput(QStringLiteral("suppressed synthesized mouse type=%1").arg(event->type()));
        event->accept();
    }
    return suppress;
}

void MirrorWindow::mousePressEvent(QMouseEvent* event)
{
    if (suppressSynthesizedMouse(event)) return;
    setFocus(Qt::OtherFocusReason);
    const QPoint framePoint = mapFramePoint(event->position().toPoint());
    if (framePoint.x() < 0)
    {
        return;
    }
    int actionButton = 0;
    int buttons = 0;
    if (event->button() & Qt::LeftButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonPrimary;
        buttons |= ScrcpyProtocol::kMotionButtonPrimary;
    }
    if (event->button() & Qt::RightButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonSecondary;
        buttons |= ScrcpyProtocol::kMotionButtonSecondary;
    }
    if (event->button() & Qt::MiddleButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonTertiary;
        buttons |= ScrcpyProtocol::kMotionButtonTertiary;
    }
    if (event->button() & Qt::BackButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonBack;
        buttons |= ScrcpyProtocol::kMotionButtonBack;
    }
    if (event->button() & Qt::ForwardButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonForward;
        buttons |= ScrcpyProtocol::kMotionButtonForward;
    }
    const QSize frameSize = frameSizeForInput();
    m_pressedMouseButtons |= event->button();
    emit mouseInput(ScrcpyProtocol::kMotionActionDown, actionButton, buttons,
                    framePoint, frameSize, event->button(), event->modifiers());
}

void MirrorWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (suppressSynthesizedMouse(event)) return;
    if (m_keymapMouseLocked)
    {
        // 与 WSA-Next 的 HoldCursor 一致：光标固定在鼠标视角区域内，每次位移相对锚点计算。
        const QPoint anchor = mapToGlobal(m_keymapLockAnchorWindow.toPoint());
        const QPoint globalPos = event->globalPosition().toPoint();
        if (globalPos != anchor && isVisible())
        {
            QCursor::setPos(anchor);
            const QPoint delta = globalPos - anchor;
            emit mouseDeltaInput(QPointF(delta.x() * m_keymapLockScaleX,
                                         delta.y() * m_keymapLockScaleY),
                                 m_keymapLockFrameSize);
        }
        event->accept();
        return;
    }
    const QPoint framePoint = mapFramePoint(event->position().toPoint(),
                                            m_pressedMouseButtons != Qt::NoButton);
    if (framePoint.x() < 0 && m_pressedMouseButtons == Qt::NoButton)
    {
        return;
    }
    int buttons = 0;
    if (event->buttons() & Qt::LeftButton) buttons |= ScrcpyProtocol::kMotionButtonPrimary;
    if (event->buttons() & Qt::RightButton) buttons |= ScrcpyProtocol::kMotionButtonSecondary;
    if (event->buttons() & Qt::MiddleButton) buttons |= ScrcpyProtocol::kMotionButtonTertiary;
    if (event->buttons() & Qt::BackButton) buttons |= ScrcpyProtocol::kMotionButtonBack;
    if (event->buttons() & Qt::ForwardButton) buttons |= ScrcpyProtocol::kMotionButtonForward;
    const QSize frameSize = frameSizeForInput();
    emit mouseInput(buttons ? ScrcpyProtocol::kMotionActionMove
                            : ScrcpyProtocol::kMotionActionHoverMove,
                    0, buttons, framePoint, frameSize, Qt::NoButton, event->modifiers());
}

void MirrorWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (suppressSynthesizedMouse(event)) return;
    if (!(m_pressedMouseButtons & event->button())) return;
    const QPoint framePoint = mapFramePoint(event->position().toPoint(), true);
    m_pressedMouseButtons &= ~event->button();
    int actionButton = 0;
    int buttons = 0;
    if (event->button() & Qt::LeftButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonPrimary;
    }
    if (event->button() & Qt::RightButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonSecondary;
    }
    if (event->button() & Qt::MiddleButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonTertiary;
    }
    if (event->button() & Qt::BackButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonBack;
    }
    if (event->button() & Qt::ForwardButton)
    {
        actionButton = ScrcpyProtocol::kMotionButtonForward;
    }
    if (event->buttons() & Qt::LeftButton) buttons |= ScrcpyProtocol::kMotionButtonPrimary;
    if (event->buttons() & Qt::RightButton) buttons |= ScrcpyProtocol::kMotionButtonSecondary;
    if (event->buttons() & Qt::MiddleButton) buttons |= ScrcpyProtocol::kMotionButtonTertiary;
    if (event->buttons() & Qt::BackButton) buttons |= ScrcpyProtocol::kMotionButtonBack;
    if (event->buttons() & Qt::ForwardButton) buttons |= ScrcpyProtocol::kMotionButtonForward;
    const QSize frameSize = frameSizeForInput();
    emit mouseInput(ScrcpyProtocol::kMotionActionUp, actionButton, buttons,
                    framePoint, frameSize, event->button(), event->modifiers());
}

void MirrorWindow::wheelEvent(QWheelEvent* event)
{
    const QPoint framePoint = mapFramePoint(event->position().toPoint());
    if (framePoint.x() < 0)
    {
        return;
    }
    // 与 WSA-Next 的 wheelRest/hwheelRest 一致：高分辨率滚轮先累计，满一格（120）才转发。
    const QPoint delta = event->angleDelta();
    m_wheelRestX += delta.x();
    m_wheelRestY += delta.y();
    const int notchesX = m_wheelRestX / 120;
    const int notchesY = m_wheelRestY / 120;
    if (notchesX == 0 && notchesY == 0)
    {
        event->accept();
        return;
    }
    m_wheelRestX -= notchesX * 120;
    m_wheelRestY -= notchesY * 120;
    const int clampedX = qBound(-127, notchesX, 127);
    const int clampedY = qBound(-127, notchesY, 127);
    int buttons = 0;
    if (event->buttons() & Qt::LeftButton) buttons |= ScrcpyProtocol::kMotionButtonPrimary;
    if (event->buttons() & Qt::RightButton) buttons |= ScrcpyProtocol::kMotionButtonSecondary;
    if (event->buttons() & Qt::MiddleButton) buttons |= ScrcpyProtocol::kMotionButtonTertiary;
    if (event->buttons() & Qt::BackButton) buttons |= ScrcpyProtocol::kMotionButtonBack;
    if (event->buttons() & Qt::ForwardButton) buttons |= ScrcpyProtocol::kMotionButtonForward;
    emit scrollInput(framePoint, frameSizeForInput(), float(clampedX), float(clampedY), buttons,
                     event->modifiers());
}

void MirrorWindow::keyPressEvent(QKeyEvent* event)
{
    const bool noModifiers = (event->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier;
    if (event->key() == Qt::Key_F11 && noModifiers)
    {
        event->accept();
        if (event->isAutoRepeat())
        {
            return;
        }
        constexpr qint64 kConfirmWindowMs = 1500;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (m_fullScreenShortcutArmedAt >= 0
            && now - m_fullScreenShortcutArmedAt <= kConfirmWindowMs)
        {
            toggleFullScreen();
            return;
        }
        m_fullScreenShortcutArmedAt = now;
        Toast::show(this, Toast::Info, QCoreApplication::translate("rs4a", "全屏"),
                    isFullScreen()
                        ? QCoreApplication::translate("rs4a", "再次按下 F11 将退出全屏")
                        : QCoreApplication::translate("rs4a", "再次按下 F11 将进入全屏"));
        return;
    }
    {
        const QString keyName = KeymapKeys::withModifiers(KeymapKeys::nameForQtKey(event->key()), event->modifiers());
        const QString configuredToggle = m_keymapOverlay
            ? m_keymapOverlay->profile().toggle.trimmed()
            : QString();
        const QString toggleKey = configuredToggle.isEmpty()
            ? QStringLiteral("F12") : KeymapKeys::canonical(configuredToggle);
        if (!keyName.isEmpty() && toggleKey == keyName)
        {
            m_keymapToggleHeldKey = event->key();
            event->accept();
            if (event->isAutoRepeat())
            {
                return;
            }
            constexpr qint64 kConfirmWindowMs = 1500;
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (m_keymapShortcutArmedAt >= 0
                && now - m_keymapShortcutArmedAt <= kConfirmWindowMs)
            {
                m_keymapShortcutArmedAt = -1;
                toggleKeymapEnabled();
                return;
            }
            m_keymapShortcutArmedAt = now;
            const bool enabled = m_keymapOverlay && m_keymapOverlay->profile().enabled;
            Toast::show(this, Toast::Info, QCoreApplication::translate("rs4a", "按键映射"),
                        enabled ? QCoreApplication::translate("rs4a", "再次按下 %1 将禁用按键映射").arg(toggleKey)
                                : QCoreApplication::translate("rs4a", "再次按下 %1 将启用按键映射").arg(toggleKey));
            return;
        }
    }
    Qt::KeyboardModifiers modifiers = event->modifiers();
#ifdef Q_OS_WIN
    if (g_windowsKeyDownWindow == this)
    {
        modifiers |= Qt::MetaModifier;
    }
#endif
    emit keyInput(true, event->key(), modifiers, event->text());
}

void MirrorWindow::keyReleaseEvent(QKeyEvent* event)
{
    if (event->isAutoRepeat())
    {
        // Qt 在按住按键自动重复时会先补发 autoRepeat 的 KeyRelease；它不是真正的松开，
        // 转发出去会让映射器先抬指、再把重复 KeyPress 当成一次全新的按下（摇杆反复从中心起笔）。
        event->accept();
        return;
    }
    const bool noModifiers = (event->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier;
    if (event->key() == Qt::Key_F11 && noModifiers)
    {
        event->accept();
        return;
    }
    if (event->key() == m_keymapToggleHeldKey) {
        m_keymapToggleHeldKey = -1;
        event->accept();
        return;
    }
    Qt::KeyboardModifiers modifiers = event->modifiers();
#ifdef Q_OS_WIN
    if (g_windowsKeyDownWindow == this)
    {
        modifiers |= Qt::MetaModifier;
    }
#endif
    emit keyInput(false, event->key(), modifiers, QString());
}

void MirrorWindow::closeEvent(QCloseEvent* event)
{
    if (property("rsaBackgroundBusy").toBool()) { event->ignore(); return; }
    clearTaskbarAppId();
    emit closed();
    QWidget::closeEvent(event);
}


void MirrorWindow::setBackgroundAvailable(bool available)
{
    m_backgroundAvailable = available;
    m_backgroundButtonHost->setVisible(available);
}

int MirrorWindow::minimizeForBackground()
{
    int animationTime = 300;
#ifdef Q_OS_WIN
    ANIMATIONINFO animation{sizeof(ANIMATIONINFO)};
    if (SystemParametersInfoW(SPI_GETANIMATION, sizeof(animation), &animation, 0) && !animation.iMinAnimate)
        animationTime = 0;
#endif
    showMinimized(); // Same native minimize path as ElaAppBar's minimize button.
    return animationTime;
}
