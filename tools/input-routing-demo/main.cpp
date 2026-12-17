// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "ElaApplication.h"
#include "ElaPushButton.h"
#include "ElaText.h"
#include "ElaWidget.h"
#include "ui/uistyle.h"
#include "ui/widgets/elateachingtip.h"
#include <QApplication>
#include <QEventLoop>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QTimer>
#include <QVBoxLayout>
#include <array>

#include "ui/widgets/inputroutingwidget.h"
using RoutingCanvas = InputRoutingUi::InputRoutingWidget;

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    eApp->init();
    const bool audio = app.arguments().contains("--audio");
    ElaWidget window;
    window.setWindowTitle(audio ? QStringLiteral("音频接线器 · 独立 Demo") : QStringLiteral("输入接线器 · 独立 Demo"));
    window.resize(860, 570);
    auto* layout = new QVBoxLayout(&window);
    layout->setContentsMargins(UiStyle::PageMargin, window.getAppBarHeight() + UiStyle::PageMargin,
                              UiStyle::PageMargin, UiStyle::PageMargin);
    layout->setSpacing(UiStyle::CardSpacing);
    auto* title = new ElaText(audio ? QStringLiteral("音频接线器") : QStringLiteral("输入接线器"), &window);
    title->setTextPixelSize(UiStyle::FontPageTitle);
    layout->addWidget(title);
    auto* caption = new ElaText(audio ? QStringLiteral("允许一对多和多对一。再次连接同一对端口可断开。")
        : QStringLiteral("每个输入最多连接一个输出，多个输入可连接同一输出。接新线会替换旧线。"), &window);
    caption->setTextPixelSize(UiStyle::FontDescription);
    layout->addWidget(caption);
    auto* canvas = new RoutingCanvas(&window, audio ? RoutingCanvas::Policy::MultiTarget : RoutingCanvas::Policy::SingleTarget);
    if (audio) {
        canvas->leftTitle = QStringLiteral("Android 来源"); canvas->rightTitle = QStringLiteral("播放去向");
        canvas->sourceNames = QStringList{"主屏幕", "虚拟屏", "耳机"};
        canvas->destinationNames = QStringList{"安卓设备", "本机"};
        canvas->sourceInfo[2] = QStringLiteral("仅限主屏幕。系统使用耳机时，主屏声音按此行路由；其余情况按主屏幕行路由。");
        canvas->describe = [](int from, int) {
            return QStringLiteral("音频路由交互示例。")
                + (from == 1 ? QStringLiteral("\n虚拟屏按应用 UID 采集，同 UID 的窗口共享音源。") : QString());
        };
        canvas->isWarning = [](int, int) { return false; };
        canvas->setMasks({1, 2, 1});
    }
    layout->addWidget(canvas, 1);
    auto* legend = new ElaText(audio ? QStringLiteral("蓝色实线 · 音频路由（悬停或轻点连线查看详情）")
        : QStringLiteral("蓝色实线 · 同类型     黄色虚线 · 能力缺失（悬停或轻点连线查看详情）"), &window);
    legend->setTextPixelSize(UiStyle::FontDescription);
    layout->addWidget(legend);
    auto* buttons = new QHBoxLayout;
    auto* note = new ElaText(QStringLiteral("右键连线可删除。仅演示交互，不转发输入。"), &window);
    note->setTextPixelSize(UiStyle::FontDescription);
    buttons->addWidget(note, 1);
    auto* clear = new ElaPushButton(QStringLiteral("清空"), &window);
    auto* reset = new ElaPushButton(QStringLiteral("恢复默认"), &window);
    buttons->addWidget(clear);
    buttons->addWidget(reset);
    layout->addLayout(buttons);
    QObject::connect(clear, &ElaPushButton::clicked, canvas, &RoutingCanvas::clear);
    QObject::connect(reset, &ElaPushButton::clicked, canvas, [canvas, audio] {
        if (audio) canvas->setMasks({1, 2, 1}); else canvas->reset();
    });
    window.show();
    if (app.arguments().contains("--self-check")) {
        app.processEvents();
        const auto click = [&](int index) {
            const QPointF point = canvas->port(index);
            QMouseEvent down(QEvent::MouseButtonPress, point, canvas->mapToGlobal(point.toPoint()),
                             Qt::LeftButton, Qt::LeftButton, {});
            QApplication::sendEvent(canvas, &down);
            QMouseEvent up(QEvent::MouseButtonRelease, point, canvas->mapToGlobal(point.toPoint()),
                           Qt::LeftButton, Qt::NoButton, {});
            QApplication::sendEvent(canvas, &up);
        };
        if (audio) {
            if (canvas->port(3).y() != (canvas->port(0).y() + canvas->port(1).y()) / 2
                || canvas->port(4).y() != (canvas->port(1).y() + canvas->port(2).y()) / 2) return 14;
            click(0); click(4);
            if (canvas->masks()[0] != 3 || canvas->count() != 4) return 10;
            click(0); click(3);
            if (canvas->masks()[0] != 2) return 11;
            click(0); click(5); // The third destination is absent and must not respond.
            if (canvas->masks()[0] != 2 || canvas->connected(0, 2)) return 13;
            canvas->setMasks({1, 2, 1});
            if (app.arguments().contains("--snapshot")) window.grab().save("audio-routing-demo.png");
            return canvas->masks() == std::array<int, 3>{1, 2, 1} ? 0 : 12;
        }
        click(0); click(4);
        if (canvas->count() != 3 || canvas->connected(0, 0)
            || !canvas->connected(0, 1) || !canvas->connected(1, 1)) return 1;
        click(0); click(5);
        if (canvas->count() != 3 || canvas->connected(0, 1)
            || !canvas->connected(0, 2) || !canvas->connected(2, 2)) return 1;
        click(5); click(0);
        if (canvas->count() != 2 || canvas->connected(0, 2)) return 2;
        click(0); click(5);
        const QPointF hover = (canvas->port(0) + canvas->port(5)) / 2;
        QMouseEvent move(QEvent::MouseMove, hover, canvas->mapToGlobal(hover.toPoint()),
                         Qt::NoButton, Qt::NoButton, {});
        QApplication::sendEvent(canvas, &move);
        QEventLoop wait;
        QTimer::singleShot(750, &wait, &QEventLoop::quit);
        wait.exec();
        if (!canvas->findChild<ElaTeachingTip*>()->isVisible()) return 5;
        QMouseEvent tapDown(QEvent::MouseButtonPress, hover, canvas->mapToGlobal(hover.toPoint()),
                            Qt::LeftButton, Qt::LeftButton, {});
        QApplication::sendEvent(canvas, &tapDown);
        QMouseEvent tapUp(QEvent::MouseButtonRelease, hover, canvas->mapToGlobal(hover.toPoint()),
                          Qt::LeftButton, Qt::NoButton, {});
        QApplication::sendEvent(canvas, &tapUp);
        if (!canvas->findChild<ElaTeachingTip*>()->isVisible() || canvas->count() != 3) return 7;
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(canvas, &leave);
        if (!canvas->findChild<ElaTeachingTip*>()->isVisible()) return 8;
        if (app.arguments().contains("--snapshot"))
            window.grab().save("input-routing-demo.png");
        click(2);
        const QPointF target = canvas->port(4);
        QMouseEvent drag(QEvent::MouseMove, target, canvas->mapToGlobal(target.toPoint()),
                         Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent(canvas, &drag);
        QMouseEvent release(QEvent::MouseButtonRelease, target, canvas->mapToGlobal(target.toPoint()),
                            Qt::LeftButton, Qt::NoButton, {});
        QApplication::sendEvent(canvas, &release);
        if (canvas->count() != 3 || !canvas->connected(2, 1)
            || canvas->connected(2, 2) || !canvas->connected(1, 1)) return 6;
        canvas->clear();
        if (canvas->count()) return 3;
        canvas->reset();
        if (canvas->count() != 3) return 4;
        RoutingCanvas multi(nullptr, RoutingCanvas::Policy::MultiTarget);
        for (int index : {0, 4, 0, 5}) {
            const auto point = multi.port(index);
            QMouseEvent down(QEvent::MouseButtonPress, point, multi.mapToGlobal(point.toPoint()),
                             Qt::LeftButton, Qt::LeftButton, {});
            QApplication::sendEvent(&multi, &down);
            QMouseEvent up(QEvent::MouseButtonRelease, point, multi.mapToGlobal(point.toPoint()),
                           Qt::LeftButton, Qt::NoButton, {});
            QApplication::sendEvent(&multi, &up);
        }
        return multi.count() == 5 && multi.connected(0, 0) && multi.connected(0, 1) && multi.connected(0, 2) ? 0 : 9;
    }
    return app.exec();
}
