// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef BANDWIDTH_H
#define BANDWIDTH_H

#include <QString>

namespace Bandwidth {

struct Sample
{
    QString usbSerial;
    bool multipleUsbDevices = false;
    quint64 usbBytes = 0;
    quint64 networkBytes = 0;
};

void updateAdbTransports(const QString& devices);
void addBytes(const QString& serial, quint64 bytes);
Sample takeSample(const QString& selectedSerial);

} // namespace Bandwidth

#endif
