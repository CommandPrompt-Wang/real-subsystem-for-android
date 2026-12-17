// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef EXPANDABLEDEVICEROW_H
#define EXPANDABLEDEVICEROW_H

#include <QString>
#include <QWidget>

class ElaText;
class QHBoxLayout;
class QVariantAnimation;

/**
 * “选择设备”和“使用无线连接”共用的可展开条目。
 *
 * 收起：`标题 (后缀)`；展开：第一行标题，第二行详情，第三行右对齐的操作按钮。
 * 只负责外观、展开/收起、整行点击和左侧蓝条的“点→线 / 小幅重播”动画；
 * 按钮由子类通过 actionLayout() 追加，具体行为由子类发信号。
 *
 * 点击行内除按钮以外的任意位置：
 *   · 收起状态 → 展开并播放入场动画；
 *   · 展开状态 → 不收起，重播一次幅度较小的蓝条动画。
 */
class ExpandableDeviceRow : public QWidget
{
    Q_OBJECT

public:
    explicit ExpandableDeviceRow(QWidget* parent = nullptr);

    /// 更新三处文字。收起态显示 `title (suffix)`，展开态第一行只显示 title。
    void setTexts(const QString& title, const QString& suffix, const QString& detail);

    void setExpanded(bool expanded);
    bool isExpanded() const { return m_expanded; }

    /// 子类把自己的按钮加进这个已带 stretch 的水平布局（右对齐）。
    QHBoxLayout* actionLayout() const { return m_actionLayout; }

signals:
    void expandedChanged(bool expanded);

    /// 每次点击整行（按钮除外）都会发出，用于“选择设备”的选中。
    void rowClicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void handleHeaderClicked();
    void startIndicatorAnimation(qreal from, qreal to, int duration);
    void updateTitle();
    void applyDetailColor();

    QString m_titleText;
    QString m_suffixText;
    QString m_detailString;

    bool m_expanded{false};
    /// 展开时左侧蓝条从“点”长成整条竖线的进度（0→1）。
    qreal m_indicatorProgress{1.0};
    /// 是否仍在播放“首次展开”的入场效果；入场时背景同步淡入。
    bool m_introActive{false};
    QVariantAnimation* m_indicatorAnimation{nullptr};

    QWidget* m_header{nullptr};
    ElaText* m_title{nullptr};
    QWidget* m_detail{nullptr};
    ElaText* m_detailText{nullptr};
    QHBoxLayout* m_actionLayout{nullptr};
};

#endif // EXPANDABLEDEVICEROW_H
