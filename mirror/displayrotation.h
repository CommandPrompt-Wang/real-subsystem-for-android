// Copyright 2026 CommandPrompt-Wang

#ifndef DISPLAYROTATION_H
#define DISPLAYROTATION_H

#include <QRegularExpression>
#include <QString>
#include <QStringList>

/// 从 `dumpsys window displays` 中解析默认显示（mDisplayId=0）的旋转，返回 0..3；无法确定时返回 -1。
/// 输出里可能先出现其他显示（例如虚拟屏），它们也有自己的旋转字段，不能直接取第一条匹配。
inline int parseDisplayRotation(const QString& output)
{
    static const QRegularExpression displayHeader(
        QStringLiteral("(?:^|\\s)Display:\\s*mDisplayId=(\\d+)"));
    const QStringList lines = output.split(QLatin1Char('\n'));

    int blockStart = -1;
    int blockEnd = lines.size();
    for (int i = 0; i < lines.size(); ++i)
    {
        const QRegularExpressionMatch match = displayHeader.match(lines.at(i));
        if (!match.hasMatch())
        {
            continue;
        }
        if (blockStart >= 0)
        {
            blockEnd = i;
            break;
        }
        if (match.captured(1).toInt() == 0)
        {
            blockStart = i;
        }
    }
    if (blockStart < 0)
    {
        return -1;
    }

    static const QRegularExpression standaloneRotation(
        QStringLiteral("^\\s*mRotation\\s*=\\s*(\\d+)\\b"));
    static const QRegularExpression namedRotation(
        QStringLiteral("\\b(?:mCurrentRotation|mDisplayRotation)=ROTATION_(0|90|180|270)\\b"));
    int namedDegrees = -1;
    for (int i = blockStart; i < blockEnd; ++i)
    {
        const QString& line = lines.at(i);
        const QRegularExpressionMatch standalone = standaloneRotation.match(line);
        if (standalone.hasMatch())
        {
            const int rotation = standalone.captured(1).toInt();
            return (rotation >= 0 && rotation <= 3) ? rotation : -1;
        }
        if (namedDegrees < 0)
        {
            const QRegularExpressionMatch named = namedRotation.match(line);
            if (named.hasMatch())
            {
                namedDegrees = named.captured(1).toInt() / 90;
            }
        }
    }
    return namedDegrees;
}

#endif // DISPLAYROTATION_H
