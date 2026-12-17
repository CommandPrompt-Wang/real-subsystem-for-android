// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mirror/inputrouter.h"
#include <QCoreApplication>
#include <QDebug>

#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x; return 1; } } while (false)

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    using E = InputRouter::Event;
    for (int from = 0; from < 3; ++from) {
        for (int to = 0; to < 3; ++to) {
            InputRouter router;
            std::array<int, 3> targets{-1, -1, -1};
            targets[from] = to;
            router.setTargets(targets);
            QList<E> output;
            router.output = [&](E e) { output.append(e); };
            E e;
            e.size = {400, 300}; e.position = {100, 150}; e.id = 42;
            e.pressure = 16384; e.buttons = 1; e.actionButton = 1;
            router.route(from, e);
            e.action = 2; e.actionButton = 0;
            router.route(from, e);
            e.action = 1; e.buttons = 0; e.actionButton = 1; e.pressure = 0;
            router.route(from, e);
            CHECK(output.size() == 3);
            CHECK(output[0].target == to && output[0].action == 0);
            CHECK(output[1].action == 2 && output[2].action == 1);
            CHECK(output[0].position == QPoint(100, 150));
            CHECK(output[0].pressure == (to == InputRouter::Mouse && from != to ? 65535 : 16384) && !output[2].pressure);
            router.releaseAll();
            CHECK(output.size() == 3);
        }
    }
    InputRouter router;
    QList<E> output;
    router.output = [&](E e) { output.append(e); };
    E e;
    e.size = {400, 300}; e.pressure = 20000; e.actionButton = 1; e.buttons = 1;
    router.setTargets({2, 2, 2});
    router.route(0, e); router.route(1, e); router.route(2, e);
    CHECK(output.size() == 3);
    CHECK(output[0].id != output[1].id && output[1].id != output[2].id);
    router.setTargets({0, 0, 0});
    CHECK(output.size() == 6 && output.last().action == 1);
    output.clear();
    router.route(0, e);
    router.route(1, e);
    CHECK(output.size() == 1);
    E up = e; up.action = 1; up.buttons = 0; up.pressure = 0;
    router.route(0, up);
    E move = e; move.action = 2;
    router.route(1, move);
    CHECK(output.size() == 2); // A blocked pointer cannot start with MOVE.
    router.route(1, up);
    router.route(1, e);
    CHECK(output.size() == 3);
    router.releaseAll();
    CHECK(output.size() == 4 && !output.last().buttons);
    router.setTargets({-1, -1, -1});
    router.route(0, e);
    CHECK(output.size() == 4);
    router.setTargets({1, 1, 1});
    E hover = e; hover.action = 7; hover.buttons = 0; hover.pressure = 0;
    router.route(0, hover);
    CHECK(output.last().action == 9);
    router.route(0, hover);
    CHECK(output.last().action == 7);
    router.route(2, e);
    CHECK(output[output.size() - 2].action == 10 && output.last().action == 0);
    router.releaseAll();
    CHECK(output.last().action == 1);
    router.setTargets({2, 2, 2});
    output.clear();
    for (int id = 0; id < 11; ++id) { e.id = id; router.route(2, e); }
    CHECK(output.size() == 10);
    router.releaseAll();
    CHECK(output.size() == 20);
    router.setTargets({0, 1, 2});
    output.clear();
    e.id = quint64(-1); e.buttons = 2; e.actionButton = 2;
    router.route(0, e);
    router.releaseAll();
    CHECK(output.size() == 2 && output.last().actionButton == 2 && !output.last().buttons);
    return 0;
}
