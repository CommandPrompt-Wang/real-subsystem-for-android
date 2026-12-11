#include "mirrorwindow.h"

#include "scrcpy/scrcpyprotocol.h"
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
#include <QDebug>
#include <QMutex>
#include <QLineEdit>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QPainter>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QInputMethodEvent>
#include <QWheelEvent>
#include <QGuiApplication>
#include <QApplication>
#include <QInputMethod>
#include <QScreen>
#include <QtMath>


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
    QMutex m_mutex;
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
        QMutexLocker locker(&m_frameMutex);
        m_frame = frame;
        m_hasFrame = true;
        update();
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
        glGenTextures(3, m_textures);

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
            "uniform sampler2D texU;\n"
            "uniform sampler2D texV;\n"
            "void main() {\n"
            " float y = texture2D(texY, vTexCoord).r;\n"
            " float u = texture2D(texU, vTexCoord).r - 0.5;\n"
            " float v = texture2D(texV, vTexCoord).r - 0.5;\n"
            " gl_FragColor = vec4(y + 1.403*v, y - 0.344*u - 0.714*v, y + 1.770*u, 1.0);\n"
            "}\n");
        m_shader->link();
    }

    void paintGL() override
    {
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

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_textures[0]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (m_textureSize != frame.size)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, frame.size.width(),
                         frame.size.height(), 0, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                         frame.y.constData());
        }
        else
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.size.width(),
                            frame.size.height(), GL_LUMINANCE, GL_UNSIGNED_BYTE,
                            frame.y.constData());
        }

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textures[1]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (m_textureSize != frame.size)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE,
                         (frame.size.width() + 1) / 2, (frame.size.height() + 1) / 2,
                         0, GL_LUMINANCE, GL_UNSIGNED_BYTE, frame.u.constData());
        }
        else
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
                            (frame.size.width() + 1) / 2, (frame.size.height() + 1) / 2,
                            GL_LUMINANCE, GL_UNSIGNED_BYTE, frame.u.constData());
        }

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_textures[2]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (m_textureSize != frame.size)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE,
                         (frame.size.width() + 1) / 2, (frame.size.height() + 1) / 2,
                         0, GL_LUMINANCE, GL_UNSIGNED_BYTE, frame.v.constData());
        }
        else
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
                            (frame.size.width() + 1) / 2, (frame.size.height() + 1) / 2,
                            GL_LUMINANCE, GL_UNSIGNED_BYTE, frame.v.constData());
        }
        m_textureSize = frame.size;

        m_shader->bind();
        m_shader->setUniformValue("texY", 0);
        m_shader->setUniformValue("texU", 1);
        m_shader->setUniformValue("texV", 2);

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
    }

private:
    QMutex m_frameMutex;
    Scrcpy::VideoFrame m_frame;
    bool m_hasFrame = false;
    bool m_flexDisplay = false;
    GLuint m_textures[3]{};
    QOpenGLShaderProgram* m_shader = nullptr;
    QSize m_textureSize;
};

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
    setWindowTitle(QStringLiteral("桌面"));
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
                update();
            });
    setWindowButtonFlags(ElaAppBarType::RouteBackButtonHint
                         | ElaAppBarType::MinimizeButtonHint
                         | ElaAppBarType::MaximizeButtonHint
                         | ElaAppBarType::CloseButtonHint);
    if (ElaAppBar* appBar = findChild<ElaAppBar*>())
    {
        appBar->setRouteBackButtonEnable(true);
    }
    connect(this, &ElaWidget::routeBackButtonClicked,
            this, &MirrorWindow::backRequested);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAutoFillBackground(false);
    resize(640, 400);
    setMinimumSize(320, 200);
    setMouseTracking(true);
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
    clearTaskbarAppId();
}

QString MirrorWindow::setTaskbarAppPackage(const QString& package)
{
#ifdef Q_OS_WIN
    const QString appId = QStringLiteral("RS4A.Android.") +
        QString::fromLatin1(QCryptographicHash::hash(package.toUtf8(), QCryptographicHash::Sha256).toHex());
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE)
    {
        return QStringLiteral("COM 初始化失败：0x%1").arg(quint32(initialized), 8, 16, QLatin1Char('0'));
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
        return QStringLiteral("设置任务栏分组失败：0x%1").arg(quint32(result), 8, 16, QLatin1Char('0'));
    }
    m_taskbarAppIdSet = true;
