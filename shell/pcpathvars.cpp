// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "pcpathvars.h"
#include <QCoreApplication>

#include "adb/utils.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

namespace PcpathVars {

namespace {

bool hasControl(const QString& value)
{
    for (const QChar ch : value)
    {
        const ushort code = ch.unicode();
        if (code < 0x20 || code == 0x7f)
        {
            return true;
        }
    }
    return false;
}

QString asciiLower(QString value)
{
    for (QChar& ch : value)
    {
        const ushort code = ch.unicode();
        if (code >= 'A' && code <= 'Z')
        {
            ch = QChar(static_cast<ushort>(code + ('a' - 'A')));
        }
    }
    return value;
}

bool normalizePrefix(const QString& input, QString* key, QString* error)
{
    if (hasControl(input))
    {
        *error = QCoreApplication::translate("rs4a", "Windows 路径包含控制字符：%1").arg(input);
        return false;
    }

    QString path = input;
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));

    static const QRegularExpression driveRoot(QStringLiteral("^[A-Za-z]:/"));
    if (!driveRoot.match(path).hasMatch())
    {
        *error = QCoreApplication::translate("rs4a", "Windows 路径必须是以盘符开头的绝对路径：%1").arg(input);
        return false;
    }

    QStringList parts;
    const QStringList segments = path.mid(3).split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const QString& part : segments)
    {
        if (part.isEmpty() || part == QLatin1String("."))
        {
            continue;
        }
        if (part == QLatin1String(".."))
        {
            if (parts.isEmpty())
            {
                *error = QCoreApplication::translate("rs4a", "Windows 路径越过了盘符根目录：%1").arg(input);
                return false;
            }
            parts.removeLast();
            continue;
        }
        parts.append(part);
    }

    QString normalized = path.left(2);
    if (!parts.isEmpty())
    {
        normalized += QLatin1Char('/') + parts.join(QLatin1Char('/'));
    }
    *key = asciiLower(normalized);
    return true;
}

bool validNode(const QString& node)
{
    if (node.isEmpty() || node == QLatin1String(".") || node == QLatin1String(".."))
    {
        return false;
    }
    if (node.contains(QLatin1Char('/')) || node.contains(QLatin1Char('\\')) || hasControl(node))
    {
        return false;
    }
    return true;
}

} // namespace

QList<Mapping> mappingsFromNodes(const QJsonObject& nodes)
{
    QList<Mapping> mappings;
    mappings.reserve(nodes.size());
    for (auto it = nodes.constBegin(); it != nodes.constEnd(); ++it)
    {
        mappings.append({it.value().toString(), it.key()});
    }
    return mappings;
}

Result render(const QString& volumeInput, const QList<Mapping>& mappings)
{
    Result result;

    QString volume = volumeInput;
    while (volume.endsWith(QLatin1Char('/')))
    {
        volume.chop(1);
    }
    if (volume.isEmpty() || !volume.startsWith(QLatin1Char('/')) || hasControl(volume))
    {
        result.error = QCoreApplication::translate("rs4a", "卷根目录必须是以 / 开头的 Android 绝对路径：%1").arg(volumeInput);
        return result;
    }

    if (mappings.isEmpty())
    {
        result.error = QCoreApplication::translate("rs4a", "至少需要一个磁盘映射。");
        return result;
    }

    QList<QPair<QString, QString>> rows;
    for (const Mapping& mapping : mappings)
    {
        QString key;
        QString error;
        if (!normalizePrefix(mapping.windowsPrefix, &key, &error))
        {
            result.error = error;
            return result;
        }
        if (!validNode(mapping.node))
        {
            result.error = QCoreApplication::translate("rs4a", "节点名必须是单个目录名：%1").arg(mapping.node);
            return result;
        }

        bool exists = false;
        for (const auto& row : rows)
        {
            if (row.first == key)
            {
                if (row.second != mapping.node)
                {
                    result.error = QCoreApplication::translate("rs4a", "同一 Windows 前缀 %1 指向了不同节点：%2 / %3")
                                       .arg(key, row.second, mapping.node);
                    return result;
                }
                exists = true;
                break;
            }
        }
        if (!exists)
        {
            rows.append({key, mapping.node});
        }
    }

    std::sort(rows.begin(), rows.end(), [](const auto& left, const auto& right) {
        if (left.first.size() != right.first.size())
        {
            return left.first.size() > right.first.size();
        }
        return left.first < right.first;
    });

    QString table;
    for (int i = 0; i < rows.size(); ++i)
    {
        if (i > 0)
        {
            table += QLatin1Char('\n');
        }
        table += rows.at(i).first + QLatin1Char('\t') + rows.at(i).second;
    }

    result.content = QStringLiteral("RS4A_PCPATH_VOLUME=%1\nRS4A_PCPATH_MAP=%2\n")
                         .arg(Utils::shellQuote(volume), Utils::shellQuote(table));
    result.ok = true;
    return result;
}

} // namespace PcpathVars
