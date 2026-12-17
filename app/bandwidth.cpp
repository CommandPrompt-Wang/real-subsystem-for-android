// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "bandwidth.h"

#include <QHash>
#include <QMutex>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace {

struct Counters
{
    QMutex mutex;
    QSet<QString> usbDevices;
    QHash<QString, quint64> usbBytes;
    quint64 networkBytes = 0;
};

bool isNetworkSerial(const QString& serial)
{
    return serial.contains(QLatin1Char(':')) ||
           serial.endsWith(QStringLiteral("._tcp"), Qt::CaseInsensitive);
}

Counters& counters()
{
    static Counters state;
    return state;
}

} // namespace

void Bandwidth::updateAdbTransports(const QString& devices)
{
    static const QRegularExpression whitespace(QStringLiteral("\\s+"));
    QSet<QString> usbDevices;
    for (const QString& line : devices.split(QLatin1Char('\n'))) {
        const auto fields = line.split(whitespace, Qt::SkipEmptyParts);
        if (fields.size() < 2 || fields.at(1) != QStringLiteral("device")) {
            continue;
        }
        const QString& serial = fields.first();
        const bool hasUsbPath = std::any_of(fields.cbegin() + 2, fields.cend(),
                                            [](const QString& field) {
                                                return field.startsWith(QStringLiteral("usb:"));
                                            });
        if (!serial.startsWith(QStringLiteral("emulator-")) &&
            (hasUsbPath || !isNetworkSerial(serial))) {
            usbDevices.insert(serial);
        }
    }
    auto& state = counters();
    const QMutexLocker lock(&state.mutex);
    state.usbDevices.swap(usbDevices);
}

void Bandwidth::addBytes(const QString& serial, quint64 bytes)
{
    if (serial.isEmpty() || bytes == 0) {
        return;
    }
    auto& state = counters();
    const QMutexLocker lock(&state.mutex);
    if (state.usbDevices.contains(serial)) {
        state.usbBytes[serial] += bytes;
    } else if (isNetworkSerial(serial)) {
        state.networkBytes += bytes;
    }
}

Bandwidth::Sample Bandwidth::takeSample(const QString& selectedSerial)
{
    auto& state = counters();
    const QMutexLocker lock(&state.mutex);
    Sample sample;
    sample.multipleUsbDevices = state.usbDevices.size() > 1;
    if (state.usbDevices.contains(selectedSerial)) {
        sample.usbSerial = selectedSerial;
    } else if (state.usbDevices.size() == 1) {
        sample.usbSerial = *state.usbDevices.cbegin();
    }
    sample.usbBytes = state.usbBytes.value(sample.usbSerial);
    sample.networkBytes = state.networkBytes;
    state.usbBytes.clear();
    state.networkBytes = 0;
    return sample;
}