#else
    Q_UNUSED(package);
#endif
    return {};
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
    if (m_appBar)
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
    if (QApplication::focusWidget() == this)
    {
        if (!enabled)
        {
            QGuiApplication::inputMethod()->reset();
        }
        QGuiApplication::inputMethod()->update(Qt::ImEnabled);
    }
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
    // 组字过程（preedit）不画：候选窗由 Windows 输入法自己绘制。这里只取提交结果。
    if (testAttribute(Qt::WA_InputMethodEnabled) && !event->commitString().isEmpty())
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

void MirrorWindow::presentFrameYuv(const Scrcpy::VideoFrame& frame)
{
    if (m_gpuView)
    {
        m_gpuView->presentFrameYuv(frame);
        ++m_frames;
        if (!m_flexDisplay && m_frames == 1)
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

    m_image = frame;
    m_frameSize = frame.size();
    ++m_frames;
    if (m_cpuView)
    {
        m_cpuView->presentFrame(frame);
    }

    if (!m_flexDisplay && m_frames == 1)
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
    const bool resizingDisplay = m_flexDisplay && event->oldSize().isValid()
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
    }
    if (m_appBar)
    {
        m_appBar->raise();
    }
    if (resizingDisplay)
    {
        emit resizedTo(physicalContentSize());
    }
}

void MirrorWindow::mousePressEvent(QMouseEvent* event)
{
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
    const QSize frameSize = frameSizeForInput();
    m_pressedMouseButtons |= event->button();
    emit mouseInput(ScrcpyProtocol::kMotionActionDown, actionButton, buttons,
                    framePoint, frameSize);
}

void MirrorWindow::mouseMoveEvent(QMouseEvent* event)
{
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
    const QSize frameSize = frameSizeForInput();
    emit mouseInput(buttons ? ScrcpyProtocol::kMotionActionMove
                            : ScrcpyProtocol::kMotionActionHoverMove,
                    0, buttons, framePoint, frameSize);
}

void MirrorWindow::mouseReleaseEvent(QMouseEvent* event)
{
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
    if (event->buttons() & Qt::LeftButton) buttons |= ScrcpyProtocol::kMotionButtonPrimary;
    if (event->buttons() & Qt::RightButton) buttons |= ScrcpyProtocol::kMotionButtonSecondary;
    if (event->buttons() & Qt::MiddleButton) buttons |= ScrcpyProtocol::kMotionButtonTertiary;
    const QSize frameSize = frameSizeForInput();
    emit mouseInput(ScrcpyProtocol::kMotionActionUp, actionButton, buttons,
                    framePoint, frameSize);
}

void MirrorWindow::wheelEvent(QWheelEvent* event)
{
    const QPoint framePoint = mapFramePoint(event->position().toPoint());
    if (framePoint.x() < 0)
    {
        return;
    }
    int buttons = 0;
    if (event->buttons() & Qt::LeftButton) buttons |= ScrcpyProtocol::kMotionButtonPrimary;
    if (event->buttons() & Qt::RightButton) buttons |= ScrcpyProtocol::kMotionButtonSecondary;
    if (event->buttons() & Qt::MiddleButton) buttons |= ScrcpyProtocol::kMotionButtonTertiary;
    const float h = event->angleDelta().x() / 120.f;
    const float v = event->angleDelta().y() / 120.f;
    emit scrollInput(framePoint, frameSizeForInput(), h, v, buttons);
}

void MirrorWindow::keyPressEvent(QKeyEvent* event)
{
    emit keyInput(true, event->key(), event->modifiers(), event->text());
}

void MirrorWindow::keyReleaseEvent(QKeyEvent* event)
{
    emit keyInput(false, event->key(), event->modifiers(), QString());
}

void MirrorWindow::closeEvent(QCloseEvent* event)
{
    clearTaskbarAppId();
    emit closed();
    QWidget::closeEvent(event);
}

