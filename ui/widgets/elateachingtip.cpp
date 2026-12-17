// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "elateachingtip.h"

#include <QApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QScreen>
#include <QVBoxLayout>

#include "ElaText.h"
#include "ElaTheme.h"
#include "uistyle.h"

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

namespace
{
// WinUI 3 TeachingTip: OverlayCornerRadius = 8，边框 1px。
constexpr int kCardRadius = 8;
constexpr int kTail = 8;
constexpr int kTailHalfWidth = 8;

const QColor cardBackground()
{
    return ElaThemeColor(eTheme->getThemeMode(), PopupBase);
}

const QColor cardBorder()
{
    // WinUI 的 SurfaceStrokeColorDefaultBrush：亮色 6% 黑、暗色 9% 白，
    // 比 Ela 的 PopupBorder 轻，接近 WinUI 卡片描边。
    if (eTheme->getThemeMode() == ElaThemeType::Dark)
    {
        return QColor(255, 255, 255, 24);
    }
    return QColor(0, 0, 0, 15);
}

// ---- 高斯阴影（对应 WinUI 的 box-shadow）---------------------------------
// WinUI TeachingTip 的阴影：0 8px 16px rgba(0,0,0,0.14), 0 0 2px rgba(0,0,0,0.06)。
// QPainter 没有原生 box-shadow，这里把形状画成灰度遮罩，做三次盒式模糊
// （近似高斯），再按给定的颜色/透明度合成。

void boxBlurHorizontal(QImage& image, int radius)
{
    const int w = image.width();
    const int h = image.height();
    if (radius <= 0 || w <= 1 || h <= 1)
    {
        return;
    }
    QImage out(w, h, QImage::Format_Grayscale8);
    const int window = 2 * radius + 1;
    for (int y = 0; y < h; ++y)
    {
        const uchar* src = image.constScanLine(y);
        uchar* dst = out.scanLine(y);
        int sum = 0;
        for (int x = -radius; x <= radius; ++x)
        {
            sum += src[qBound(0, x, w - 1)];
        }
        for (int x = 0; x < w; ++x)
        {
            dst[x] = uchar(sum / window);
            sum -= src[qBound(0, x - radius, w - 1)];
            sum += src[qBound(0, x + radius + 1, w - 1)];
        }
    }
    image = out;
}

void boxBlurVertical(QImage& image, int radius)
{
    const int w = image.width();
    const int h = image.height();
    if (radius <= 0 || w <= 1 || h <= 1)
    {
        return;
    }
    QImage out(w, h, QImage::Format_Grayscale8);
    const int window = 2 * radius + 1;
    for (int x = 0; x < w; ++x)
    {
        int sum = 0;
        for (int y = -radius; y <= radius; ++y)
        {
            sum += image.constScanLine(qBound(0, y, h - 1))[x];
        }
        for (int y = 0; y < h; ++y)
        {
            out.scanLine(y)[x] = uchar(sum / window);
            sum -= image.constScanLine(qBound(0, y - radius, h - 1))[x];
            sum += image.constScanLine(qBound(0, y + radius + 1, h - 1))[x];
        }
    }
    image = out;
}

QImage makeShadowImage(const QPainterPath& shape, const QSize& size, qreal blurRadius, qreal alpha)
{
    QImage mask(size, QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter painter(&mask);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawPath(shape);
    }
    mask = mask.convertToFormat(QImage::Format_Grayscale8);

    const int radius = qMax(1, qRound(blurRadius / 2.0));
    for (int pass = 0; pass < 3; ++pass)
    {
        boxBlurHorizontal(mask, radius);
        boxBlurVertical(mask, radius);
    }

    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    for (int y = 0; y < size.height(); ++y)
    {
        const uchar* m = mask.constScanLine(y);
        auto* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < size.width(); ++x)
        {
            const int a = qBound(0, int(m[x] * alpha), 255);
            dst[x] = qRgba(0, 0, 0, a);
        }
    }
    return out;
}
} // namespace

