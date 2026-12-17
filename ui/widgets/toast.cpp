// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "toast.h"

#include <QColor>
#include <QEvent>
#include <QFontMetrics>
#include <QGraphicsOpacityEffect>
#include <QHash>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QTimer>

#include "ElaTheme.h"
#include "ElaWidgetToolsDef.h"

namespace {

/// 右 / 下边距。**必须和卡片的边距一致** —— 实测卡片右距窗 42 物理像素 = 24 逻辑，
/// 这是这个组件存在的主要理由（Ela 自己的提示条是 20）。
constexpr int kMargin = 24;

/// 默认宽度。窗口太窄时收缩到窗口内，宽度仍能在弹出前算好（见 measureHeight）。
constexpr int kWidth = 400;

constexpr int kPaddingTop = 14;
constexpr int kPaddingBottom = 14;
constexpr int kPaddingLeft = 20;
constexpr int kPaddingRight = 16;

/// 左侧色条宽，以及它到文字的间距。
constexpr int kAccentBarWidth = 4;
constexpr int kAccentGap = 12;

/// 标题与正文之间的间距。
constexpr int kTitleGap = 4;

constexpr int kTitlePixelSize = 15;
constexpr int kTextPixelSize = 14;

/// 圆角；与 Ela 的提示条一致。
constexpr int kRadius = 6;

/// 阴影外扩量。Ela 的 drawEffectShadow 按这个宽度往外画，所以窗口要留出对应的边距，
/// 否则阴影被自己的 rect 裁掉。
constexpr int kShadowWidth = 6;

/// 滑入 / 淡出时长（毫秒）。
/// 滑入位移是“控件宽 400 + 外扩 24”≈ 424 逻辑 px，比原来那 16px 的纵向位移长得多，
/// 所以时长也跟着放大 —— 220ms 走完 424px 会像"弹"进去而不是"浮"进去。
constexpr int kSlideInMs = 300;
constexpr int kFadeOutMs = 180;

/// 堆叠间距；旧提示退出后其余提示补位的动画时长。
constexpr int kStackGap = 12;
constexpr int kReflowMs = 200;


/// 给正文留的换行宽度。
///
/// 要扣掉阴影外扩：窗口尺寸是**视觉尺寸**（含阴影），内容区是它内缩 kShadowWidth 之后
/// 那块（见 paintEvent）。漏扣的话文字会比条本身宽，右边被切掉。
int textWidth(int toastWidth)
{
    return toastWidth - 2 * kShadowWidth - kPaddingLeft - kAccentBarWidth - kAccentGap
           - kPaddingRight;
}

QFont titleFont()
{
    QFont f;
    f.setPixelSize(kTitlePixelSize);
    f.setWeight(QFont::DemiBold);
    return f;
}

QFont textFont()
{
    QFont f;
    f.setPixelSize(kTextPixelSize);
    return f;
}

/// 正文颜色。偏深的中灰，在四种马卡龙底色上都有 ~10:1 的对比度。
const QColor kTextColor(0x3B, 0x3B, 0x3B);

/// 马卡龙配色，每档三个同源色、只有明度差，所以看起来是一套的：
///   bg    底色   —— 最浅，近乎奶粉色
///   bar   左侧色条 —— 该色系的马卡龙本体，柔和但看得出是独立色块
///   title 标题文字 —— 同色系压深，保证在浅底上读得清
///
/// 标题**不能**直接用色条那档颜色：色条的柔和度当文字用时对比度只有 1.8~2.4，
/// 正文根本读不清（WCAG AA 要 4.5）。所以标题取同色系的深色档，
/// 实测对比度 4.6~6.3。
struct Palette
{
    QColor bg;
    QColor bar;
    QColor title;
};

Palette paletteFor(Toast::Kind kind)
{
    switch (kind)
    {
    case Toast::Success: // 开心果绿
        return {QColor(0xE9, 0xF8, 0xEF), QColor(0x6B, 0xC4, 0x8F), QColor(0x2C, 0x7A, 0x50)};
    case Toast::Warning: // 柠檬奶油黄
        return {QColor(0xFF, 0xF7, 0xE0), QColor(0xE0, 0xB3, 0x3C), QColor(0x8A, 0x6D, 0x1B)};
    case Toast::Error: // 覆盆子粉红
        return {QColor(0xFD, 0xEB, 0xF0), QColor(0xE8, 0x7A, 0x97), QColor(0xA8, 0x1E, 0x42)};
    case Toast::Info:
        break;
    }
    return {QColor(0xEA, 0xF2, 0xFC), QColor(0x6B, 0xA8, 0xDF), QColor(0x2A, 0x5F, 0x8F)}; // 天空蓝
}

/// 同一窗口的提示栈，按"从旧到新"排列：front = 最旧 = 最下面（贴右下角）。
///
/// 用窗口指针做 key：提示都是窗口的子控件，窗口销毁时整条栈一起删掉。
QHash<QWidget*, QList<Toast*>>& toastStacks()
{
    static QHash<QWidget*, QList<Toast*>> stacks;
    return stacks;
}

/// 新提示的落点：放在现有堆叠的上方；栈空时就是右下角。
QPoint nextRestPosition(QWidget* window, const QSize& size)
{
    int y = window->height() - kMargin - size.height();
    const auto it = toastStacks().constFind(window);
    if (it != toastStacks().constEnd() && !it->isEmpty())
    {
        y = it->last()->y() - kStackGap - size.height();
    }
    return QPoint(window->width() - kMargin - size.width(), y);
}

void pushToast(QWidget* window, Toast* toast)
{
    auto it = toastStacks().find(window);
    if (it == toastStacks().end())
    {
        it = toastStacks().insert(window, {});
        QObject::connect(window, &QObject::destroyed, window, [](QObject* object) {
            toastStacks().remove(static_cast<QWidget*>(object));
        });
    }
    it->append(toast);
}

/// 摘掉一条并让其余提示贴着右下角重排（最旧的退出后，上面的滑下来补位）。
void removeToast(QWidget* window, Toast* toast)
{
    auto it = toastStacks().find(window);
    if (it == toastStacks().end() || !it->removeOne(toast))
    {
        return;
    }
    int bottom = window->height() - kMargin;
    for (Toast* item : *it)
    {
        const int y = bottom - item->height();
        item->animateTo(QPoint(window->width() - kMargin - item->width(), y), kReflowMs);
        bottom = y - kStackGap;
    }
}

void relayoutToasts(QWidget* window)
{
    auto it = toastStacks().find(window);
    if (it == toastStacks().end() || it->isEmpty())
    {
        return;
    }
    int bottom = window->height() - kMargin;
    for (Toast* item : *it)
    {
        item->fitWindowWidth(window->width());
        const int y = bottom - item->height();
        item->move(window->width() - kMargin - item->width(), y);
        bottom = y - kStackGap;
    }
}

} // namespace

