// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QMap>
#include <QPoint>
#include <QSize>
#include <array>
#include <functional>

// Per-session input conversion. Output state is independent of physical input state.
class InputRouter
{
public:
    enum Kind { Mouse, Pen, Touch };
    struct Event {
        int target = Mouse;
        quint8 action = 0;
        quint64 id = 0;
        QPoint position;
        QSize size;
        quint16 pressure = 0;
        quint8 tool = 2;
        qint16 xTilt = 0, yTilt = 0;
        qint32 actionButton = 0, buttons = 0;
    };
    std::function<void(const Event&)> output;
    void setTargets(std::array<int, 3> targets)
    {
        if (targets == m_targets) return;
        releaseAll();
        m_targets = targets;
    }
    int target(int source) const { return m_targets[source]; }
    bool canScroll() const
    {
        return m_targets[Mouse] == Mouse && (m_active[Mouse].isEmpty() || m_active[Mouse].firstKey().first == Mouse);
    }
    void releaseAll()
    {
        const auto states = m_active;
        m_active = {};
        for (int target = 0; target < 3; ++target) {
            for (auto e : states[target]) {
                e.action = 1;
                e.pressure = 0;
                if (target == Mouse) {
                    int buttons = e.buttons;
                    for (int bit : {1, 2, 4, 8, 16}) {
                        if (!(buttons & bit)) continue;
                        buttons &= ~bit;
                        e.actionButton = bit;
                        e.buttons = buttons;
                        send(e);
                    }
                } else { e.buttons = 0; send(e); }
            }
        }
        if (m_hovering) {
            auto e = m_hover;
            m_hovering = false;
            e.action = 10;
            e.pressure = 0;
            e.buttons = 0;
            send(e);
        }
    }
    void route(int source, Event e)
    {
        const int target = m_targets[source];
        if (target < 0 || target > 2 || e.size.isEmpty()) return;
        const auto key = qMakePair(source, e.id);
        e.target = target;
        const bool hover = e.action == 7 || e.action == 9 || e.action == 10;
        if (source == Mouse && target != Mouse) {
            if ((e.action == 0 || e.action == 1) && e.actionButton != 1) return;
            if (e.action == 2 && !(e.buttons & 1)) return;
            e.buttons = 0;
            e.actionButton = 0;
        }
        if (source != target) {
            if (target == Mouse) {
                if (e.action == 10) return;
                if (hover) e.action = 7;
                e.actionButton = e.action == 0 || e.action == 1 ? 1 : 0;
                e.buttons = hover || e.action == 1 ? 0 : 1;
                e.id = quint64(-1);
                e.pressure = hover || e.action == 1 ? 0 : 65535;
            } else {
                e.buttons = 0;
                e.actionButton = 0;
                if (target == Pen) {
                    e.tool = 2;
                    e.xTilt = e.yTilt = 0;
                }
            }
        }
        if (target == Touch) {
            if (hover) return;
            // Native touch IDs remain intact. Converted mouse/pen get disjoint namespaces.
            e.id = source == Touch ? e.id : (quint64(source + 1) << 40);
        } else if (target == Mouse) {
            e.id = quint64(-1);
        }
        auto& active = m_active[target];
        if (hover) {
            e.pressure = 0;
            if (!active.isEmpty()) return;
            if (target == Mouse) { if (e.action == 7) send(e); return; }
            if (e.action == 10) {
                if (m_hovering && m_hoverKey == key) { send(e); m_hovering = false; }
                return;
            }
            if (m_hovering && m_hoverKey != key) {
                auto exit = m_hover;
                exit.action = 10;
                send(exit);
                m_hovering = false;
            }
            if (!m_hovering) {
                auto enter = e;
                enter.action = 9;
                send(enter);
            } else { e.action = 7; send(e); }
            m_hovering = true;
            m_hoverKey = key;
            m_hover = e;
            return;
        }
        if (e.action == 0) {
            if (target != Touch && !active.isEmpty() && !active.contains(key)) return;
            if (target == Touch && !active.contains(key) && active.size() >= 10) return;
            if (target == Pen && m_hovering) {
                auto exit = m_hover;
                exit.action = 10;
                send(exit);
                m_hovering = false;
            }
        } else if (!active.contains(key)) return;
        if (e.action == 1 && !(target == Mouse && e.buttons))
            active.remove(key);
        else active.insert(key, e);
        send(e);
    }
private:
    void send(const Event& event) { if (output) output(event); }
    std::array<int, 3> m_targets{0, 1, 2};
    using Key = QPair<int, quint64>;
    std::array<QMap<Key, Event>, 3> m_active;
    bool m_hovering = false;
    Key m_hoverKey;
    Event m_hover;
};
