// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef TASKBUS_H
#define TASKBUS_H

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>

/**
 * 任务中心的**数据源**：现在有哪些活儿在跑、跑完没有。
 *
 * 为什么要有这么一个总线：干活的地方很散（扫描应用列表在投屏页、导出图标在
 * AppIconLoader、挂手机磁盘在 FilesystemMount、挂模拟磁盘在 HomePage），
 * 而任务中心只有一个，必须有个共同的地方汇总。
 *
 * 这里只存"状态"，不存进度百分比 —— 现有这些活儿都拿不到可靠的进度，
 * 编一个百分比比不给还糟。
 */
class TaskBus : public QObject
{
    Q_OBJECT

public:
    enum class State
    {
        Running,
        Done,
        Failed,
    };

    struct Task
    {
        QString id;
        QString title;   ///< 一行说明（"正在扫描应用列表"）
        QString detail;  ///< 补充说明（"166 个" / 失败原因），可为空
        State state{State::Running};
        QDateTime started;
    };

    static TaskBus* instance();

    /// 开始一个任务。同 id 的旧条目会被就地覆盖（重试时不堆两条）。
    void start(const QString& id, const QString& title, const QString& detail = QString());
    void update(const QString& id, const QString& detail);
    /// 结束一个任务；`ok=false` 记为失败（图标会变红）。
    void finish(const QString& id, bool ok, const QString& detail = QString());

    /// 清掉所有已结束的条目（"清除已完成的条目"）。
    void clearFinished();
    /// 只丢掉某一条。
    void dismiss(const QString& id);

    QList<Task> tasks() const { return m_tasks; }
    bool hasRunning() const;
    bool hasFailed() const;
    /// 是否已经有任务（用来区分"从没干过活"和"干完了"）。
    bool isEmpty() const { return m_tasks.isEmpty(); }

Q_SIGNALS:
    void changed();

private:
    explicit TaskBus(QObject* parent = nullptr);

    int indexOf(const QString& id) const;

    QList<Task> m_tasks;
};

#endif // TASKBUS_H
