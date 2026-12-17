// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef ANDROIDABI_H
#define ANDROIDABI_H

#include <QDir>
#include <QFileInfo>
#include <QString>

namespace AndroidAbi {

inline QString payloadSuffix(const QString& abi)
{
    const QString value = abi.trimmed();
    if (value == QLatin1String("arm64-v8a")) return QStringLiteral("arm64");
    if (value == QLatin1String("armeabi-v7a")) return QStringLiteral("arm");
    if (value == QLatin1String("x86")) return QStringLiteral("x86");
    if (value == QLatin1String("x86_64")) return QStringLiteral("x86_64");
    return {};
}

inline QString payloadName(const QString& component, const QString& abi)
{
    const auto suffix = payloadSuffix(abi);
    return suffix.isEmpty() ? QString() : component + QLatin1Char('-') + suffix;
}

inline bool hasAnyPayload(const QDir& directory, const QString& component)
{
    for (const auto& suffix : {"arm64", "arm", "x86", "x86_64"}) {
        if (QFileInfo(directory.filePath(component + QLatin1Char('-') + QLatin1String(suffix))).isFile())
            return true;
    }
    return false;
}

} // namespace AndroidAbi
#endif
