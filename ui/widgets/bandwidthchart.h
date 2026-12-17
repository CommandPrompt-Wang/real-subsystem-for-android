// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef BANDWIDTHCHART_H
#define BANDWIDTHCHART_H

#include <QPointF>
#include <QVector>
#include <QWidget>

class BandwidthChart final : public QWidget
{
public:
    explicit BandwidthChart(QWidget* parent = nullptr);

    void addSample(double seconds, double bitsPerSecond);
    void setCapacity(double bitsPerSecond);
    void clear();
    static QString rateText(double bitsPerSecond);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<QPointF> m_samples;
    double m_capacity = 0;
};

#endif