/// 卡片本体：圆角矩形 + 指向目标的尾巴。
class TipCard : public QWidget
{
public:
    explicit TipCard(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

    void setBelow(bool below) { m_below = below; }
    void setTailWindowX(int x) { m_tailWindowX = x; }

    QRect cardRect() const
    {
        return m_below ? QRect(0, kTail, width(), height() - kTail)
                       : QRect(0, 0, width(), height() - kTail);
    }

    /// 卡片 + 尾巴合并后的形状（控件坐标），投影也用这个形状。
    QPainterPath shapePath() const
    {
        const QRect card = cardRect();
        const int minTailX = card.left() + kCardRadius + kTailHalfWidth + 2;
        const int maxTailX = card.right() - kCardRadius - kTailHalfWidth - 2;
        const int tailX = qBound(minTailX, m_tailWindowX - x(), qMax(minTailX, maxTailX));

        QPainterPath cardPath;
        cardPath.addRoundedRect(card, kCardRadius, kCardRadius);

        // 尾巴底边压进卡片 2px，用 united() 做并集：底边线会被真正抹掉。
        QPolygonF tail;
        if (m_below)
        {
            tail << QPointF(tailX - kTailHalfWidth, card.top() + 2)
                 << QPointF(tailX, card.top() - kTail)
                 << QPointF(tailX + kTailHalfWidth, card.top() + 2);
        }
        else
        {
            tail << QPointF(tailX - kTailHalfWidth, card.bottom() - 2)
                 << QPointF(tailX, card.bottom() + kTail)
                 << QPointF(tailX + kTailHalfWidth, card.bottom() - 2);
        }
        QPainterPath tailPath;
        tailPath.addPolygon(tail);
        return cardPath.united(tailPath);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        // 打开动画期间卡片只有几个像素，先画一个最小的圆角块，
        // 避免出现负高度矩形 / qBound 上下界反转。
        if (width() < 2 * (kCardRadius + kTailHalfWidth) + 4 || height() < kTail + 4)
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(cardBackground());
            painter.drawRoundedRect(rect().adjusted(0, 0, -1, -1), kCardRadius, kCardRadius);
            return;
        }

        painter.setPen(QPen(cardBorder(), 1));
        painter.setBrush(cardBackground());
        painter.drawPath(shapePath());
    }

private:
    bool m_below = true;
    int m_tailWindowX = 0;
};

ElaTeachingTip::ElaTeachingTip(QWidget* parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::StrongFocus);
    hide();

    m_card = new TipCard(this);

    m_title = new ElaText(m_card);
    m_title->setTextPixelSize(UiStyle::FontItemTitle);
    m_title->setWordWrap(false);

    m_subtitle = new ElaText(m_card);
    m_subtitle->setTextPixelSize(UiStyle::FontDescription);
    m_subtitle->setWordWrap(true);
    m_subtitle->setFixedWidth(250);

    auto* cardLayout = new QVBoxLayout(m_card);
    cardLayout->setSpacing(4);
    cardLayout->setContentsMargins(12, kTail + 8, 12, 12);
    cardLayout->addWidget(m_title);
    cardLayout->addWidget(m_subtitle);
    m_cardLayout = cardLayout;

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        m_card->update();
        update();
    });
}

void ElaTeachingTip::setTitle(const QString& title)
{
    m_title->setText(title);
}

void ElaTeachingTip::setSubtitle(const QString& subtitle)
{
    m_subtitle->setText(subtitle);
}

void ElaTeachingTip::setContentWidget(QWidget* content)
{
    if (!content || !m_cardLayout)
    {
        return;
    }
    m_subtitle->hide();
    m_cardLayout->removeWidget(m_subtitle);
    m_cardLayout->addWidget(content);
    content->show();
}

void ElaTeachingTip::positionCard()
{
    m_card->show();
    m_cardLayout->invalidate();
    m_card->setBelow(true);
    m_card->setTailWindowX(0);
    m_card->adjustSize();
    const QSize cardSize = m_card->sizeHint();

    const QRect targetGlobal(m_target->mapToGlobal(QPoint(0, 0)), m_target->size());
    QScreen* screen = m_target->screen();
    const QRect avail = screen ? screen->availableGeometry()
                               : QGuiApplication::primaryScreen()->availableGeometry();

    m_below = targetGlobal.bottom() + kTail + 8 + cardSize.height() + kShadowMargin <= avail.bottom();
    m_card->setBelow(m_below);

    int cardX = targetGlobal.center().x() - cardSize.width() / 2;
    cardX = qBound(avail.left() + 4, cardX, avail.right() - cardSize.width() - 4);

    const int cardY = m_below ? targetGlobal.bottom() + 8
                              : targetGlobal.top() - 8 - cardSize.height();

    const QSize windowSize(cardSize.width() + 2 * kShadowMargin,
                           cardSize.height() + 2 * kShadowMargin);
    const QPoint windowTopLeft(cardX - kShadowMargin,
                               (m_below ? cardY - kTail - kShadowMargin : cardY - kShadowMargin));
    const QRect finalRect(windowTopLeft, windowSize);

    const int tailWindowX = kShadowMargin + (targetGlobal.center().x() - cardX);
    m_card->setTailWindowX(tailWindowX);
    m_card->setGeometry(QRect(QPoint(kShadowMargin, kShadowMargin), cardSize));

    m_tailTip = QPoint(tailWindowX, m_below ? kShadowMargin : kShadowMargin + cardSize.height());

    setGeometry(finalRect);
}

