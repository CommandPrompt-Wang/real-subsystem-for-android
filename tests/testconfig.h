// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  本机私有测试配置（testconfig.local）
//
//  有些测试要拿 adb 在本机输出的真实原文做校验（设备序列号、无线调试地址），
//  这些值因人而异，也不该进版本库。统一放进仓库根目录的 testconfig.local，
//  测试运行时读取；文件缺失或缺键时，测试直接失败并提示如何创建。
//
//  路径优先级：环境变量 RS4A_TESTCONFIG > 编译期 RS4A_TESTCONFIG_PATH
// =============================================================================
#pragma once

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QString>
#include <QStringConverter>
#include <QStringList>
#include <QTextStream>

namespace testconfig {

namespace detail {

inline QHash<QString, QString>& store()
{
    static QHash<QString, QString> values;
    return values;
}

} // namespace detail

inline QString filePath()
{
    const QByteArray fromEnv = qgetenv("RS4A_TESTCONFIG");
    if (!fromEnv.isEmpty())
    {
        return QString::fromLocal8Bit(fromEnv);
    }
#ifdef RS4A_TESTCONFIG_PATH
    return QStringLiteral(RS4A_TESTCONFIG_PATH);
#else
    return QString();
#endif
}

/// 提示文本：告诉使用者要创建哪个文件、有哪些键。
inline QString createHint()
{
    return QStringLiteral(
        "请参考 README“测试配置”一节创建 testconfig.local。例如：\n"
        "    adb_gone_serial=<设备序列号>\n"
        "    adb_gone_tcp_serial=<无线调试地址，如 192.168.1.5:5555>");
}

/// 读取并解析配置文件。失败时把原因和创建方法写进 error。
inline bool load(QString* error)
{
    detail::store().clear();

    const QString path = filePath();
    if (path.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有测试配置路径：RS4A_TESTCONFIG 未设置，"
                                    "且编译时未定义 RS4A_TESTCONFIG_PATH。\n")
                     + createHint();
        }
        return false;
    }

    QFile file(path);
    if (!file.exists())
    {
        if (error)
        {
            *error = QStringLiteral("未找到测试配置文件 %1。\n").arg(path) + createHint();
        }
        return false;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        if (error)
        {
            *error = QStringLiteral("无法读取 %1：%2").arg(path, file.errorString());
        }
        return false;
    }

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    while (!in.atEnd())
    {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';')))
        {
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
        {
            continue;
        }
        detail::store().insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return true;
}

/// 检查必需的键都在，缺哪个直接列出来。
inline bool require(const QStringList& keys, QString* error)
{
    QStringList missing;
    for (const QString& key : keys)
    {
        if (!detail::store().contains(key))
        {
            missing.append(key);
        }
    }
    if (missing.isEmpty())
    {
        return true;
    }
    if (error)
    {
        *error = QStringLiteral("testconfig.local 缺少必需的键：%1\n文件：%2\n")
                     .arg(missing.join(QStringLiteral("、")), filePath())
                 + createHint();
    }
    return false;
}

inline QString value(const QString& key)
{
    return detail::store().value(key);
}

} // namespace testconfig