Toast::Toast(QWidget* parent, Kind kind, QString title, QString text, int displayMs, int width)
    : QWidget(parent)
    , m_title(std::move(title))
    , m_text(std::move(text))
    , m_kind(kind)
    , m_displayMs(displayMs)
    , m_width(width)
{
    // 不拦截鼠标：提示条只是通知，挡住了下面的按钮反而添乱。
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    // 起个名字，方便从自动化工具/UIA 里认出来（也方便调试时在对象树里找）。
    setObjectName(QStringLiteral("Toast"));

    // 尺寸是**视觉尺寸**（含阴影外扩那一圈），内容区在 paintEvent 里再内缩。
    // 宽度在弹出前算好、高度由字体度量算出 —— 不需要"边动画边测量"。
    setFixedSize(m_width, measureHeight());
    if (parent)
    {
        parent->installEventFilter(this);
    }
}

void Toast::fitWindowWidth(int windowWidth)
{
    const int width = qMin(kWidth, qMax(160, windowWidth - 2 * kMargin));
    if (width == m_width)
    {
        return;
    }
    m_width = width;
    setFixedSize(m_width, measureHeight());
    update();
}

bool Toast::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Resize)
    {
        if (QWidget* win = qobject_cast<QWidget*>(watched))
        {
            auto it = toastStacks().find(win);
            if (it != toastStacks().end() && !it->isEmpty() && it->first() == this)
            {
                relayoutToasts(win);
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Toast::show(QWidget* anchor, Kind kind, const QString& title, const QString& text, int displayMs)
{
    if (!anchor)
    {
        return;
    }
    QWidget* win = anchor->window();
    if (!win)
    {
        return;
    }

    // 挂到窗口上，坐标就能直接用窗口坐标系。窄窗口（如竖屏投屏窗口）里收缩宽度，
    // 窗口旋转改变宽高后由 eventFilter 重新贴边，否则 400 宽的提示条会从左边裁出去。
    const int width = qMin(kWidth, qMax(160, win->width() - 2 * kMargin));
    auto* toast = new Toast(win, kind, title, text, displayMs, width);
    // 落点要先算：此时栈里还没有它，算出来的位置在现有堆叠的上方。
    const QPoint rest = nextRestPosition(win, toast->size());
    pushToast(win, toast);
    connect(toast, &Toast::dismissed, toast, [win](Toast* closed) {
        removeToast(win, closed);
    });
    // 构造函数已经把尺寸定好了，这里才摆位、显示、起动画。
    toast->popUp(rest);
}

void Toast::popUp(const QPoint& rest)
{
    // 定位基准用**可见窗口**的尺寸，这是 Ela 翻车的地方
    // （它用某个容器的高度，比可见窗口大，于是提示条有 40px 落在屏幕外）。
    QWidget* win = window();
    if (!win)
    {
        deleteLater();
        return;
    }

    // 消失计时**在这里就挂上**，不等动画。滑入只是装饰：只要它还兼着"什么时候
    // 该关"的职责，动画一旦不推进（窗口被最小化 / 藏着、界面线程被长任务占住、
    // 位置动画被补位的 animateTo 顶掉）提示条就会一直挂在屏幕上。
    QTimer::singleShot(kSlideInMs + m_displayMs, this, &Toast::slideOut);
    m_lifetime.start();
    m_countdownTimer.setInterval(33);
    connect(&m_countdownTimer, &QTimer::timeout, this, [this]() { update(); });
    m_countdownTimer.start();

    slideIn(rest);
}

int Toast::measureHeight() const
{
    const int wrapWidth = textWidth(m_width);

    int h = kPaddingTop + kPaddingBottom;

    const QFontMetrics titleMetrics(titleFont());
    // 标题也按宽度换行，超长标题不会横向溢出。
    h += titleMetrics
             .boundingRect(QRect(0, 0, wrapWidth, 10000), Qt::TextWordWrap, m_title)
             .height();

    if (!m_text.isEmpty())
    {
        const QFontMetrics textMetrics(textFont());
        h += kTitleGap
             + textMetrics
                   .boundingRect(QRect(0, 0, wrapWidth, 10000), Qt::TextWordWrap, m_text)
                   .height();
    }

    // 上下各留出阴影外扩的一圈 —— 窗口是视觉尺寸，内容区内缩后才是这块。
    return h + 2 * kShadowWidth;
}

void Toast::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    const Palette palette = paletteFor(m_kind);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);

    // 阴影外扩阴影宽度，所以内容区要往内缩。
    const QRectF content = QRectF(rect()).adjusted(kShadowWidth, kShadowWidth,
                                                  -kShadowWidth, -kShadowWidth);

    painter.setOpacity(1.0);
    eTheme->drawEffectShadow(&painter, rect(), kShadowWidth, kRadius);

    // 背景
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette.bg);
    painter.drawRoundedRect(content, kRadius, kRadius);

    // 边框：用色条那档颜色。原来的做法是跟随主题取灰（ElaMessageBar 就是灰边），
    // 但那是在浅灰底上；换成马卡龙底色后，灰边会显得跟底色不是一套。同色系的
    // 边框既能把提示条从页面底色里勾出来，又不破坏整体色调。
    QPen border(palette.bar);
    border.setWidthF(1.0);
    painter.setPen(border);
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(content.adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);

    // 左侧色条：两端圆角，上下各留 8px
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette.bar);
    const QRectF bar(content.left(), content.top() + 8.0, kAccentBarWidth,
                     content.height() - 16.0);
    painter.drawRoundedRect(bar, kAccentBarWidth / 2.0, kAccentBarWidth / 2.0);

    if (m_lifetime.isValid() && m_displayMs > 0)
    {
        const qreal remaining = qBound<qreal>(0.0,
            1.0 - qMax<qint64>(0, m_lifetime.elapsed() - kSlideInMs) / qreal(m_displayMs), 1.0);
        painter.drawRoundedRect(QRectF(content.left() + kRadius, content.bottom() - 3,
            (content.width() - 2 * kRadius) * remaining, 2), 1, 1);
    }

    // 文字
    const int x = qRound(content.left() + kPaddingLeft + kAccentBarWidth + kAccentGap);
    const int wrapWidth = textWidth(m_width);
    int y = qRound(content.top()) + kPaddingTop;

    const QFontMetrics titleMetrics(titleFont());
    const QRect titleRect(x, y, wrapWidth, 10000);
    const QRect titleBounds =
        titleMetrics.boundingRect(titleRect, Qt::TextWordWrap, m_title);
    painter.setPen(palette.title);
    painter.setFont(titleFont());
    painter.drawText(QRect(x, y, wrapWidth, titleBounds.height()),
                     Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, m_title);
    y += titleBounds.height();

    if (!m_text.isEmpty())
    {
        y += kTitleGap;
        const QFontMetrics textMetrics(textFont());
        const QRect textBounds =
            textMetrics.boundingRect(QRect(x, y, wrapWidth, 10000), Qt::TextWordWrap, m_text);
        painter.setPen(kTextColor);
        painter.setFont(textFont());
        painter.drawText(QRect(x, y, wrapWidth, textBounds.height()),
                         Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, m_text);
    }
}

