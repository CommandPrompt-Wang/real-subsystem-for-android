// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QFile>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QTextStream>
#include <QCache>

namespace PinyinSearch {
inline QString normalize(const QString& text)
{
    QString result;
    QString source = text.toLower();
    source.replace(QChar(0x00FC), QLatin1Char('v'));
    source.replace(QChar(0x01D6), QLatin1Char('v'));
    source.replace(QChar(0x01D8), QLatin1Char('v'));
    source.replace(QChar(0x01DA), QLatin1Char('v'));
    source.replace(QChar(0x01DC), QLatin1Char('v'));
    for (QChar ch : source.normalized(QString::NormalizationForm_D)) {
        if (ch.category() == QChar::Mark_NonSpacing) continue;
        if (ch.isLetterOrNumber()) result += ch;
    }
    return result;
}

inline bool matches(const QString& name, const QString& query)
{
    static const auto dictionary = [] {
        QHash<uint, QStringList> data;
        QFile file(QStringLiteral(":/pinyin/pinyin.txt"));
        if (!file.open(QIODevice::ReadOnly)) qFatal("Cannot open embedded pinyin dictionary");
        QTextStream stream(&file);
        while (!stream.atEnd()) {
            const QString line = stream.readLine().section('#', 0, 0).trimmed();
            if (!line.startsWith(QStringLiteral("U+"))) continue;
            bool ok = false;
            const uint code = line.section(':', 0, 0).mid(2).toUInt(&ok, 16);
            if (!ok) qFatal("Invalid embedded pinyin dictionary entry");
            QStringList readings;
            for (const auto& reading : line.section(':', 1).trimmed().split(',')) {
                const QString value = normalize(reading);
                if (!value.isEmpty() && !readings.contains(value)) readings.append(value);
            }
            data.insert(code, readings);
        }
        return data;
    }();
    static QCache<QString, QList<QStringList>> cache(1024);
    auto* syllables = cache.object(name);
    if (!syllables) {
        syllables = new QList<QStringList>;
        for (uint ch : name.toUcs4()) {
            auto readings = dictionary.value(ch);
            if (readings.isEmpty()) {
                const char32_t code = ch;
                const QString literal = normalize(QString::fromUcs4(&code, 1));
                if (!literal.isEmpty()) readings.append(literal);
            }
            if (!readings.isEmpty()) syllables->append(readings);
        }
        cache.insert(name, syllables);
    }
    const QString needle = normalize(query);
    if (needle.isEmpty()) return false;
    for (bool initials : {false, true}) {
        QSet<int> positions{0};
        for (const auto& readings : *syllables) {
            QSet<int> next;
            for (int pos : positions) {
                for (const QString& reading : readings) {
                    const QString part = initials ? reading.left(1) : reading;
                    const QString remaining = needle.mid(pos);
                    if (part.startsWith(remaining)) return true;
                    if (remaining.startsWith(part)) next.insert(pos + part.size());
                }
            }
            positions = next;
            if (positions.isEmpty()) break;
        }
    }
    return false;
}
}
