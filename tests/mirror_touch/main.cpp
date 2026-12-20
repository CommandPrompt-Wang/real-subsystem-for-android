// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include <QToolButton>
#include <QAction>
#include <QStandardPaths>
#include "ui/keymapprofile.h"
#include "ui/mirrorwindow.h"
#include "app/appconfig.h"
#include "scrcpy/scrcpyprotocol.h"
#include "ElaApplication.h"
#include <QApplication>
#include <QPainter>
#include <QTest>
#include <QTouchEvent>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QtEndian>
#include <functional>

class TouchObserver : public QObject
{
public:
    std::function<void(QEvent*)> observe;
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (observe) observe(event);
        return false;
    }
};

#define CHECK(expr) do { if (!(expr)) { qCritical() << __LINE__ << #expr; return 1; } } while (false)

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName(QStringLiteral("rs4a-keymap-window-test"));
    eApp->init();
    {
        KeymapProfile profile;
        profile.package = QStringLiteral("shortcut-regression");
        profile.toggle = QStringLiteral("Ctrl+F10");
        CHECK(profile.save(profile.package));
        CHECK(KeymapProfile::assignProfileToTarget(profile.package, profile.package));
        CHECK(KeymapProfile::setTargetEnabled(profile.package, true));
        MirrorWindow shortcuts;
        shortcuts.setKeymapProfileKey(profile.package);
        auto* pause = shortcuts.findChild<QAction*>(QStringLiteral("KeymapManualPause"));
        CHECK(pause && pause->isEnabled());
        int pauseChanges = 0;
        QObject::connect(&shortcuts, &MirrorWindow::keymapManualPauseChanged, &shortcuts, [&](bool) { ++pauseChanges; });
        pause->trigger(); CHECK(pause->isChecked() && pauseChanges == 1);
        pause->trigger(); CHECK(!pause->isChecked() && pauseChanges == 2);
        shortcuts.show(); shortcuts.activateWindow(); app.processEvents();
        QTest::keyClick(&shortcuts, Qt::Key_Pause);
        CHECK(pause->isChecked());
        QTest::keyClick(&shortcuts, Qt::Key_Pause);
        CHECK(!pause->isChecked());
        int functionReleases = 0;
        QObject::connect(&shortcuts, &MirrorWindow::keyInput, &shortcuts, [&](bool down, int key, Qt::KeyboardModifiers, const QString&) {
            if (!down && key == Qt::Key_F10) ++functionReleases;
        });
        const auto toggle = [&] {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_F10, Qt::ControlModifier);
            QApplication::sendEvent(&shortcuts, &press);
            // The modifier can be released before the shortcut's main key.
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_F10, Qt::NoModifier);
            QApplication::sendEvent(&shortcuts, &release);
        };
        toggle();
        CHECK(KeymapProfile::loadForTarget(profile.package).enabled);
        toggle();
        CHECK(!KeymapProfile::loadForTarget(profile.package).enabled);
        CHECK(functionReleases == 0 && !pause->isEnabled());
        CHECK(KeymapProfile::remove(profile.package));
    }
    MirrorWindow window;
    auto* rotate = window.findChild<QToolButton*>("RotateScreenButton");
    CHECK(rotate && rotate->accessibleName() == QStringLiteral("旋转屏幕"));
    CHECK(rotate->toolButtonStyle() == Qt::ToolButtonIconOnly && !rotate->icon().isNull());
    const auto rotationIcon = rotate->icon().pixmap(QSize(22, 22)).toImage();
    CHECK(rotationIcon.hasAlphaChannel());
    CHECK(rotationIcon.pixelColor(0, 0).alpha() == 0);
    CHECK(rotationIcon.pixelColor(21, 21).alpha() == 0);
    {
        MirrorWindow titleWindow;
        titleWindow.setBackgroundAvailable(true);
        titleWindow.show();
        app.processEvents();
        auto* background = titleWindow.findChild<QToolButton*>("BackgroundTaskButton");
        QToolButton* minimize = nullptr;
        for (auto* button : titleWindow.findChildren<QToolButton*>())
            if (button->property("ElaIconType").toString() == QString(QChar(static_cast<char32_t>(ElaIconType::Dash)))) minimize = button;
        CHECK(background && minimize);
        CHECK(background->size() == minimize->size());
        CHECK(background->mapTo(&titleWindow, QPoint()).y() == minimize->mapTo(&titleWindow, QPoint()).y());
        CHECK(background->mapTo(&titleWindow, QPoint()).x() + background->width() == minimize->mapTo(&titleWindow, QPoint()).x());
        CHECK(background->toolButtonStyle() == Qt::ToolButtonIconOnly && !background->icon().isNull());
        const auto backgroundIcon = background->icon().pixmap(QSize(22, 22)).toImage();
        CHECK(backgroundIcon.hasAlphaChannel());
        CHECK(backgroundIcon.pixelColor(0, 0).alpha() == 0);
        CHECK(backgroundIcon.pixelColor(21, 21).alpha() == 0);
    }
    int rotations = 0;
    QObject::connect(&window, &MirrorWindow::rotateRequested, &window, [&] { ++rotations; });
    rotate->click();
    CHECK(rotations == 1);
    CHECK(ScrcpyProtocol::rotateDeviceMessage() == QByteArray(1, char(11)));
    // A device rotation preserves content height; flex echoes must not resize
    // the window again or generate another resize request back to Android.
    {
        MirrorWindow rotationWindow;
        QImage portrait(200, 400, QImage::Format_RGB32);
        portrait.fill(Qt::black);
        QImage landscape(400, 200, QImage::Format_RGB32);
        landscape.fill(Qt::black);
        rotationWindow.show(); app.processEvents();
        rotationWindow.presentFrame(portrait);
        rotationWindow.resize(320, 300); app.processEvents();
        const int chrome = rotationWindow.height() - qRound(rotationWindow.physicalContentSize().height() / rotationWindow.devicePixelRatioF());
        const int originalHeight = rotationWindow.height();
        rotationWindow.setFlexDisplay(true);
        rotationWindow.setStreamClientResized(false);
        int resizeRequests = 0;
        QObject::connect(&rotationWindow, &MirrorWindow::resizedTo, &rotationWindow,
                         [&](const QSize&) { ++resizeRequests; });
        rotationWindow.presentFrame(landscape); app.processEvents();
        CHECK(rotationWindow.height() == originalHeight);
        CHECK(qAbs(rotationWindow.width() - 2 * (originalHeight - chrome)) <= 1);
        CHECK(resizeRequests == 0);
        const QSize rotatedWindowSize = rotationWindow.size();
        rotationWindow.setStreamClientResized(true);
        rotationWindow.presentFrame(portrait); app.processEvents();
        CHECK(rotationWindow.size() == rotatedWindowSize);
        rotationWindow.close();
    }
    if (app.arguments().contains("--interactive") || app.arguments().contains("--pen")) {
        window.setWindowTitle(QStringLiteral("RSA 本机触摸与笔测试"));
        QMap<quint64, QPoint> active;
        int peak = 0, clicks = 0;
        int receivedPeak = 0, cancelled = 0;
        int systemMouse = 0, qtMouse = 0, otherMouse = 0;
        QString penStatus = QStringLiteral("尚未收到原生笔事件");
        struct Stroke { QPoint point; quint16 pressure; bool start; bool eraser; };
        QList<Stroke> strokes;
        bool penDown = false;
        QSet<int> received;
        TouchObserver observer;
        window.installEventFilter(&observer);
        const auto draw = [&] {
            QImage frame(960, 600, QImage::Format_RGB32);
            frame.fill(QColor("#162234"));
            QPainter painter(&frame);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setFont(QFont("Microsoft YaHei UI", 16));
            painter.setPen(Qt::white);
            painter.drawText(28, 44, QStringLiteral("当前 %1 指    峰值 %2 指    鼠标按下 %3 次")
                .arg(active.size()).arg(peak).arg(clicks));
            painter.drawText(28, 80, QStringLiteral("Qt 原始触点峰值 %1    系统取消 %2 次")
                .arg(receivedPeak).arg(cancelled));
            painter.drawText(28, 116, QStringLiteral("鼠标来源：系统合成 %1    Qt 合成 %2    其他 %3")
                .arg(systemMouse).arg(qtMouse).arg(otherMouse));
            painter.drawText(28, 152, penStatus);
            for (int i = 1; i < strokes.size(); ++i) {
                const auto& s = strokes[i];
                if (s.start) continue;
                painter.setPen(QPen(s.eraser ? QColor("#162234") : QColor("#55d9b4"),
                    s.eraser ? 30 : 1 + s.pressure / 4096.0, Qt::SolidLine, Qt::RoundCap));
                painter.drawLine(strokes[i - 1].point, s.point);
            }
            painter.setPen(Qt::white);
            if (active.isEmpty())
                painter.drawText(frame.rect(), Qt::AlignCenter, QStringLiteral("请在画面内用双指缩放，然后逐个抬起"));
            for (auto it = active.cbegin(); it != active.cend(); ++it) {
                painter.setBrush(QColor::fromHsv((it.key() * 137) % 360, 180, 165));
                painter.drawEllipse(it.value(), 42, 42);
                painter.drawText(QRect(it.value() - QPoint(42, 42), QSize(84, 84)),
                                 Qt::AlignCenter, QString::number(it.key()));
            }
            painter.end();
            window.presentFrame(frame);
        };
        observer.observe = [&](QEvent* event) {
            switch (event->type()) {
            case QEvent::MouseButtonPress:
                switch (static_cast<QMouseEvent*>(event)->source()) {
                case Qt::MouseEventSynthesizedBySystem: ++systemMouse; break;
                case Qt::MouseEventSynthesizedByQt: ++qtMouse; break;
                default: ++otherMouse; break;
                }
                break;
            case QEvent::TouchCancel:
                ++cancelled;
                received.clear();
                break;
            case QEvent::TouchBegin:
            case QEvent::TouchUpdate:
            case QEvent::TouchEnd:
                for (const auto& point : static_cast<QTouchEvent*>(event)->points()) {
                    if (point.state() == QEventPoint::State::Released) received.remove(point.id());
                    else received.insert(point.id());
                }
                receivedPeak = qMax(receivedPeak, int(received.size()));
                if (event->type() == QEvent::TouchEnd) received.clear();
                break;
            default:
                return;
            }
            draw();
        };
        QObject::connect(&window, &MirrorWindow::touchInput, &window,
            [&](quint8 action, quint64 id, quint16, QPoint pos, QSize) {
                if (action == ScrcpyProtocol::kMotionActionUp) active.remove(id);
                else active.insert(id, pos);
                peak = qMax(peak, int(active.size()));
                draw();
            });
        QObject::connect(&window, &MirrorWindow::mouseInput, &window, [&](int action) {
            if (action == ScrcpyProtocol::kMotionActionDown) { ++clicks; draw(); }
        });
        QObject::connect(&window, &MirrorWindow::penInput, &window,
            [&](quint8 action, quint8 tool, QPoint pos, QSize, quint16 pressure,
                qint16 xTilt, qint16 yTilt, qint32 buttons) {
                penStatus = QStringLiteral("笔 %1 · 动作 %2 · 压力 %3 · 倾斜 %4 / %5 · 侧键 %6")
                    .arg(tool == 4 ? QStringLiteral("橡皮擦") : QStringLiteral("笔尖")).arg(action)
                    .arg(pressure / 65535.0, 0, 'f', 3).arg(xTilt / 100.0).arg(yTilt / 100.0).arg(buttons);
                if (action == 0 || action == 2) {
                    strokes.append({pos, pressure, !penDown, tool == 4});
                    if (strokes.size() > 2048) strokes.removeFirst();
                    penDown = true;
                } else penDown = false;
                draw();
            });
        draw();
        window.show();
        return app.exec();
    }
    QImage frame(400, 400, QImage::Format_RGB32);
    frame.fill(Qt::black);
    window.presentFrame(frame);
    window.resize(640, 440);
    window.show();
    app.processEvents();
    {
        const auto oldMode = AppConfig::windowsKeyPassthrough;
        int keyEvents = 0;
        int lastKey = 0;
        bool sawMetaDown = false;
        bool sawMetaUp = false;
        const QMetaObject::Connection conn = QObject::connect(
            &window, &MirrorWindow::keyInput, &window,
            [&](bool down, int key, Qt::KeyboardModifiers modifiers, const QString&) {
                ++keyEvents;
                lastKey = key;
                if (down && key == Qt::Key_Meta && (modifiers & Qt::MetaModifier)) sawMetaDown = true;
                if (!down && key == Qt::Key_Meta && !(modifiers & Qt::MetaModifier)) sawMetaUp = true;
            });
        AppConfig::windowsKeyPassthrough = AppConfig::WindowsKeyPassthrough::Disabled;
        CHECK(!window.windowsKeyPassthroughActive());
        AppConfig::windowsKeyPassthrough = AppConfig::WindowsKeyPassthrough::Always;
        CHECK(window.windowsKeyPassthroughActive());
        window.deliverHookedWindowsKey(true);
        window.deliverHookedWindowsKey(false);
        CHECK(keyEvents == 2 && lastKey == Qt::Key_Meta && sawMetaDown && sawMetaUp);
        AppConfig::windowsKeyPassthrough = AppConfig::WindowsKeyPassthrough::FullscreenOnly;
        CHECK(window.windowsKeyPassthroughActive() == window.isFullScreen());
        AppConfig::windowsKeyPassthrough = oldMode;
        QObject::disconnect(conn);
    }
    struct Contact { int action; quint64 id; quint16 pressure; QPoint pos; };
    QList<Contact> events;
    int mouse = 0;
    QObject::connect(&window, &MirrorWindow::touchInput, &window,
        [&](quint8 action, quint64 id, quint16 pressure, QPoint pos, QSize) {
            events.append({action, id, pressure, pos});
        });
    QObject::connect(&window, &MirrorWindow::mouseInput, &window, [&] { ++mouse; });
    auto* device = QTest::createTouchDevice();
    auto touch = QTest::touchEvent(&window, device, false);
    const QPoint p(250, 200), q(350, 200);
    touch.press(7, p).press(42, q).commit();
    CHECK(events.size() == 2 && events[0].action == 0 && events[1].action == 0);
    CHECK(events[0].id == 7 && events[1].id == 42 && events[0].pressure == 65535);
    touch.stationary(7).move(42, QPoint(630, 200)).commit();
    CHECK(events.size() == 3 && events.last().action == 2 && events.last().pos.x() == 399);
    touch.release(7, p).stationary(42).commit();
    CHECK(events.last().id == 7 && events.last().action == 1 && !events.last().pressure);
    touch.release(42, q).commit();
    CHECK(events.size() == 5 && events.last().id == 42 && events.last().action == 1);
    events.clear();
    for (int id = 0; id < 10; ++id) touch.press(id, p + QPoint(id * 10, 0));
    touch.commit();
    CHECK(events.size() == 10);
    for (int id = 0; id < 10; ++id)
        CHECK(events[id].id == quint64(id) && events[id].action == 0);
    for (int id = 0; id < 10; ++id) touch.release(id, p + QPoint(id * 10, 0));
    touch.commit();
    CHECK(events.size() == 20);
    for (auto type : {QEvent::FocusOut, QEvent::TouchCancel, QEvent::WindowDeactivate}) {
        events.clear();
        touch.press(7, p).commit();
        QTouchEvent cancel(QEvent::TouchCancel, device);
        QFocusEvent focus(QEvent::FocusOut);
        QEvent deactivate(QEvent::WindowDeactivate);
        if (type == QEvent::TouchCancel) QApplication::sendEvent(&window, &cancel);
        else if (type == QEvent::FocusOut) QApplication::sendEvent(&window, &focus);
        else QApplication::sendEvent(&window, &deactivate);
        CHECK(events.size() == 2 && events.last().action == 1);
        touch.release(7, p).commit();
        CHECK(events.size() == 2);
    }
    const auto syntheticMouse = [&](QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, p, p, window.mapToGlobal(p), button, buttons, {},
                          Qt::MouseEventSynthesizedBySystem);
        QApplication::sendEvent(&window, &event);
    };
    touch.press(7, p).commit();
    syntheticMouse(QEvent::MouseMove, Qt::NoButton, {});
    syntheticMouse(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
    syntheticMouse(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
    touch.release(7, p).commit();
    syntheticMouse(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
    syntheticMouse(QEvent::MouseButtonRelease, Qt::LeftButton, {});
    CHECK(mouse == 0);
    QTest::mouseClick(&window, Qt::LeftButton, {}, p);
    CHECK(mouse == 2);
    // A remote client that sends only mouse events must still work.
    syntheticMouse(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
    syntheticMouse(QEvent::MouseButtonRelease, Qt::LeftButton, {});
    CHECK(mouse == 4);

    // 鼠标左右侧键映射为 Android BACK/FORWARD 按键位，滚轮累计满一格才转发。
    {
        struct MouseEvent { int action; int actionButton; int buttons; Qt::MouseButton qtButton; };
        QList<MouseEvent> mouseEvents;
        const QMetaObject::Connection mouseConn = QObject::connect(
            &window, &MirrorWindow::mouseInput, &window,
            [&](int action, int actionButton, int buttons, const QPoint&, const QSize&,
                Qt::MouseButton qtButton, Qt::KeyboardModifiers) {
                mouseEvents.append({action, actionButton, buttons, qtButton});
            });
        QMouseEvent backPress(QEvent::MouseButtonPress, p, window.mapToGlobal(p),
                              Qt::BackButton, Qt::BackButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &backPress);
        CHECK(mouseEvents.size() == 1 && mouseEvents.last().action == 0
              && mouseEvents.last().actionButton == ScrcpyProtocol::kMotionButtonBack
              && mouseEvents.last().qtButton == Qt::BackButton);
        QMouseEvent backRelease(QEvent::MouseButtonRelease, p, window.mapToGlobal(p),
                                Qt::BackButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &backRelease);
        CHECK(mouseEvents.size() == 2 && mouseEvents.last().action == 1
              && mouseEvents.last().actionButton == ScrcpyProtocol::kMotionButtonBack
              && mouseEvents.last().buttons == 0);
        QMouseEvent forwardPress(QEvent::MouseButtonPress, p, window.mapToGlobal(p),
                                 Qt::ForwardButton, Qt::ForwardButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &forwardPress);
        QMouseEvent forwardRelease(QEvent::MouseButtonRelease, p, window.mapToGlobal(p),
                                   Qt::ForwardButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &forwardRelease);
        CHECK(mouseEvents.size() == 4
              && mouseEvents[2].actionButton == ScrcpyProtocol::kMotionButtonForward
              && mouseEvents[3].action == 1
              && mouseEvents[3].actionButton == ScrcpyProtocol::kMotionButtonForward);
        QObject::disconnect(mouseConn);

        QList<QPair<float, float>> scrolls;
        const QMetaObject::Connection scrollConn = QObject::connect(
            &window, &MirrorWindow::scrollInput, &window,
            [&](const QPoint&, const QSize&, float h, float v, int, Qt::KeyboardModifiers) {
                scrolls.append({h, v});
            });
        const auto sendWheel = [&](int dx, int dy) {
            QWheelEvent wheel(p, window.mapToGlobal(p), QPoint(), QPoint(dx, dy),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(&window, &wheel);
        };
        sendWheel(0, 60);
        CHECK(scrolls.isEmpty());
        sendWheel(0, 60);
        CHECK(scrolls.size() == 1 && scrolls.last().first == 0.0f
              && scrolls.last().second == 1.0f);
        sendWheel(120, -240);
        CHECK(scrolls.size() == 2 && scrolls.last().first == 1.0f
              && scrolls.last().second == -2.0f);
        sendWheel(0, 60);
        window.releaseTouches();
        sendWheel(0, 60);
        CHECK(scrolls.size() == 2);
        QObject::disconnect(scrollConn);
    }
    QList<Contact> pen;
    qint16 lastXTilt = 0, lastYTilt = 0;
    qint32 lastButtons = 0;
    QObject::connect(&window, &MirrorWindow::penInput, &window,
        [&](quint8 action, quint8 tool, QPoint pos, QSize, quint16 pressure, qint16 x, qint16 y, qint32 buttons) {
            pen.append({action, tool, pressure, pos});
            lastXTilt = x;
            lastYTilt = y;
            lastButtons = buttons;
        });
    QPointingDevice stylus("test pen", 900, QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen, QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    const auto sendPen = [&](QEvent::Type type, qreal pressure, Qt::MouseButtons buttons) {
        QTabletEvent event(type, &stylus, p, window.mapToGlobal(p), pressure, 15, -20, 0, 0, 0, {},
                           type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton, buttons);
        QApplication::sendEvent(&window, &event);
        return event.isAccepted();
    };
    CHECK(sendPen(QEvent::TabletMove, 0, {}));
    CHECK(!pen.isEmpty() && pen.last().action == 9);
    CHECK(sendPen(QEvent::TabletPress, 0.25, Qt::LeftButton));
    CHECK(pen.last().action == 0 && pen.last().id == 2 && pen.last().pressure == 16384);
    CHECK(sendPen(QEvent::TabletMove, 0.75, Qt::LeftButton));
    CHECK(pen.last().action == 2 && pen.last().pressure == 49151);
    CHECK(lastXTilt == 1500 && lastYTilt == -2000);
    window.releaseTouches();
    CHECK(pen.last().action == 1 && pen.last().pressure == 0);
    CHECK(sendPen(QEvent::TabletMove, 0.5, {}));
    CHECK(pen.last().action == 9 && pen.last().pressure == 0);
    CHECK(sendPen(QEvent::TabletMove, 0.5, Qt::LeftButton));
    CHECK(pen.last().action == 7 && pen.last().pressure == 0);
    window.releaseTouches();
    CHECK(sendPen(QEvent::TabletMove, 0, Qt::RightButton));
    CHECK(pen.last().action == 9 && lastButtons == 32);
    QTabletEvent proximity(QEvent::TabletLeaveProximity, &stylus, p, window.mapToGlobal(p),
                           0, 0, 0, 0, 0, 0, {}, Qt::NoButton, {});
    QApplication::sendEvent(&app, &proximity);
    CHECK(pen.last().action == 10);
    QPointingDevice eraser("test eraser", 901, QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Eraser, QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    QTabletEvent erasePress(QEvent::TabletPress, &eraser, p, window.mapToGlobal(p),
                           0.5, 0, 0, 0, 0, 0, {}, Qt::LeftButton, Qt::LeftButton);
    QApplication::sendEvent(&window, &erasePress);
    CHECK(pen.last().action == 0 && pen.last().id == 4);
    window.hide();
    CHECK(pen.last().action == 1 && !pen.last().pressure);
    const auto penPacket = ScrcpyProtocol::injectPenMessage(2, 4, 1, 2, 400, 400, 0x8137, 1500, -2000, 32);
    CHECK(penPacket.size() == 37 && penPacket[0] == 32 && penPacket[32] == 4);
    CHECK(qFromBigEndian<qint16>(penPacket.constData() + 35) == -2000);
    const auto packet = ScrcpyProtocol::injectTouchMessage(2, 42, 1, 2, 400, 400, 0x8137, 0, 0);
    CHECK(qFromBigEndian<quint64>(packet.constData() + 2) == 42);
    CHECK(qFromBigEndian<quint16>(packet.constData() + 22) == 0x8137);
    return 0;
}
