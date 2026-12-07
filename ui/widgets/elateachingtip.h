#ifndef ELATEACHINGTIP_H
#define ELATEACHINGTIP_H

#include <QPointer>
#include <QPoint>
#include <QPixmap>
#include <QWidget>

class ElaText;
class TipCard;

/// 轻量 TeachingTip：锚定到目标控件的无边框气泡。
///
/// 对齐 WinUI 3 的 TeachingTip 规格：
/// - 卡片：1px 描边（SurfaceStrokeColor）、OverlayCornerRadius 8px；
/// - 阴影：box-shadow 0 8px 16px rgba(0,0,0,0.14), 0 0 2px rgba(0,0,0,0.06)；
/// - 交互：点击目标切换显示（再点收回），点外部 / Esc 关闭；
/// - 打开动画：整块视觉（含文字）从尾巴尖放大 + 淡入，300ms，
///   cubic-bezier(0.1, 0.9, 0.2, 1.0)，与 WinUI 的 expand 动画一致。
class ElaTeachingTip : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress)

public:
    explicit ElaTeachingTip(QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setSubtitle(const QString& subtitle);

    /// 挂到目标控件上：点击切换显示，点外部关闭。
    void attachTo(QWidget* target);

    /// 切换：已显示就收回，否则弹出。
    void toggleTip();

    qreal progress() const;
    void setProgress(qreal progress);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void showTip();
    void hideTip();
    void rebuildShadow();

    TipCard* m_card{nullptr};
    ElaText* m_title{nullptr};
    ElaText* m_subtitle{nullptr};
    QPointer<QWidget> m_target;
    QPointer<QObject> m_targetFilter;
    bool m_below = true;

    QPixmap m_snapshot;
    QPixmap m_shadowCache;
    QPoint m_tailTip;
    bool m_animating = false;
    qreal m_progress = 1.0;

    // 窗口四周留给投影的透明边距。
    static constexpr int kShadowMargin = 32;
};

#endif // ELATEACHINGTIP_H
