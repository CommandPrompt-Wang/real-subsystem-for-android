// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef TASKCENTER_H
#define TASKCENTER_H

#include <QTimer>
#include <QWidget>

class ElaText;
class ElaTeachingTip;
class QVBoxLayout;

/**
 * 左下角的**任务中心**按钮。
 *
 * 有任务在跑时画一个旋转的点环（Windows 开机那种转圈），跑完画一个圆环；
 * 点一下弹出"状态中心"面板。
 *
 * 面板直接复用 ElaTeachingTip：卡片、投影、指向目标的尾巴、300ms 缩放淡入
 * 都是同一套，跟界面上其它气泡提示保持一致的观感；"点按钮切换 / 点外面关闭"
 * 也由它负责，省得自己再写一份容易出竞态的开关逻辑。
 */
class TaskCenter : public QWidget
{
    Q_OBJECT

public:
    explicit TaskCenter(QWidget* parent = nullptr);
    ~TaskCenter() override;

    /// 面板是否开着（测试用）。
    bool isPanelOpen() const;

public Q_SLOTS:
    void openPanel();
    void closePanel();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void syncWithTasks();
    /// 重建面板里的任务行。
    void rebuildRows();

    QTimer m_spin;
    int m_angle = 0;
    bool m_hovered = false;
    bool m_running = false;
    bool m_failed = false;

    ElaTeachingTip* m_tip{nullptr};
    QWidget* m_content{nullptr};
    QVBoxLayout* m_rowLayout{nullptr};
    ElaText* m_empty{nullptr};
    QWidget* m_clearButton{nullptr};
};

#endif // TASKCENTER_H
