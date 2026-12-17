// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef APPWINDOWMEMORY_H
#define APPWINDOWMEMORY_H

#include <QSize>
#include <QString>

class AppWindowMemory
{
public:
    static QString databasePath();
    static QSize load(const QString& serial, const QString& windowKey);
    static bool save(const QString& serial,
                     const QString& windowKey,
                     const QSize& androidSize);
    static bool clearSerial(const QString& serial);
    static bool clearAll();
    static QStringList serials();

};

#endif // APPWINDOWMEMORY_H
