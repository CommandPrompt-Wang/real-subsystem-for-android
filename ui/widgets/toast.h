// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef TOAST_H
#define TOAST_H

#include <QString>
#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>

/**
 * 右下角浮出的提示条（自绘，不装子控件）。
 *
 * ## 为什么不用 ElaMessageBar
 *
 * 主要就一条：**右边缘和卡片对不齐。** `_messageBarHorizontalMargin` 写死 20 逻辑像素，
 * 而卡片是 24（实测右距窗 35 vs 42 物理像素）。
 *
 * 另一条是**不换行**：它是单行、宽度硬顶 500 逻辑像素，超出既不换行也不加省略号。
 * adb 的报错常常三行那么长，用它会被切掉。
 *
 * （早先还怀疑它"底部被裁"，后来查明是我量错了 —— 它 setFixedHeight(60)，底边落在
 *  窗高-20，并没出界。当时拿 UIA 报的 210 物理像素高去算，而控件实际只有 60 逻辑
 *  像素高，等于用了个假矩形。Ela 在这点上是对的。另外它 BottomRight 本来就是横向从
 *  右边滑入、位置也是预先算的 —— 这两点和本组件现在的行为一致。）
 *
 * ## 尺寸在弹出前算好，所以不需要"边动画边测"
 *
 * 宽度默认是 kWidth，窗口过窄时收缩到窗口内（投屏窗口最窄只有 320）；高度由标题/正文
 * 的行数按这个宽度算出来（见 measureHeight），全程不依赖控件尺寸反馈。因此可以直接算出
 * 最终位置并摆上去，滑入动画只负责从窗口右缘外横向划入 + 淡入 —— 不用测量、也没有"到位就停"。
 *
 * ## 位置基准取的是**可见窗口**的尺寸
 *
 * 用 `win->width()/height()`，而不是某个容器控件的 —— 免得把基准取错层级。
 *
 * ## 配色
 *
 * 马卡龙四色（红/黄/绿/蓝）见 toast.cpp 的 paletteFor()，每档底色/色条/标题三色同源。
 */
class Toast : public QWidget
{
    Q_OBJECT

public:
    enum Kind
    {
        Success,
        Warning,
        Error,
        Info,
    };

    /// 从给点控件所在窗口的右下角浮出一条提示。
    ///
    /// anchor 传窗口内的任意控件即可，内部自己往上找顶层窗口
    /// （比要求调用方传窗口方便，也不必关心嵌了几层）。
    ///
    /// displayMs 毫秒后自动淡出自毁，调用方不需要持有。同一窗口内多条提示会**堆叠**：
    /// 新的出现在已有提示上方（越新越靠上，最旧的贴着右下角），旧的到时自己淡出，
    /// 下面的提示再滑回右下角，不再互相顶掉。
    static void show(QWidget* anchor, Kind kind, const QString& title, const QString& text,
                     int displayMs = 3000);

    /// 堆叠重排用：平滑移到新位置（新提示入栈时不动，旧的退出后其余补位）。
    void animateTo(const QPoint& rest, int durationMs);

    /// 宿主窗口宽度变化时同步收缩/恢复宽度（旋转后窗口宽高互换）。
    void fitWindowWidth(int windowWidth);

Q_SIGNALS:
    /// 开始淡出时发一次：堆叠管理器据此把它从栈里摘掉并让其余提示补位。
    void dismissed(Toast* toast);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    Toast(QWidget* parent, Kind kind, QString title, QString text, int displayMs, int width);

    /// 测好尺寸、摆到终点，然后 show + 滑入。
    ///
    /// **不在构造函数里做这些**，是为了让构造函数只负责"把自己配好"——
    /// 一个还没摆好位置的窗口一旦被 show 出来，会先在错误的地方闪一下。
    /// 所以由静态 show() 在 `new Toast(...)` 返回之后调用本函数。
    /// （ElaMessageBar 是在构造函数末尾 show 的，能跑，但没这个结构干净。）
    void popUp(const QPoint& rest);

    /// 按内容算出高度（纯字体度量，不依赖任何控件尺寸反馈）。
    int measureHeight() const;

    /// 横向滑入 + 淡入（起点在窗口右边缘之外，纵向不动）。
    void slideIn(const QPoint& rest);

    /// 淡出后自毁。
    void slideOut();

    QString m_title;
    QString m_text;
    Kind m_kind{Info};
    int m_displayMs{3000};
    int m_width{400};
    QElapsedTimer m_lifetime;
    QTimer m_countdownTimer;
};

#endif // TOAST_H