void Toast::animateTo(const QPoint& rest, int durationMs)
{
    if (pos() == rest)
    {
        return;
    }
    auto* move = new QPropertyAnimation(this, "pos", this);
    move->setDuration(durationMs);
    move->setStartValue(pos());
    move->setEndValue(rest);
    move->setEasingCurve(QEasingCurve::OutCubic);
    move->start(QAbstractAnimation::DeleteWhenStopped);
}

void Toast::slideIn(const QPoint& rest)
{
    // 起点贴在**窗口右边缘之外**（不是终点下方）：整条先在可见区外，
    // 再横向滑到 rest。纵向全程不动 —— rest.y() 是预先算好的最终位置。
    const int fromX = rest.x() + width() + kMargin;
    move(fromX, rest.y());

    // 顺序不能反：show() 之后的第一次绘制要发生在起点，否则会闪一下终点位置。
    // 限定 QWidget:: —— 不然这个名字会被本类的静态 Toast::show() 遮蔽，
    // 编译器会去找那个需要 4 个参数的版本。
    QWidget::show();

    auto* opacity = new QGraphicsOpacityEffect(this);
    opacity->setOpacity(0.0);
    setGraphicsEffect(opacity);

    auto* slide = new QPropertyAnimation(this, "pos", this);
    slide->setDuration(kSlideInMs);
    slide->setStartValue(QPoint(fromX, rest.y()));
    slide->setEndValue(rest);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    slide->start(QAbstractAnimation::DeleteWhenStopped);

    auto* fade = new QPropertyAnimation(opacity, "opacity", this);
    fade->setDuration(kSlideInMs);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->setEasingCurve(QEasingCurve::OutCubic);
    fade->start(QAbstractAnimation::DeleteWhenStopped);
}

void Toast::slideOut()
{
    m_countdownTimer.stop();
    // 可能已经被安排过淡出，别重复处理。
    if (property("toastClosing").toBool())
    {
        return;
    }
    setProperty("toastClosing", true);
    // 先告诉堆叠管理器把它摘掉：其余提示要立刻开始补位。
    Q_EMIT dismissed(this);

    auto* opacity = qobject_cast<QGraphicsOpacityEffect*>(graphicsEffect());
    if (!opacity)
    {
        deleteLater();
        return;
    }

    auto* fade = new QPropertyAnimation(opacity, "opacity", this);
    fade->setDuration(kFadeOutMs);
    fade->setStartValue(opacity->opacity());
    fade->setEndValue(0.0);
    fade->setEasingCurve(QEasingCurve::InCubic);
    fade->start(QAbstractAnimation::DeleteWhenStopped);

    // 同样的道理：销毁也按固定时长排，不等 fade 的 finished —— 动画只是装饰。
    QTimer::singleShot(kFadeOutMs, this, &QObject::deleteLater);
}
