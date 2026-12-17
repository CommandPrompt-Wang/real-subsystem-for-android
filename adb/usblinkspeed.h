// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef USBLINKSPEED_H
#define USBLINKSPEED_H

#include <QString>

struct UsbLinkSpeed
{
    double bitsPerSecond = 0;
    bool lowerBound = false;
};

UsbLinkSpeed usbLinkSpeedFromAndroid(const QString& output);
UsbLinkSpeed queryHostUsbLinkSpeed(const QString& serial);

#endif
