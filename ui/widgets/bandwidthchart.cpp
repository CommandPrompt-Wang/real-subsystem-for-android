#include "bandwidthchart.h"
#include "uistyle.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace {

constexpr double historySeconds = 60;

double automaticScale(double peak)
{
    if (peak <= 0) {
        return 1000000;
    }
    const double step = std::pow(10.0, std::floor(std::log10(peak)));
    return std::max(1000.0, std::ceil(peak / step * 1.12) * step);
}

} // namespace

BandwidthChart::BandwidthChart(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(138);
}

QString BandwidthChart::rateText(double bitsPerSecond)
{
    static const char* units[] = {"bps", "kbps", "Mbps", "Gbps"};
    int unit = 0;
    while (bitsPerSecond >= 1000 && unit < 3) {
        ++unit;
        bitsPerSecond /= 1000;
    }
    return QStringLiteral("%1 %2").arg(QString::number(bitsPerSecond, 'g', 3),
                                      QString::fromLatin1(units[unit]));
}

void BandwidthChart::addSample(double seconds, double bitsPerSecond)
{
    m_samples.append(QPointF(seconds, bitsPerSecond));
    while (m_samples.size() > 2 && m_samples.at(1).x() < seconds - historySeconds) {
        m_samples.removeFirst();
    }
    update();
}

void BandwidthChart::setCapacity(double bitsPerSecond)
{
    m_capacity = bitsPerSecond;
    update();
}

void BandwidthChart::clear()
{
    m_samples.clear();
    update();
}

void BandwidthChart::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    auto font = painter.font();
    font.setPixelSize(UiStyle::FontDescription);
    painter.setFont(font);
    const QFontMetrics metrics(font);
    const auto mode = eTheme->getThemeMode();
    const QColor axis = UiStyle::DetailTextColor();
    const QColor grid = ElaThemeColor(mode, BasicBorder);
    const QColor line = ElaThemeColor(mode, PrimaryNormal);

    const double latest = m_samples.isEmpty() ? 0 : m_samples.last().x();
    double peak = 0;
    for (const auto& sample : m_samples) {
        if (sample.x() >= latest - historySeconds) {
            peak = std::max(peak, sample.y());
        }
    }
    const double top = m_capacity > 0 ? m_capacity : automaticScale(peak);
    const int labelWidth = std::max(metrics.horizontalAdvance(rateText(top)),
                                    metrics.horizontalAdvance(rateText(top / 2)));
    const QRectF plot = QRectF(rect()).adjusted(0, metrics.height() / 2.0,
                                               -labelWidth - UiStyle::TitleDescSpacing,
                                               -metrics.height() - UiStyle::TitleDescSpacing);
    if (plot.width() <= 0 || plot.height() <= 0) {
        return;
    }
    for (int row = 0; row <= 2; ++row) {
        const qreal y = plot.top() + row * plot.height() / 2;
        painter.setPen(grid);
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        painter.setPen(axis);
        painter.drawText(QPointF(plot.right() + UiStyle::TitleDescSpacing,
                                 y + (metrics.ascent() - metrics.descent()) / 2.0),
                         rateText(top * (1 - row / 2.0)));
    }
    const QRectF scale(plot.left(), plot.bottom() + UiStyle::TitleDescSpacing,
                       plot.width(), metrics.height());
    painter.drawText(scale, Qt::AlignLeft, QStringLiteral("60 秒前"));
    painter.drawText(scale, Qt::AlignRight, QStringLiteral("现在"));

    QPainterPath trace;
    for (const auto& sample : m_samples) {
        const QPointF point(plot.right() - (latest - sample.x()) / historySeconds * plot.width(),
                            plot.bottom() - std::min(sample.y() / top, 1.0) * plot.height());
        if (trace.isEmpty() && trace.elementCount() == 0) {
            trace.moveTo(point);
        } else {
            trace.lineTo(point);
        }
    }
    painter.setClipRect(plot.adjusted(0, -1, 1, 1));
    painter.setPen(QPen(line, 2));
    painter.drawPath(trace);
}
