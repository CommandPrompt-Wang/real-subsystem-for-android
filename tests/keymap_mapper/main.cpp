// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mirror/keymapmapper.h"

#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLineF>
#include <QThread>

#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x; return 1; } } while (false)

namespace {

struct TouchEvent
{
    quint8 action = 0;
    quint64 id = 0;
    QPoint pos;
    QSize size;
    quint16 pressure = 0;
};

void pump(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
}

KeymapProfile enabledProfile()
{
    KeymapProfile profile;
    profile.package = QStringLiteral("test");
    profile.enabled = true;
    return profile;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QSize frame(400, 200);

    // 未启用配置：什么也不消费、不产生触摸。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        profile.enabled = false;
        KeymapControl tap;
        tap.type = KeymapControl::Type::Tap;
        tap.x = 0.25;
        tap.y = 0.5;
        tap.key = QStringLiteral("F");
        profile.controls.append(tap);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(!mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.isEmpty());
    }

    // 点按：按住保持、松开抬起；重复按下不重复触发；未映射键不消费。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl tap;
        tap.type = KeymapControl::Type::Tap;
        tap.x = 0.25;
        tap.y = 0.5;
        tap.key = QStringLiteral("F");
        profile.controls.append(tap);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(!mapper.handleKey(true, Qt::Key_G, Qt::NoModifier, frame));
        CHECK(events.isEmpty());
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 1);
        CHECK(events[0].action == 0 && events[0].id == KeymapMapper::pointerIdForControl(0));
        CHECK(events[0].pos == QPoint(100, 100) && events[0].pressure == 0xffff);
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame)); // auto-repeat
        CHECK(events.size() == 1);
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events[1].action == 1 && events[1].pressure == 0);
        CHECK(events[1].pos == QPoint(100, 100));
        // WSA-Next Mapper::Button：绑定到该键的松开事件仍归映射认领；重复松开不会产生额外触摸，
        // 会话层用 passedDown 保证按下曾透传的键松开仍交还 Android。
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        // 没有 Ctrl+F 组合绑定时，F 仍命中普通 F；松开即使修饰键先松也能抬起。
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::ControlModifier, frame));
        CHECK(events.size() == 3 && events[2].action == 0);
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 4 && events[3].action == 1);
    }

    // 定时点按：duration>0 按下后自动抬起；提前松键不会额外抬起。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl tap;
        tap.type = KeymapControl::Type::Tap;
        tap.x = 0.5;
        tap.y = 0.5;
        tap.key = QStringLiteral("F");
        tap.duration = 30;
        profile.controls.append(tap);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events[0].action == 0);
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 1);
        pump(80);
        CHECK(events.size() == 2 && events[1].action == 1 && events[1].pos == QPoint(200, 100));
    }

    // 滑动：按下立即落点，按 duration 插值移动，结束自动抬起；松开键不取消。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl swipe;
        swipe.type = KeymapControl::Type::Swipe;
        swipe.x = 0.2;
        swipe.y = 0.5;
        swipe.toX = 0.8;
        swipe.toY = 0.5;
        swipe.duration = 60;
        swipe.key = QStringLiteral("E");
        profile.controls.append(swipe);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_E, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events[0].action == 0 && events[0].pos == QPoint(80, 100));
        CHECK(mapper.handleKey(false, Qt::Key_E, Qt::NoModifier, frame));
        pump(25);
        CHECK(events.size() >= 2 && events.last().action == 2);
        CHECK(events.last().pos.x() > 80 && events.last().pos.x() < 320);
        CHECK(events.last().pos.y() == 100);
        pump(80);
        CHECK(events.last().action == 1 && events.last().pos == QPoint(320, 100));
        bool sawMove = false;
        for (const TouchEvent& event : events)
        {
            if (event.action == 2 && event.pos.x() > 80 && event.pos.x() <= 320)
            {
                sawMove = true;
            }
        }
        CHECK(sawMove);
        CHECK(events.first().id == events.last().id);
    }

    // 摇杆：从中心外的小圈沿方向起笔（避开正中心对齐误差），方向键生成偏移；对角线归一化；松开一指保持另一方向；全松抬起。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl joystick;
        joystick.type = KeymapControl::Type::Joystick;
        joystick.x = 0.5;
        joystick.y = 0.5;
        joystick.radius = 0.25; // 200 * 0.25 = 50 px
        joystick.keys = {QStringLiteral("W"), QStringLiteral("A"),
                         QStringLiteral("S"), QStringLiteral("D")};
        profile.controls.append(joystick);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_W, Qt::NoModifier, frame));
        // 半径 50 px，起点在中心外 12% = 6 px 的小圈上。
        CHECK(events.size() == 2 && events[0].action == 0 && events[0].pos == QPoint(200, 94));
        CHECK(events[1].action == 2 && events[1].pos == QPoint(200, 50));
        // 摇杆到达目标后保持按住：不重复回中起笔，按键自动重复也不产生新事件。
        pump(120);
        CHECK(events.size() == 2 && events.last().action == 2
              && events.last().pos == QPoint(200, 50));
        CHECK(mapper.handleKey(true, Qt::Key_W, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        CHECK(mapper.handleKey(true, Qt::Key_D, Qt::NoModifier, frame));
        CHECK(events.size() == 3 && events[2].action == 2);
        CHECK(qAbs(events[2].pos.x() - (200 + 35.36)) <= 1);
        CHECK(qAbs(events[2].pos.y() - (100 - 35.36)) <= 1);
        pump(80);
        CHECK(events.size() == 3 && events.last().pos == events[2].pos);
        CHECK(mapper.handleKey(false, Qt::Key_W, Qt::NoModifier, frame));
        CHECK(events.size() == 4 && events[3].action == 2 && events[3].pos == QPoint(250, 100));
        CHECK(mapper.handleKey(false, Qt::Key_D, Qt::NoModifier, frame));
        CHECK(events.size() == 5 && events[4].action == 1 && events[4].pos == QPoint(250, 100));
    }

    // 摇杆相反方向同时按下回到中心，仍保持按下；松开一键后恢复剩余方向。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl joystick;
        joystick.type = KeymapControl::Type::Joystick;
        joystick.x = 0.5;
        joystick.y = 0.5;
        joystick.radius = 0.25;
        joystick.keys = {QStringLiteral("W"), QStringLiteral("A"),
                         QStringLiteral("S"), QStringLiteral("D")};
        profile.controls.append(joystick);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_W, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        CHECK(mapper.handleKey(true, Qt::Key_S, Qt::NoModifier, frame));
        CHECK(events.size() == 3 && events[2].action == 1 && events[2].pos == QPoint(200, 50));
        CHECK(mapper.handleKey(false, Qt::Key_S, Qt::NoModifier, frame));
        CHECK(events.size() == 5 && events[3].action == 0 && events[3].pos == QPoint(200, 94));
        CHECK(events[4].action == 2 && events[4].pos == QPoint(200, 50));
        CHECK(mapper.handleKey(false, Qt::Key_W, Qt::NoModifier, frame));
        CHECK(events.last().action == 1 && events.last().pos == QPoint(200, 50));
    }

    // 视角区域：鼠标进入区域后从中心起笔，移动产生 MOVE；移到边缘抬起重置；离开区域抬起并恢复普通鼠标。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.75; // 300,100
        look.y = 0.5;
        look.radius = 0.25; // 50 px
        look.sensitivity = 1.0;
        profile.controls.append(look);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(!mapper.handleMouseMove(QPointF(50, 50), frame));
        CHECK(events.isEmpty());
        CHECK(mapper.handleMouseMove(QPointF(300, 100), frame));
        CHECK(events.size() == 1 && events[0].action == 0 && events[0].pos == QPoint(300, 100));
        CHECK(mapper.handleMouseMove(QPointF(310, 110), frame));
        CHECK(events.size() == 1); // 位移先累积，下一帧才落笔
        pump(25);
        CHECK(events.size() == 2 && events[1].action == 2
              && events[1].pos == QPoint(310, 110));
        CHECK(mapper.handleMouseMove(QPointF(328, 128), frame));
        pump(25);
        CHECK(events.size() == 3 && events[2].action == 2
              && events[2].pos == QPoint(328, 128));
        CHECK(mapper.handleLockedMouseMove(QPointF(10, 10), frame));
        pump(25);
        CHECK(events.size() == 4 && events[3].action == 2);
        const QPoint boundary = events[3].pos;
        const double boundaryDistance = QLineF(QPointF(300, 100), QPointF(boundary)).length();
        CHECK(boundaryDistance <= 50.5); // 只走到实际位移与圆边界的交点，不额外跳到边界
        pump(90);
        bool liftedAtBoundary = false, replantedAtCenter = false;
        for (int i = 4; i < events.size(); ++i)
        {
            if (events[i].action == 1 && events[i].pos == boundary)
            {
                liftedAtBoundary = true;
            }
            if (events[i].action == 0 && events[i].pos == QPoint(300, 100))
            {
                replantedAtCenter = true;
            }
        }
        CHECK(liftedAtBoundary && replantedAtCenter);
        CHECK(!mapper.handleMouseMove(QPointF(20, 150), frame));
        CHECK(events.last().action == 1);
    }

    // 按键绑定视角：按住绑定键后任意位置移动均可拖动，松开按键抬起。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.3;
        look.key = QStringLiteral("L");
        profile.controls.append(look);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(!mapper.handleMouseMove(QPointF(10, 10), frame));
        CHECK(events.isEmpty());
        CHECK(mapper.handleKey(true, Qt::Key_L, Qt::NoModifier, frame));
        CHECK(mapper.handleMouseMove(QPointF(10, 10), frame));
        CHECK(events.size() == 1 && events[0].action == 0);
        CHECK(mapper.handleMouseMove(QPointF(20, 20), frame));
        pump(25);
        CHECK(events.size() == 2 && events[1].action == 2);
        CHECK(mapper.handleKey(false, Qt::Key_L, Qt::NoModifier, frame));
        CHECK(events.size() == 3 && events[2].action == 1
              && events[2].pos == events[1].pos);
        CHECK(!mapper.handleMouseMove(QPointF(30, 30), frame));
    }

    // 失焦释放：抬起所有触点并清空按键状态；之后绑定键的松开仍由映射认领，但不再产生触摸
    // （会话 passedDown 为 false，不会发给 Android）。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl tap;
        tap.type = KeymapControl::Type::Tap;
        tap.x = 0.5;
        tap.y = 0.5;
        tap.key = QStringLiteral("F");
        profile.controls.append(tap);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 1);
        mapper.releaseAll();
        CHECK(events.size() == 2 && events[1].action == 1 && events[1].pos == QPoint(200, 100));
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        mapper.releaseAll();
        CHECK(events.size() == 2);
    }

    // 编辑暂停：进入暂停立即抬起映射触点，暂停期间键透传；退出暂停后仍按住的键等松开才恢复映射。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl tap;
        tap.type = KeymapControl::Type::Tap;
        tap.x = 0.5;
        tap.y = 0.5;
        tap.key = QStringLiteral("F");
        profile.controls.append(tap);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events[0].action == 0);
        mapper.setPaused(true);
        CHECK(mapper.isPaused());
        CHECK(events.size() == 2 && events[1].action == 1 && events[1].pos == QPoint(200, 100));
        // 暂停期间松键与重新按键都原样透传，不产生触摸。
        CHECK(!mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(!mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        // 停用时仍按住的 F 在恢复后要先放开，不能立即再次触发映射。
        mapper.setPaused(false);
        CHECK(!mapper.isPaused());
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame)); // auto-repeat 被消费
        CHECK(events.size() == 2);
        CHECK(!mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame)); // 松开透传
        CHECK(events.size() == 2);
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 3 && events[2].action == 0);
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 4 && events[3].action == 1);
    }

    // 视角区域同样受编辑暂停影响：暂停时抬起触点并恢复普通鼠标，恢复后重新生效。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.4;
        profile.controls.append(look);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(!mapper.handleMouseMove(QPointF(100, 100), frame));
        mapper.setPaused(true);
        CHECK(!mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(events.isEmpty());
        mapper.setPaused(false);
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(events.size() == 1 && events[0].action == 0);
        mapper.setPaused(true);
        CHECK(events.size() == 2 && events[1].action == 1 && events[1].pos == QPoint(200, 100));
        CHECK(!mapper.handleMouseMove(QPointF(210, 100), frame));
        CHECK(events.size() == 2);
    }

    // WSA-Next 按键命名与组合键优先级：Ctrl+Q 优先于 Q，Ctrl+Shift+Q 优先于 Ctrl+Q。
    {
        CHECK(KeymapKeys::canonical(QStringLiteral("ctrl+shift+q"))
              == QStringLiteral("Ctrl+Shift+Q"));
        CHECK(KeymapKeys::withModifiers(QStringLiteral("Q"),
                                        Qt::ControlModifier | Qt::ShiftModifier)
              == QStringLiteral("Ctrl+Shift+Q"));
        CHECK(KeymapKeys::canonical(QStringLiteral("MouseBack")) == QStringLiteral("XButton1"));
        CHECK(KeymapKeys::canonical(QStringLiteral("MouseForward")) == QStringLiteral("XButton2"));
        CHECK(KeymapKeys::canonical(QStringLiteral("WheelUp")) == QStringLiteral("WheelUp"));
        CHECK(KeymapKeys::canonical(QStringLiteral("ctrl+lbutton")) == QStringLiteral("Ctrl+LButton"));
        CHECK(KeymapKeys::withModifiers(QStringLiteral("LButton"), Qt::ControlModifier)
              == QStringLiteral("Ctrl+LButton"));
        CHECK(KeymapKeys::canonical(QStringLiteral("shift+wheelup"))
              == QStringLiteral("Shift+WheelUp"));
        CHECK(KeymapKeys::nameForQtKey(Qt::Key_Semicolon) == QStringLiteral("Semicolon"));
        CHECK(KeymapKeys::nameForQtKey(Qt::Key_Apostrophe) == QStringLiteral("Quote"));

        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl plain;
        plain.type = KeymapControl::Type::Tap;
        plain.x = 0.25;
        plain.y = 0.5;
        plain.key = QStringLiteral("Q");
        KeymapControl ctrl = plain;
        ctrl.x = 0.75;
        ctrl.key = QStringLiteral("Ctrl+Q");
        KeymapControl both = plain;
        both.x = 0.5;
        both.y = 0.25;
        both.key = QStringLiteral("Ctrl+Shift+Q");
        KeymapControl modifierOnly = plain;
        modifierOnly.x = 0.5;
        modifierOnly.y = 0.75;
        modifierOnly.key = QStringLiteral("Ctrl");
        profile.controls = {plain, ctrl, both, modifierOnly};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events[0].action == 0 && events[0].pos == QPoint(100, 100));
        CHECK(mapper.handleKey(false, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events[1].action == 1 && events[1].pos == QPoint(100, 100));

        CHECK(mapper.handleKey(true, Qt::Key_Q, Qt::ControlModifier, frame));
        CHECK(events.size() == 3 && events[2].action == 0 && events[2].pos == QPoint(300, 100));
        CHECK(mapper.handleKey(false, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 4 && events[3].action == 1 && events[3].pos == QPoint(300, 100));

        CHECK(mapper.handleKey(true, Qt::Key_Q,
                               Qt::ControlModifier | Qt::ShiftModifier, frame));
        CHECK(events.size() == 5 && events[4].action == 0 && events[4].pos == QPoint(200, 50));
        CHECK(mapper.handleKey(false, Qt::Key_Q, Qt::ControlModifier, frame));
        CHECK(events.size() == 6 && events[5].action == 1 && events[5].pos == QPoint(200, 50));

        CHECK(mapper.handleKey(true, Qt::Key_Control, Qt::ControlModifier, frame));
        CHECK(events.size() == 7 && events[6].action == 0 && events[6].pos == QPoint(200, 150));
        CHECK(mapper.handleKey(false, Qt::Key_Control, Qt::NoModifier, frame));
        CHECK(events.size() == 8 && events[7].action == 1 && events[7].pos == QPoint(200, 150));
    }

    // 鼠标左/右/中键、左右侧键与上下滚轮：按键按住/松开、滚轮触发短脉冲。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        const auto addTap = [&profile](const QString& key, double x, double y) {
            KeymapControl control;
            control.type = KeymapControl::Type::Tap;
            control.x = x;
            control.y = y;
            control.key = key;
            profile.controls.append(control);
        };
        addTap(QStringLiteral("LButton"), 0.2, 0.5);
        addTap(QStringLiteral("RButton"), 0.4, 0.5);
        addTap(QStringLiteral("XButton1"), 0.6, 0.5);
        addTap(QStringLiteral("XButton2"), 0.8, 0.5);
        addTap(QStringLiteral("WheelUp"), 0.5, 0.2);
        addTap(QStringLiteral("WheelDown"), 0.5, 0.8);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        const struct { Qt::MouseButton button; QPoint pos; } buttons[] = {
            {Qt::LeftButton, QPoint(80, 100)},
            {Qt::RightButton, QPoint(160, 100)},
            {Qt::BackButton, QPoint(240, 100)},
            {Qt::ForwardButton, QPoint(320, 100)},
        };
        for (const auto& item : buttons)
        {
            const int before = events.size();
            CHECK(mapper.handleMouseButton(true, item.button, Qt::NoModifier, frame));
            CHECK(events.size() == before + 1 && events.last().action == 0
                  && events.last().pos == item.pos);
            CHECK(mapper.handleMouseButton(false, item.button, Qt::NoModifier, frame));
            CHECK(events.size() == before + 2 && events.last().action == 1
                  && events.last().pos == item.pos);
        }
        CHECK(mapper.handleMouseWheel(0.0f, 1.0f, Qt::NoModifier, frame));
        CHECK(events.size() == 9 && events.last().action == 0
              && events.last().pos == QPoint(200, 40));
        pump(100);
        CHECK(events.size() == 10 && events.last().action == 1
              && events.last().pos == QPoint(200, 40));
        CHECK(mapper.handleMouseWheel(0.0f, -1.0f, Qt::NoModifier, frame));
        pump(100);
        CHECK(events.size() == 12 && events.last().action == 1
              && events.last().pos == QPoint(200, 160));
        CHECK(!mapper.handleMouseWheel(1.0f, 0.0f, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseButton(true, Qt::MiddleButton, Qt::NoModifier, frame));

        // WSA-Next Mapper::Button：绑定到该鼠标键/按键的控件，其松开仍由映射认领（即使按下状态已因配置重载被清掉）。
        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        mapper.setProfile(profile);
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        KeymapProfile withF = profile;
        KeymapControl fTap;
        fTap.type = KeymapControl::Type::Tap;
        fTap.key = QStringLiteral("F");
        withF.controls.append(fTap);
        mapper.setProfile(withF);
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        mapper.setProfile(withF);
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
    }

    // 键盘修饰键 + 鼠标按键/滚轮组合：Ctrl+LButton 优先于 LButton，按下记录的组合在修饰键先松开时也能正确抬起。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        const auto addTap = [&profile](const QString& key, double x, double y) {
            KeymapControl control;
            control.type = KeymapControl::Type::Tap;
            control.x = x;
            control.y = y;
            control.key = key;
            profile.controls.append(control);
        };
        addTap(QStringLiteral("LButton"), 0.2, 0.5);
        addTap(QStringLiteral("Ctrl+LButton"), 0.5, 0.5);
        addTap(QStringLiteral("Ctrl+Shift+LButton"), 0.8, 0.5);
        addTap(QStringLiteral("WheelUp"), 0.3, 0.2);
        addTap(QStringLiteral("Ctrl+WheelUp"), 0.7, 0.2);
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events.last().action == 0
              && events.last().pos == QPoint(80, 100));
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events.last().action == 1
              && events.last().pos == QPoint(80, 100));

        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::ControlModifier, frame));
        CHECK(events.size() == 3 && events.last().action == 0
              && events.last().pos == QPoint(200, 100));
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.size() == 4 && events.last().action == 1
              && events.last().pos == QPoint(200, 100));

        CHECK(mapper.handleMouseButton(true, Qt::LeftButton,
                                       Qt::ControlModifier | Qt::ShiftModifier, frame));
        CHECK(events.size() == 5 && events.last().action == 0
              && events.last().pos == QPoint(320, 100));
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::ControlModifier, frame));
        CHECK(events.size() == 6 && events.last().action == 1
              && events.last().pos == QPoint(320, 100));

        CHECK(!mapper.handleMouseButton(true, Qt::RightButton, Qt::ControlModifier, frame));
        CHECK(!mapper.handleMouseButton(false, Qt::RightButton, Qt::ControlModifier, frame));
        CHECK(events.size() == 6);

        CHECK(mapper.handleMouseWheel(0.0f, 1.0f, Qt::NoModifier, frame));
        CHECK(events.size() == 7 && events.last().action == 0
              && events.last().pos == QPoint(120, 40));
        pump(100);
        CHECK(events.size() == 8 && events.last().action == 1
              && events.last().pos == QPoint(120, 40));
        CHECK(mapper.handleMouseWheel(0.0f, 1.0f, Qt::ControlModifier, frame));
        CHECK(events.size() == 9 && events.last().action == 0
              && events.last().pos == QPoint(280, 40));
        pump(100);
        CHECK(events.size() == 10 && events.last().action == 1
              && events.last().pos == QPoint(280, 40));
        CHECK(mapper.handleMouseWheel(0.0f, 1.0f, Qt::ShiftModifier, frame));
        CHECK(events.size() == 11 && events.last().action == 0
              && events.last().pos == QPoint(120, 40));
        pump(100);
        CHECK(events.size() == 12 && events.last().action == 1
              && events.last().pos == QPoint(120, 40));
    }

    // 不同控件分配不同指针 ID；编辑器单位元数据不影响运行时归一化坐标。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl first;
        first.type = KeymapControl::Type::Tap;
        first.x = 0.5;
        first.y = 0.5;
        first.radius = 0.2;
        first.key = QStringLiteral("F");
        first.xMetric = {KeymapMetric::Unit::Pixel, 999.0, true};
        KeymapControl second = first;
        second.key = QStringLiteral("G");
        second.x = 0.75;
        profile.controls = {first, second};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(mapper.handleKey(true, Qt::Key_G, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        CHECK(events[0].id != events[1].id);
        CHECK(events[0].pos == QPoint(200, 100) && events[1].pos == QPoint(300, 100));
        CHECK(events[0].id != quint64(-1) && events[1].id != quint64(-1));
        mapper.releaseAll();
        CHECK(events.size() == 4);
    }

    // 鼠标锁定：进入视角区域后锁定并把相对位移用于视角拖动；切换模式可用鼠标按键解除/恢复。
    {
        KeymapProfile defaults;
        CHECK(defaults.freeCursor.isEmpty());
        CHECK(defaults.freeCursorMode == FreeCursorMode::Hold);
        CHECK(!defaults.toJson().contains(QStringLiteral("freeCursor")));

        KeymapProfile imported = KeymapProfile::fromJson(QJsonObject{
            {QStringLiteral("freeCursor"), QStringLiteral("RButton")},
            {QStringLiteral("freeCursorMode"), QStringLiteral("toggle")},
        });
        CHECK(imported.freeCursor == QStringLiteral("RButton"));
        CHECK(imported.freeCursorMode == FreeCursorMode::Toggle);
        const QJsonObject exported = imported.toJson();
        CHECK(exported.value(QStringLiteral("freeCursor")).toString() == QStringLiteral("RButton"));
        CHECK(exported.value(QStringLiteral("freeCursorMode")).toString() == QStringLiteral("toggle"));

        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        profile.freeCursor = QStringLiteral("RButton");
        profile.freeCursorMode = FreeCursorMode::Toggle;
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.75;
        look.y = 0.5;
        look.radius = 0.25; // 400x200 -> 中心 (300,100)，半径 50
        look.sensitivity = 1.0;
        KeymapControl leftTap;
        leftTap.type = KeymapControl::Type::Tap;
        leftTap.key = QStringLiteral("LButton");
        leftTap.x = 0.2;
        leftTap.y = 0.5;
        profile.controls = {look, leftTap};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        struct LockEvent
        {
            bool locked = false;
            QPointF center;
            qreal radius = 0;
            QSize frame;
        };
        QList<LockEvent> locks;
        QObject::connect(&mapper, &KeymapMapper::mouseLockChanged, &mapper,
                         [&](bool locked, const QPointF& center, qreal radius, const QSize& size) {
                             locks.append({locked, center, radius, size});
                         });
        CHECK(!mapper.handleMouseMove(QPointF(50, 50), frame));
        CHECK(locks.isEmpty() && events.isEmpty());
        CHECK(mapper.handleMouseMove(QPointF(300, 100), frame));
        CHECK(mapper.isMouseLocked());
        CHECK(locks.size() == 1 && locks.last().locked);
        CHECK(locks.last().center == QPointF(300, 100) && qAbs(locks.last().radius - 50.0) < 0.001);
        CHECK(locks.last().frame == frame);
        CHECK(events.size() == 1 && events.last().action == 0
              && events.last().pos == QPoint(300, 100));
        CHECK(mapper.handleLockedMouseMove(QPointF(10, 0), frame));
        pump(25);
        CHECK(events.size() == 2 && events.last().action == 2
              && events.last().pos == QPoint(310, 100));

        // 切换解除：右键被消费，锁定释放并抬起视角触点；解除期间左键恢复为普通点击。
        CHECK(mapper.handleMouseButton(true, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(locks.size() == 2 && !locks.last().locked);
        CHECK(events.size() == 3 && events.last().action == 1
              && events.last().pos == QPoint(310, 100));
        CHECK(!mapper.handleLockedMouseMove(QPointF(5, 0), frame));
        CHECK(!mapper.handleMouseMove(QPointF(320, 110), frame));
        CHECK(mapper.handleMouseButton(false, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.size() == 3);

        // 光标仍在视角区域内时再按一次切换键，重新锁定并从中心起笔。
        CHECK(mapper.handleMouseButton(true, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseFree() && mapper.isMouseLocked());
        CHECK(locks.size() == 3 && locks.last().locked);
        CHECK(events.size() == 4 && events.last().action == 0
              && events.last().pos == QPoint(300, 100));
        CHECK(mapper.handleMouseButton(false, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(mapper.handleLockedMouseMove(QPointF(-4, 2), frame));
        pump(25);
        CHECK(events.size() == 5 && events.last().action == 2
              && events.last().pos == QPoint(296, 102));

        // 解除后光标离开视角区域，切换解除状态自动复位，再次进入会重新锁定。
        CHECK(mapper.handleMouseButton(true, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree());
        CHECK(mapper.handleMouseButton(false, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseMove(QPointF(20, 150), frame));
        CHECK(!mapper.isMouseFree());
        CHECK(mapper.handleMouseMove(QPointF(300, 100), frame));
        CHECK(mapper.isMouseLocked());
    }

    // 按住解除：视角按键保持按下时，鼠标按键按住临时释放，松开恢复锁定；视角键松开结束会话。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        profile.freeCursor = QStringLiteral("LButton");
        profile.freeCursorMode = FreeCursorMode::Hold;
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.key = QStringLiteral("L");
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.3;
        KeymapControl rightTap;
        rightTap.type = KeymapControl::Type::Tap;
        rightTap.key = QStringLiteral("RButton");
        rightTap.x = 0.8;
        rightTap.y = 0.2;
        profile.controls = {look, rightTap};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        int lockChanges = 0;
        QObject::connect(&mapper, &KeymapMapper::mouseLockChanged, &mapper,
                         [&](bool, const QPointF&, qreal, const QSize&) { ++lockChanges; });
        CHECK(mapper.handleKey(true, Qt::Key_L, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseLocked() && events.isEmpty());
        CHECK(mapper.handleMouseMove(QPointF(10, 10), frame));
        CHECK(mapper.isMouseLocked() && lockChanges == 1);
        CHECK(events.size() == 1 && events.last().action == 0
              && events.last().pos == QPoint(200, 100));

        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked() && lockChanges == 2);
        CHECK(events.size() == 2 && events.last().action == 1
              && events.last().pos == QPoint(200, 100));
        CHECK(!mapper.handleMouseButton(true, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseButton(false, Qt::RightButton, Qt::NoModifier, frame));
        CHECK(events.size() == 2);

        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseFree() && mapper.isMouseLocked() && lockChanges == 3);
        CHECK(events.size() == 3 && events.last().action == 0
              && events.last().pos == QPoint(200, 100));
        CHECK(mapper.handleLockedMouseMove(QPointF(6, 0), frame));
        pump(25);
        CHECK(events.size() == 4 && events.last().action == 2
              && events.last().pos == QPoint(206, 100));

        CHECK(mapper.handleKey(false, Qt::Key_L, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseLocked() && !mapper.isMouseFree() && lockChanges == 4);
        CHECK(events.size() == 5 && events.last().action == 1
              && events.last().pos == QPoint(206, 100));
        CHECK(mapper.handleKey(true, Qt::Key_L, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseLocked() && events.size() == 5);
        CHECK(mapper.handleKey(false, Qt::Key_L, Qt::NoModifier, frame));
    }

    // 双指预设：两个控件的类型仍是普通 swipe（WSA-Next 可读取），
    // 仅用 rs4aGesture 标明同一组合；同一按键同时驱动两个独立触点完成内滑。
    {
        KeymapProfile profile = enabledProfile();
        KeymapControl left;
        left.type = KeymapControl::Type::Swipe;
        left.x = 0.1;
        left.y = 0.5;
        left.toX = 0.4;
        left.toY = 0.5;
        left.duration = 40;
        left.key = QStringLiteral("E");
        left.gesture = {QStringLiteral("pinch"), QStringLiteral("group-a"), 0};
        KeymapControl right;
        right.type = KeymapControl::Type::Swipe;
        right.x = 0.9;
        right.y = 0.5;
        right.toX = 0.6;
        right.toY = 0.5;
        right.duration = 40;
        right.key = QStringLiteral("E");
        right.gesture = {QStringLiteral("pinch"), QStringLiteral("group-a"), 1};
        profile.controls = {left, right};

        const QJsonObject json = profile.toJson();
        const QJsonArray controls = json.value(QStringLiteral("controls")).toArray();
        CHECK(controls.size() == 2);
        for (int i = 0; i < controls.size(); ++i)
        {
            const QJsonObject object = controls.at(i).toObject();
            CHECK(object.value(QStringLiteral("type")).toString() == QStringLiteral("swipe"));
            CHECK(object.value(QStringLiteral("key")).toString() == QStringLiteral("E"));
            const QJsonObject gesture = object.value(QStringLiteral("rs4aGesture")).toObject();
            CHECK(gesture.value(QStringLiteral("kind")).toString() == QStringLiteral("pinch"));
            CHECK(gesture.value(QStringLiteral("group")).toString() == QStringLiteral("group-a"));
            CHECK(gesture.value(QStringLiteral("finger")).toInt(-1) == i);
        }
        KeymapProfile restored = KeymapProfile::fromJson(json);
        restored.enabled = true;
        CHECK(restored.controls.size() == 2);
        CHECK(restored.controls.at(0).gesture.sameGroup(restored.controls.at(1).gesture));
        CHECK(restored.controls.at(0).gesture.finger == 0 && restored.controls.at(1).gesture.finger == 1);
        CHECK(!restored.controls.at(0).extraFields.contains(QStringLiteral("rs4aGesture")));

        KeymapMapper mapper;
        mapper.setProfile(restored);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleKey(true, Qt::Key_E, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        CHECK(events[0].action == 0 && events[1].action == 0);
        CHECK(events[0].id == KeymapMapper::pointerIdForControl(0));
        CHECK(events[1].id == KeymapMapper::pointerIdForControl(1));
        CHECK(events[0].id != events[1].id);
        CHECK(events[0].pos == QPoint(40, 100) && events[1].pos == QPoint(360, 100));
        CHECK(mapper.handleKey(false, Qt::Key_E, Qt::NoModifier, frame));
        pump(20);
        bool leftMoved = false;
        bool rightMoved = false;
        for (const TouchEvent& event : events)
        {
            if (event.action != 2)
            {
                continue;
            }
            if (event.id == KeymapMapper::pointerIdForControl(0) && event.pos.x() > 40)
            {
                leftMoved = true;
            }
            if (event.id == KeymapMapper::pointerIdForControl(1) && event.pos.x() < 360)
            {
                rightMoved = true;
            }
        }
        CHECK(leftMoved && rightMoved);
        pump(100);
        bool leftUp = false;
        bool rightUp = false;
        for (const TouchEvent& event : events)
        {
            if (event.action == 1 && event.id == KeymapMapper::pointerIdForControl(0)
                && event.pos == QPoint(160, 100))
            {
                leftUp = true;
            }
            if (event.action == 1 && event.id == KeymapMapper::pointerIdForControl(1)
                && event.pos == QPoint(240, 100))
            {
                rightUp = true;
            }
        }
        CHECK(leftUp && rightUp);
    }

    // RSA 私有属性：开火键与视角滚轮模式随配置保存/加载，不污染 WSA 标准字段。
    {
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.75;
        look.y = 0.5;
        look.radius = 0.25;
        look.lookWheelMode = LookWheelMode::Zoom;
        KeymapControl fireTap;
        fireTap.type = KeymapControl::Type::Tap;
        fireTap.key = QStringLiteral("F");
        fireTap.x = 0.2;
        fireTap.y = 0.2;
        fireTap.fireKey = true;
        fireTap.unlockMouse = true;
        profile.controls = {look, fireTap};
        QJsonObject json = profile.toJson();
        QJsonArray controls = json.value(QStringLiteral("controls")).toArray();
        CHECK(controls.size() == 2);
        CHECK(controls.at(0).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("look"));
        CHECK(controls.at(0).toObject().value(QStringLiteral("rs4aWheel")).toString() == QStringLiteral("zoom"));
        CHECK(!controls.at(0).toObject().contains(QStringLiteral("rs4aFire")));
        CHECK(!controls.at(0).toObject().contains(QStringLiteral("rs4aUnlockMouse")));
        CHECK(controls.at(1).toObject().value(QStringLiteral("rs4aFire")).toBool());
        CHECK(controls.at(1).toObject().value(QStringLiteral("rs4aUnlockMouse")).toBool());
        CHECK(!controls.at(1).toObject().contains(QStringLiteral("rs4aWheel")));
        KeymapProfile restored = KeymapProfile::fromJson(json);
        CHECK(restored.controls.at(0).lookWheelMode == LookWheelMode::Zoom);
        CHECK(!restored.controls.at(0).fireKey && !restored.controls.at(0).unlockMouse);
        CHECK(restored.controls.at(0).extraFields.isEmpty());
        CHECK(restored.controls.at(1).fireKey && restored.controls.at(1).unlockMouse);
        CHECK(restored.controls.at(1).lookWheelMode == LookWheelMode::None);
        CHECK(!restored.controls.at(1).extraFields.contains(QStringLiteral("rs4aFire")));
        CHECK(!restored.controls.at(1).extraFields.contains(QStringLiteral("rs4aUnlockMouse")));

        CHECK(!profile.toJson().contains(QStringLiteral("rs4aDisableImeOnMouseLock")));
        profile.disableImeOnMouseLock = true;
        json = profile.toJson();
        CHECK(json.value(QStringLiteral("rs4aDisableImeOnMouseLock")).toBool());
        restored = KeymapProfile::fromJson(json);
        CHECK(restored.disableImeOnMouseLock);
        CHECK(!restored.extraFields.contains(QStringLiteral("rs4aDisableImeOnMouseLock")));

        profile.controls[0].lookWheelMode = LookWheelMode::LookUpDown;
        json = profile.toJson();
        controls = json.value(QStringLiteral("controls")).toArray();
        CHECK(controls.at(0).toObject().value(QStringLiteral("rs4aWheel")).toString() == QStringLiteral("look"));
        restored = KeymapProfile::fromJson(json);
        CHECK(restored.controls.at(0).lookWheelMode == LookWheelMode::LookUpDown);
    }

    // 开火键（RSA 私有属性）：仅在鼠标被捕获时触发；无视角控件时不会捕获。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.25;
        KeymapControl fireTap;
        fireTap.type = KeymapControl::Type::Tap;
        fireTap.key = QStringLiteral("F");
        fireTap.x = 0.2;
        fireTap.y = 0.2;
        fireTap.fireKey = true;
        KeymapControl normalTap;
        normalTap.type = KeymapControl::Type::Tap;
        normalTap.key = QStringLiteral("G");
        normalTap.x = 0.3;
        normalTap.y = 0.3;
        profile.controls = {look, fireTap, normalTap};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(!mapper.isMouseLocked());
        // 未捕获时开火键透传，普通动作键不受影响。
        CHECK(!mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(!mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.isEmpty());
        CHECK(mapper.handleKey(true, Qt::Key_G, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events.last().action == 0
              && events.last().id == KeymapMapper::pointerIdForControl(2));
        CHECK(mapper.handleKey(false, Qt::Key_G, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events.last().action == 1);
        // 鼠标进入视角区被捕获后，开火键正常触发。
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        events.clear();
        CHECK(mapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events.last().action == 0
              && events.last().id == KeymapMapper::pointerIdForControl(1));
        CHECK(mapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events.last().action == 1);
        mapper.releaseAll();

        // 没有视角控件的配置里鼠标永远不会被捕获，开火键不触发，普通键照常。
        KeymapMapper noLookMapper;
        KeymapProfile noLook = enabledProfile();
        noLook.controls = {fireTap, normalTap};
        noLookMapper.setProfile(noLook);
        QList<TouchEvent> noLookEvents;
        QObject::connect(&noLookMapper, &KeymapMapper::touch, &noLookMapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             noLookEvents.append({action, id, pos, size, pressure});
                         });
        CHECK(!noLookMapper.handleKey(true, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(!noLookMapper.handleKey(false, Qt::Key_F, Qt::NoModifier, frame));
        CHECK(noLookEvents.isEmpty());
        CHECK(noLookMapper.handleKey(true, Qt::Key_G, Qt::NoModifier, frame));
        CHECK(noLookEvents.size() == 1 && noLookEvents.last().action == 0);
    }

    // 按住 Alt 解除后移出视角区并松开，再按 Alt 点击左键：鼠标未被捕获，左键绑定的开火键与普通键都不得触发。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        profile.freeCursor = QStringLiteral("Alt");
        profile.freeCursorMode = FreeCursorMode::Hold;
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.25;
        KeymapControl leftFire;
        leftFire.type = KeymapControl::Type::Tap;
        leftFire.key = QStringLiteral("LButton");
        leftFire.x = 0.8;
        leftFire.y = 0.2;
        leftFire.fireKey = true;
        KeymapControl leftPlain;
        leftPlain.type = KeymapControl::Type::Tap;
        leftPlain.key = QStringLiteral("LButton");
        leftPlain.x = 0.2;
        leftPlain.y = 0.8;
        // 另一个未标记的普通左键控件用于确认通用的“未捕获不处理鼠标键”规则。
        profile.controls = {look, leftFire, leftPlain};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        events.clear();
        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.size() == 2);
        events.clear();
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));

        CHECK(mapper.handleKey(true, Qt::Key_Alt, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        events.clear();
        CHECK(!mapper.handleMouseMove(QPointF(20, 20), frame));
        CHECK(mapper.isMouseFree());
        CHECK(mapper.handleKey(false, Qt::Key_Alt, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseFree() && !mapper.isMouseLocked());
        // 再次按 Alt：鼠标不在视角区，不进入捕获；随后点击左键不应被任何左键控件抢走。
        CHECK(!mapper.handleKey(true, Qt::Key_Alt, Qt::NoModifier, frame));
        CHECK(!mapper.isMouseLocked() && !mapper.isMouseFree());
        CHECK(!mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.isEmpty());
        CHECK(!mapper.handleKey(false, Qt::Key_Alt, Qt::NoModifier, frame));
        // 回到视角区重新捕获后，同一个左键才触发。
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        events.clear();
        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(!events.isEmpty());
    }

    // 视角盘滚轮：无 = 不处理；视角上/下 = 沿用单指视角触点并叠加鼠标偏移；放大/缩小 = 双指手势，鼠标偏移加到双指上。
    {
        const auto makeLook = [](LookWheelMode mode) {
            KeymapControl look;
            look.type = KeymapControl::Type::Look;
            look.x = 0.5;
            look.y = 0.5;
            look.radius = 0.25;
            look.sensitivity = 1.0;
            look.lookWheelMode = mode;
            return look;
        };
        const QPoint lookCenter(200, 100);
        const quint64 lookId = KeymapMapper::pointerIdForControl(0);
        const quint64 zoomId0 = KeymapMapper::pointerIdForLookWheelFinger(0, 0);
        const quint64 zoomId1 = KeymapMapper::pointerIdForLookWheelFinger(0, 1);
        CHECK(zoomId0 != zoomId1 && zoomId0 != lookId && zoomId1 != lookId);

        // 无：滚轮不驱动视角。
        {
            KeymapMapper mapper;
            KeymapProfile profile = enabledProfile();
            profile.controls = {makeLook(LookWheelMode::None)};
            mapper.setProfile(profile);
            QList<TouchEvent> events;
            QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                             [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                                 quint16 pressure) {
                                 events.append({action, id, pos, size, pressure});
                             });
            CHECK(mapper.handleMouseMove(QPointF(lookCenter), frame));
            events.clear();
            CHECK(!mapper.handleMouseWheel(0.0f, 1.0f, Qt::NoModifier, frame));
            CHECK(events.isEmpty());
        }

        // 视角上/下：仍是同一个单指视角触点。
        {
            KeymapMapper mapper;
            KeymapProfile profile = enabledProfile();
            profile.controls = {makeLook(LookWheelMode::LookUpDown)};
            mapper.setProfile(profile);
            QList<TouchEvent> events;
            QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                             [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                                 quint16 pressure) {
                                 events.append({action, id, pos, size, pressure});
                             });
            CHECK(mapper.handleMouseMove(QPointF(lookCenter), frame));
            CHECK(mapper.isMouseLocked());
            events.clear();
            // 半径 50 px，每格 22% = 11 px；滚轮向上为视角向上（触点向上移动）。
            CHECK(mapper.handleMouseWheel(0.0f, 1.0f, Qt::NoModifier, frame));
            pump(25);
            CHECK(events.size() == 1 && events.last().action == 2
                  && events.last().id == lookId && events.last().pos == QPoint(200, 89));
            // 随后鼠标向右移动，偏移叠加到同一触点，不产生新的触点。
            CHECK(mapper.handleLockedMouseMove(QPointF(5, 0), frame));
            pump(25);
            CHECK(events.size() == 2 && events.last().action == 2
                  && events.last().id == lookId && events.last().pos == QPoint(205, 89));
            CHECK(mapper.handleMouseWheel(0.0f, -1.0f, Qt::NoModifier, frame));
            pump(25);
            CHECK(events.size() == 3 && events.last().action == 2
                  && events.last().id == lookId && events.last().pos == QPoint(205, 100));
            for (const TouchEvent& event : events)
            {
                CHECK(event.id == lookId);
            }
        }

        // 放大/缩小：滚轮双指手势，缩放期间不保留单独的视角触点，鼠标偏移转移到两个缩放触点上。
        {
            KeymapMapper mapper;
            KeymapProfile profile = enabledProfile();
            profile.controls = {makeLook(LookWheelMode::Zoom)};
            mapper.setProfile(profile);
            QList<TouchEvent> events;
            QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                             [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                                 quint16 pressure) {
                                 events.append({action, id, pos, size, pressure});
                             });
            CHECK(mapper.handleMouseMove(QPointF(lookCenter), frame));
            CHECK(mapper.isMouseLocked());
            events.clear();
            // 滚轮向上 = 放大（双指张开）：先抬起视角单指，再从中心附近双指落下。
            CHECK(mapper.handleMouseWheel(0.0f, 1.0f, Qt::NoModifier, frame));
            CHECK(events.size() == 3);
            CHECK(events[0].action == 1 && events[0].id == lookId && events[0].pos == lookCenter);
            CHECK(events[1].action == 0 && events[1].id == zoomId0 && events[1].pos == QPoint(191, 100));
            CHECK(events[2].action == 0 && events[2].id == zoomId1 && events[2].pos == QPoint(209, 100));
            // 缩放期间移动鼠标：偏移加到两个缩放触点，而不是新增第三个视角触点。
            events.clear();
            CHECK(mapper.handleLockedMouseMove(QPointF(10, -5), frame));
            CHECK(events.size() == 2);
            CHECK(events[0].action == 2 && events[0].id == zoomId0
                  && qAbs(events[0].pos.x() - 201) <= 1 && events[0].pos.y() == 95);
            CHECK(events[1].action == 2 && events[1].id == zoomId1
                  && qAbs(events[1].pos.x() - 219) <= 1 && events[1].pos.y() == 95);
            for (const TouchEvent& event : events)
            {
                CHECK(event.id != lookId);
            }
            pump(80);
            // 双指沿水平方向继续张开。
            CHECK(!events.isEmpty() && events.last().id == zoomId1
                  && events.last().pos.x() > 219);
            pump(150);
            // 放大结束：双指抬起并恢复视角单指，位置带上鼠标偏移，且使用新的 pointer id。
            CHECK(events.last().action == 0 && events.last().id != lookId
                  && events.last().pos == QPoint(210, 95));
            const quint64 restoredLookId = events.last().id;
            bool zoom0Up = false, zoom1Up = false, lookRestored = false;
            for (const TouchEvent& event : events)
            {
                if (event.action == 1 && event.id == zoomId0 && event.pos == QPoint(179, 95))
                {
                    zoom0Up = true;
                }
                if (event.action == 1 && event.id == zoomId1 && event.pos == QPoint(241, 95))
                {
                    zoom1Up = true;
                }
                if (event.action == 0 && event.id == restoredLookId && event.pos == QPoint(210, 95))
                {
                    lookRestored = true;
                }
            }
            CHECK(zoom0Up && zoom1Up && lookRestored);
            // 滚轮向下 = 缩小（双指捏合）：从较远位置落下，向中间合拢。
            events.clear();
            CHECK(mapper.handleMouseWheel(0.0f, -1.0f, Qt::NoModifier, frame));
            CHECK(events.size() == 3);
            CHECK(events[0].action == 1 && events[0].id == restoredLookId);
            CHECK(events[1].action == 0 && events[1].id == zoomId0 && events[1].pos == QPoint(179, 95));
            CHECK(events[2].action == 0 && events[2].id == zoomId1 && events[2].pos == QPoint(241, 95));
            pump(250);
            CHECK(events.last().action == 0 && events.last().id != lookId
                  && events.last().id != restoredLookId && events.last().pos == QPoint(210, 95));
        }
    }

    // 快速拉动视角：大位移分帧向前推进，触点不越过区域、不在同一帧内反复抬落，也不向后跳回；空闲后仍能继续响应。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.25; // 400x200 -> 中心 (200,100)，半径 50，回中阈值 37.5
        look.sensitivity = 1.0;
        profile.controls = {look};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QList<qint64> eventTimes;
        QElapsedTimer eventClock;
        eventClock.start();
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                             eventTimes.append(eventClock.nsecsElapsed());
                         });
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        events.clear();
        eventTimes.clear();
        // 连续高速输入：鼠标事件只累积位移，由 16ms 定时器按帧推进，最多每帧回中一次。
        for (int i = 0; i < 60; ++i)
        {
            CHECK(mapper.handleLockedMouseMove(QPointF(30, 0), frame));
            pump(4);
        }
        pump(120);
        int upCount = 0;
        bool down = true;
        int lastX = 200;
        quint64 activeId = KeymapMapper::pointerIdForControl(0);
        quint64 lastDownId = activeId;
        for (const TouchEvent& event : events)
        {
            CHECK(event.pos.y() == 100);
            CHECK(event.pos.x() >= 200 && event.pos.x() <= 250);
            if (event.action == 0)
            {
                // 每次重新落笔必须换新的 pointer id，避免游戏把中心落笔当成同手指从边界跳回。
                CHECK(event.id != lastDownId);
                lastDownId = event.id;
                activeId = event.id;
                down = true;
                lastX = event.pos.x();
            }
            else
            {
                CHECK(event.id == activeId);
            }
            if (event.action == 2)
            {
                CHECK(down && event.pos.x() >= lastX);
                lastX = event.pos.x();
            }
            else if (event.action == 1)
            {
                CHECK(down);
                ++upCount;
                down = false;
            }
        }
        // 高速持续输入被拆成多段连续向前的拖拽。
        CHECK(upCount >= 3);
        // 回中落笔后的位移必须等到下一帧再发送；同一帧内 DOWN→MOVE 会看不到位移。
        for (int i = 0; i + 1 < events.size(); ++i)
        {
            if (events.at(i).action == 0)
            {
                CHECK(events.at(i + 1).action == 2);
                CHECK(eventTimes.at(i + 1) - eventTimes.at(i) >= 5'000'000);
            }
        }
        const int settledCount = events.size();
        pump(60);
        CHECK(events.size() == settledCount);
        // 空闲后下一次普通移动仍能继续响应。
        CHECK(mapper.handleLockedMouseMove(QPointF(5, 0), frame));
        pump(60);
        CHECK(events.size() > settledCount && events.last().action == 2
              && events.last().id == activeId && events.last().pos.x() > 200
              && events.last().pos.x() <= 250);
        mapper.releaseAll();
    }

    // 按键的私有“解除鼠标锁定”属性：点击进入解除锁定状态并正常执行控件自身的点按，再次点击不会切换恢复。
    {
        KeymapMapper mapper;
        KeymapProfile profile = enabledProfile();
        KeymapControl look;
        look.type = KeymapControl::Type::Look;
        look.x = 0.5;
        look.y = 0.5;
        look.radius = 0.25;
        KeymapControl keyUnlock;
        keyUnlock.type = KeymapControl::Type::Tap;
        keyUnlock.key = QStringLiteral("Q");
        keyUnlock.x = 0.8;
        keyUnlock.y = 0.2;
        keyUnlock.unlockMouse = true;
        KeymapControl mouseUnlock;
        mouseUnlock.type = KeymapControl::Type::Tap;
        mouseUnlock.key = QStringLiteral("LButton");
        mouseUnlock.x = 0.2;
        mouseUnlock.y = 0.8;
        mouseUnlock.fireKey = true;
        mouseUnlock.unlockMouse = true;
        profile.controls = {look, keyUnlock, mouseUnlock};
        mapper.setProfile(profile);
        QList<TouchEvent> events;
        QObject::connect(&mapper, &KeymapMapper::touch, &mapper,
                         [&](quint8 action, quint64 id, const QPoint& pos, const QSize& size,
                             quint16 pressure) {
                             events.append({action, id, pos, size, pressure});
                         });
        const quint64 lookId = KeymapMapper::pointerIdForControl(0);
        const quint64 keyTapId = KeymapMapper::pointerIdForControl(1);
        const quint64 mouseTapId = KeymapMapper::pointerIdForControl(2);
        // 没有锁定时，带解锁属性的控件仍照常执行自己的点按。
        CHECK(mapper.handleKey(true, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 1 && events.last().action == 0 && events.last().id == keyTapId
              && events.last().pos == QPoint(320, 40));
        CHECK(mapper.handleKey(false, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events.last().action == 1 && events.last().id == keyTapId);
        events.clear();

        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        events.clear();
        // 锁定状态下按 Q：抬起视角触点的同时，Q 自己的点按照常落下。
        CHECK(mapper.handleKey(true, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(events.size() == 2);
        CHECK(events[0].action == 1 && events[0].id == lookId && events[0].pos == QPoint(200, 100));
        CHECK(events[1].action == 0 && events[1].id == keyTapId && events[1].pos == QPoint(320, 40));
        CHECK(mapper.handleKey(false, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 3 && events.last().action == 1 && events.last().id == keyTapId);
        // 解除状态下再按一次 Q：不恢复锁定，仍执行点按。
        events.clear();
        CHECK(mapper.handleKey(true, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(events.size() == 1 && events.last().action == 0 && events.last().id == keyTapId
              && events.last().pos == QPoint(320, 40));
        CHECK(mapper.handleKey(false, Qt::Key_Q, Qt::NoModifier, frame));
        CHECK(events.size() == 2 && events.last().action == 1 && events.last().id == keyTapId);

        // 移出视角区域后解除状态结束，重新进入视角区域恢复捕获；此过程不依赖切换。
        events.clear();
        CHECK(!mapper.handleMouseMove(QPointF(20, 20), frame));
        CHECK(!mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        CHECK(events.size() == 1 && events.last().action == 0 && events.last().id == lookId);

        // 鼠标左键同时标记为开火键和解锁属性：锁定状态下点击既释放光标，也正常触发 LButton 点按。
        events.clear();
        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(events.size() == 2);
        CHECK(events[0].action == 1 && events[0].id == lookId && events[0].pos == QPoint(200, 100));
        CHECK(events[1].action == 0 && events[1].id == mouseTapId && events[1].pos == QPoint(80, 160));
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(events.size() == 3 && events.last().action == 1 && events.last().id == mouseTapId
              && events.last().pos == QPoint(80, 160));
        // 解除状态下再次点击左键：不恢复锁定，也不触发映射开火，作为普通光标点击透传。
        events.clear();
        CHECK(!mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(!mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(events.isEmpty());

        // 移出视角区域结束解除状态；回到区域重新捕获后，解锁控件再次点击仍同时解锁并开火。
        CHECK(!mapper.handleMouseMove(QPointF(20, 20), frame));
        CHECK(!mapper.isMouseFree() && !mapper.isMouseLocked());
        events.clear();
        CHECK(mapper.handleMouseMove(QPointF(200, 100), frame));
        CHECK(mapper.isMouseLocked());
        events.clear();
        CHECK(mapper.handleMouseButton(true, Qt::LeftButton, Qt::NoModifier, frame));
        CHECK(mapper.isMouseFree() && !mapper.isMouseLocked());
        CHECK(events.size() == 2 && events[0].id == lookId && events[1].id == mouseTapId);
        CHECK(mapper.handleMouseButton(false, Qt::LeftButton, Qt::NoModifier, frame));
        mapper.releaseAll();
    }

    return 0;
}