void ElaTeachingTip::relayout()
{
    if (!isVisible() || m_animating)
    {
        return;
    }
    m_card->show();
    positionCard();
    m_shadowCache = QPixmap();
    rebuildShadow();
    update();
}

/// 目标控件上的点击过滤器：只负责 toggle。
/// 单独一个对象是为了和挂在 QApplication 上的“点外部关闭”过滤器区分开，
/// 否则同一个 eventFilter 会被调用两次，toggle 两次互相抵消。
class TargetClickFilter : public QObject
{
public:
    explicit TargetClickFilter(ElaTeachingTip* tip)
        : QObject(tip)
        , m_tip(tip)
    {
    }

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::KeyPress)
        {
            auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Space || key->key() == Qt::Key_Return ||
                key->key() == Qt::Key_Enter)
            {
                if (!key->isAutoRepeat()) m_tip->toggleTip();
                return true;
            }
        }
        if (event->type() == QEvent::MouseButtonPress ||
            event->type() == QEvent::MouseButtonDblClick)
        {
            if (static_cast<QMouseEvent*>(event)->button() != Qt::LeftButton)
            {
                return false;
            }
            m_tip->toggleTip();
            event->accept();
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease &&
            static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton)
        {
            event->accept();
            return true;
        }
        return false;
    }

private:
    ElaTeachingTip* m_tip = nullptr;
};

void ElaTeachingTip::attachTo(QWidget* target)
{
    if (!target || target == m_target)
    {
        return;
    }
    if (m_target && m_targetFilter)
    {
        m_target->removeEventFilter(m_targetFilter);
        m_targetFilter->deleteLater();
    }
    m_target = target;
    target->setFocusPolicy(Qt::StrongFocus);
    target->setProperty("teachingTipTarget", true);
    m_targetFilter = new TargetClickFilter(this);
    target->installEventFilter(m_targetFilter);
}

void ElaTeachingTip::toggleTip()
{
    if (isVisible())
    {
        hideTip();
    }
    else
    {
        showTip();
    }
}

