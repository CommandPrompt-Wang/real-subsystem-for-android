// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "taskbus.h"

#include <algorithm>

TaskBus* TaskBus::instance()
{
    static TaskBus bus;
    return &bus;
}

TaskBus::TaskBus(QObject* parent)
    : QObject(parent)
{
}

int TaskBus::indexOf(const QString& id) const
{
    for (int i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks.at(i).id == id)
        {
            return i;
        }
    }
    return -1;
}

void TaskBus::start(const QString& id, const QString& title, const QString& detail)
{
    if (id.isEmpty())
    {
        return;
    }
    const int index = indexOf(id);
    if (index >= 0)
    {
        Task& task = m_tasks[index];
        task.title = title;
        task.detail = detail;
        task.state = State::Running;
        task.started = QDateTime::currentDateTime();
    }
    else
    {
        Task task;
        task.id = id;
        task.title = title;
        task.detail = detail;
        task.state = State::Running;
        task.started = QDateTime::currentDateTime();
        m_tasks.append(task);
    }
    Q_EMIT changed();
}

void TaskBus::update(const QString& id, const QString& detail)
{
    const int index = indexOf(id);
    if (index < 0)
    {
        return;
    }
    if (m_tasks.at(index).detail == detail)
    {
        return;
    }
    m_tasks[index].detail = detail;
    Q_EMIT changed();
}

void TaskBus::finish(const QString& id, bool ok, const QString& detail)
{
    const int index = indexOf(id);
    if (index < 0)
    {
        return;
    }
    Task& task = m_tasks[index];
    if (task.state != State::Running && detail.isEmpty())
    {
        return;
    }
    task.state = ok ? State::Done : State::Failed;
    if (!detail.isEmpty())
    {
        task.detail = detail;
    }
    Q_EMIT changed();
}

void TaskBus::clearFinished()
{
    const auto before = m_tasks.size();
    m_tasks.erase(std::remove_if(m_tasks.begin(), m_tasks.end(),
                                 [](const Task& task) { return task.state != State::Running; }),
                  m_tasks.end());
    if (m_tasks.size() != before)
    {
        Q_EMIT changed();
    }
}

void TaskBus::dismiss(const QString& id)
{
    const int index = indexOf(id);
    if (index < 0)
    {
        return;
    }
    m_tasks.removeAt(index);
    Q_EMIT changed();
}

bool TaskBus::hasRunning() const
{
    return std::any_of(m_tasks.cbegin(), m_tasks.cend(),
                       [](const Task& task) { return task.state == State::Running; });
}

bool TaskBus::hasFailed() const
{
    return std::any_of(m_tasks.cbegin(), m_tasks.cend(),
                       [](const Task& task) { return task.state == State::Failed; });
}