bool ElaTeachingTip::eventFilter(QObject* watched, QEvent* event)
{
    // 这个过滤器只挂在 QApplication 上，负责“点外部 / Esc 关闭”。
    // 目标控件上的点击由 TargetClickFilter 负责 toggle。
    if (!isVisible())
    {
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() == QEvent::MouseButtonPress ||
        event->type() == QEvent::MouseButtonDblClick)
    {
        // QWindow 的原生分发阶段不负责关闭；等事件到达 QWidget 后再判断，
        // 避免同一次点击在原生窗口和按钮两层各改变一次可见性。
        auto* widget = qobject_cast<QWidget*>(watched);
        const QPoint global = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
        // 透明阴影窗口可能盖住锚点，点击不会到达目标控件的过滤器。
        if (widget == this && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton && m_target &&
            QRect(m_target->mapToGlobal(QPoint()), m_target->size()).contains(global))
        {
            toggleTip();
            event->accept();
            return true;
        }
        if (!widget || widget == m_target || (m_target && m_target->isAncestorOf(widget)))
        {
            return QWidget::eventFilter(watched, event);
        }
        if (!hitTest(global))
        {
            hideTip();
            if (widget == this)
            {
                event->accept();
                return true;
            }
        }
    }
    else if (event->type() == QEvent::KeyPress)
    {
        if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
        {
            hideTip();
            if (m_target)
            {
                m_target->window()->activateWindow();
                m_target->setFocus(Qt::BacktabFocusReason);
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

qreal ElaTeachingTip::progress() const
{
    return m_progress;
}

void ElaTeachingTip::setProgress(qreal progress)
{
    m_progress = progress;
    update();
}

void ElaTeachingTip::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    if (m_animating)
    {
        // WinUI 的打开动画：整块视觉（含文字、边框、阴影）一起从尾巴尖放大，
        // 所以动画期间播放一张快照，而不是缩放真实的子控件。
        if (!m_snapshot.isNull())
        {
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.setOpacity(qBound<qreal>(0.0, m_progress, 1.0));
            const qreal scale = 0.02 + 0.98 * m_progress;
            painter.translate(m_tailTip);
            painter.scale(scale, scale);
            painter.translate(-m_tailTip);
            painter.drawPixmap(QPoint(0, 0), m_snapshot);
        }
        return;
    }

    // 投影：WinUI 的 box-shadow
    //   0 8px 16px rgba(0,0,0,0.14), 0 0 2px rgba(0,0,0,0.06)
    // 预先渲染成 pixmap，避免每次重绘都做模糊。
    if (m_shadowCache.isNull() || m_shadowCache.size() != size())
    {
        rebuildShadow();
    }
    if (!m_shadowCache.isNull())
    {
        painter.drawPixmap(0, 0, m_shadowCache);
    }
}

void ElaTeachingTip::rebuildShadow()
{
    if (!m_card || m_card->width() <= 0 || m_card->height() <= 0 || width() <= 0 || height() <= 0)
    {
        m_shadowCache = QPixmap();
        return;
    }

    const QPainterPath shape = m_card->shapePath().translated(m_card->pos());
    QImage shadow(size(), QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::transparent);
    {
        QPainter painter(&shadow);
        painter.drawImage(QPoint(0, 8), makeShadowImage(shape, size(), 16.0, 0.14));
        painter.drawImage(QPoint(0, 0), makeShadowImage(shape, size(), 2.0, 0.06));
    }
    m_shadowCache = QPixmap::fromImage(shadow);
}

void ElaTeachingTip::showTip()
{
    if (!m_target || m_target->isHidden())
    {
        return;
    }

    if (m_growth)
    {
        m_growth->stop();
        m_growth->deleteLater();
        m_growth = nullptr;
    }
    m_animating = false;
    m_snapshot = QPixmap();
    positionCard();
#ifdef Q_OS_WIN
    {
        HWND hwnd = reinterpret_cast<HWND>(winId());
        const DWORD cornerPreference = 33; // DWMWA_WINDOW_CORNER_PREFERENCE
        const DWORD borderColor = 34;      // DWMWA_BORDER_COLOR
        DWORD corner = 1;                  // DWMWCP_DONOTROUND
        DwmSetWindowAttribute(hwnd, cornerPreference, &corner, sizeof(corner));
        COLORREF none = 0xFFFFFFFE;        // DWMWA_COLOR_NONE
        DwmSetWindowAttribute(hwnd, borderColor, &none, sizeof(none));
    }
#endif

    m_shadowCache = QPixmap();
    rebuildShadow();
    m_snapshot = grab();

    // 动画期间只画快照；真实卡片先藏起来，结束后再显示。
    m_card->hide();
    m_animating = true;
    m_progress = 0.0;
    show();
    update();

    auto* growth = new QPropertyAnimation(this, "progress", this);
    m_growth = growth;
    growth->setDuration(300);
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(0.1, 0.9), QPointF(0.2, 1.0), QPointF(1.0, 1.0));
    growth->setEasingCurve(curve);
    growth->setStartValue(0.0);
    growth->setEndValue(1.0);
    connect(growth, &QPropertyAnimation::finished, this, [this, growth]() {
        if (m_growth != growth || !isVisible())
        {
            return;
        }
        m_growth = nullptr;
        m_animating = false;
        m_snapshot = QPixmap();
        m_card->show();
        QWidget* focus = this;
        const auto children = m_card->findChildren<QWidget*>();
        for (QWidget* child : children)
        {
            if (child->isVisible() && child->isEnabled() &&
                (child->focusPolicy() & Qt::TabFocus))
            {
                focus = child;
                break;
            }
        }
        activateWindow();
        focus->setFocus(Qt::TabFocusReason);
        update();
    });
    growth->start(QAbstractAnimation::DeleteWhenStopped);

    QApplication::instance()->installEventFilter(this);
    raise();
    emit visibilityChanged(true);
}

bool ElaTeachingTip::hitTest(const QPoint& globalPos) const
{
    if (!isVisible())
    {
        return false;
    }
    // 阴影只是装饰，不属于内容命中区；卡片和尾巴使用实际绘制形状。
    if (m_card->shapePath().contains(m_card->mapFromGlobal(globalPos)))
    {
        return true;
    }
    if (m_target && !m_target->isHidden())
    {
        const QRect targetRect(m_target->mapToGlobal(QPoint(0, 0)), m_target->size());
        if (targetRect.contains(globalPos))
        {
            return true;
        }
    }
    return false;
}

void ElaTeachingTip::hideTip()
{
    if (m_growth)
    {
        m_growth->stop();
        m_growth->deleteLater();
        m_growth = nullptr;
    }
    m_animating = false;
    m_snapshot = QPixmap();
    QApplication::instance()->removeEventFilter(this);
    hide();
    emit visibilityChanged(false);
}
