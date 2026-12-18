// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "smallwindowcompat.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>

#include <atomic>

namespace {

constexpr int kFieldCount = 5;

std::atomic<quint64> g_connectionSerial{0};

QString nextConnectionName()
{
    return QStringLiteral("small_window_compat_%1").arg(++g_connectionSerial);
}

class DbSession
{
public:
    DbSession()
        : m_connectionName(nextConnectionName())
    {
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
        m_db.setDatabaseName(SmallWindowCompat::databasePath());
    }

    ~DbSession()
    {
        if (m_db.isOpen())
        {
            m_db.close();
        }
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    QSqlDatabase& db() { return m_db; }

private:
    QString m_connectionName;
    QSqlDatabase m_db;
};

bool ensureSchemaAndSeed(QSqlDatabase& db)
{
    if (!db.open())
    {
        qWarning() << "small window compat: open SQLite failed:"
                   << db.databaseName() << db.lastError().text();
        return false;
    }

    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT 1 FROM sqlite_master WHERE type='table' AND name='small_window_targets'")))
    {
        qWarning() << "small window compat: inspect schema failed:" << query.lastError().text();
        return false;
    }
    if (query.next())
    {
        // 数据库/表已存在：即使用户删光了条目，也不再补回预设。
        return true;
    }

    if (!query.exec(QStringLiteral(
            "CREATE TABLE small_window_targets("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "kind TEXT NOT NULL CHECK(kind IN ('device_id','model')),"
            "value TEXT NOT NULL,"
            "UNIQUE(kind, value))")))
    {
        qWarning() << "small window compat: create table failed:" << query.lastError().text();
        return false;
    }

    QSqlQuery seed(db);
    seed.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO small_window_targets(kind, value) VALUES('model', ?)"));
    seed.addBindValue(SmallWindowCompat::defaultModelPattern());
    if (!seed.exec())
    {
        qWarning() << "small window compat: seed default target failed:" << seed.lastError().text();
        return false;
    }
    return true;
}

QString kindToText(SmallWindowCompat::Kind kind)
{
    return kind == SmallWindowCompat::Kind::DeviceId
        ? QStringLiteral("device_id")
        : QStringLiteral("model");
}

bool kindFromText(const QString& text, SmallWindowCompat::Kind* kind)
{
    if (text == QLatin1String("device_id"))
    {
        *kind = SmallWindowCompat::Kind::DeviceId;
        return true;
    }
    if (text == QLatin1String("model"))
    {
        *kind = SmallWindowCompat::Kind::Model;
        return true;
    }
    return false;
}

QString fieldValue(const SmallWindowCompat::DeviceInfo& info, int index)
{
    switch (index)
    {
    case 0: return info.manufacturer.trimmed();
    case 1: return info.brand.trimmed();
    case 2: return info.model.trimmed();
    case 3: return info.name.trimmed();
    case 4: return info.device.trimmed();
    default: return {};
    }
}

bool modelMatches(const QString& rawPattern, const SmallWindowCompat::DeviceInfo& info)
{
    QString normalized;
    if (!SmallWindowCompat::normalizeValue(SmallWindowCompat::Kind::Model, rawPattern,
                                           &normalized))
    {
        return false;
    }
    const QStringList fields = normalized.split(QLatin1Char(','), Qt::KeepEmptyParts);
    for (int i = 0; i < kFieldCount; ++i)
    {
        const QString expected = i < fields.size() ? fields.at(i) : QString();
        if (!expected.isEmpty() && expected != fieldValue(info, i))
        {
            return false;
        }
    }
    return true;
}

} // namespace

namespace SmallWindowCompat {

QString databasePath()
{
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("small-window-compat.sqlite3"));
}

QString defaultModelPattern()
{
    return QStringLiteral("Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64,windows_x86_64");
}

QString probeCommand()
{
    return QStringLiteral(
        "echo ANDROID_ID=$(settings get secure android_id); "
        "echo MANUFACTURER=$(getprop ro.product.manufacturer); "
        "echo BRAND=$(getprop ro.product.brand); "
        "echo MODEL=$(getprop ro.product.model); "
        "echo NAME=$(getprop ro.product.name); "
        "echo DEVICE=$(getprop ro.product.device)");
}

DeviceInfo parseProbe(const QString& output)
{
    DeviceInfo info;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines)
    {
        QString line = rawLine;
        if (line.endsWith(QLatin1Char('\r')))
        {
            line.chop(1);
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
        {
            continue;
        }
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("ANDROID_ID"))
        {
            info.androidId = value;
        }
        else if (key == QLatin1String("MANUFACTURER"))
        {
            info.manufacturer = value;
        }
        else if (key == QLatin1String("BRAND"))
        {
            info.brand = value;
        }
        else if (key == QLatin1String("MODEL"))
        {
            info.model = value;
        }
        else if (key == QLatin1String("NAME"))
        {
            info.name = value;
        }
        else if (key == QLatin1String("DEVICE"))
        {
            info.device = value;
        }
    }
    return info;
}

QString modelPatternFor(const DeviceInfo& info)
{
    QStringList fields;
    fields.reserve(kFieldCount);
    fields << info.manufacturer.trimmed() << info.brand.trimmed() << info.model.trimmed()
           << info.name.trimmed() << info.device.trimmed();
    return fields.join(QLatin1Char(','));
}

bool normalizeValue(Kind kind, const QString& raw, QString* normalized, QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    if (kind == Kind::DeviceId)
    {
        const QString value = raw.trimmed();
        if (value.isEmpty())
        {
            return fail(QCoreApplication::translate("rs4a", "设备 ID 不能为空"));
        }
        if (value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r')))
        {
            return fail(QCoreApplication::translate("rs4a", "设备 ID 不能包含换行"));
        }
        if (normalized)
        {
            *normalized = value;
        }
        return true;
    }

    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty())
    {
        return fail(QCoreApplication::translate("rs4a", "型号不能为空"));
    }
    const QStringList rawFields = trimmed.split(QLatin1Char(','), Qt::KeepEmptyParts);
    if (rawFields.size() > kFieldCount)
    {
        return fail(QCoreApplication::translate("rs4a", "型号最多填写 5 段：制造商,品牌,机型,名称,设备"));
    }
    QStringList fields;
    fields.reserve(kFieldCount);
    bool any = false;
    for (const QString& rawField : rawFields)
    {
        const QString field = rawField.trimmed();
        if (!field.isEmpty())
        {
            any = true;
        }
        if (field.contains(QLatin1Char('\n')) || field.contains(QLatin1Char('\r')))
        {
            return fail(QCoreApplication::translate("rs4a", "型号不能包含换行"));
        }
        fields.append(field);
    }
    if (!any)
    {
        return fail(QCoreApplication::translate("rs4a", "型号不能全部为空，至少填写一段"));
    }
    if (normalized)
    {
        *normalized = fields.join(QLatin1Char(','));
    }
    return true;
}

QVector<Target> listTargets()
{
    QVector<Target> result;
    DbSession session;
    if (!ensureSchemaAndSeed(session.db()))
    {
        return result;
    }
    QSqlQuery query(session.db());
    if (!query.exec(QStringLiteral(
            "SELECT id, kind, value FROM small_window_targets ORDER BY id")))
    {
        qWarning() << "small window compat: list failed:" << query.lastError().text();
        return result;
    }
    while (query.next())
    {
        Target target;
        target.id = query.value(0).toLongLong();
        if (!kindFromText(query.value(1).toString(), &target.kind))
        {
            continue;
        }
        target.value = query.value(2).toString();
        result.append(target);
    }
    return result;
}

bool addTarget(Kind kind, const QString& value)
{
    QString normalized;
    if (!normalizeValue(kind, value, &normalized))
    {
        return false;
    }
    DbSession session;
    if (!ensureSchemaAndSeed(session.db()))
    {
        return false;
    }
    QSqlQuery query(session.db());
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO small_window_targets(kind, value) VALUES(?, ?)"));
    query.addBindValue(kindToText(kind));
    query.addBindValue(normalized);
    if (!query.exec())
    {
        qWarning() << "small window compat: add failed:" << query.lastError().text();
        return false;
    }
    return true;
}

bool removeTarget(qint64 id)
{
    DbSession session;
    if (!ensureSchemaAndSeed(session.db()))
    {
        return false;
    }
    QSqlQuery query(session.db());
    query.prepare(QStringLiteral("DELETE FROM small_window_targets WHERE id=?"));
    query.addBindValue(id);
    if (!query.exec())
    {
        qWarning() << "small window compat: remove failed:" << query.lastError().text();
        return false;
    }
    return true;
}

bool saveTargets(const QVector<Target>& targets)
{
    QVector<Target> normalizedTargets;
    normalizedTargets.reserve(targets.size());
    for (const Target& target : targets)
    {
        QString normalized;
        if (!normalizeValue(target.kind, target.value, &normalized))
        {
            return false;
        }
        bool duplicate = false;
        for (const Target& existing : normalizedTargets)
        {
            if (existing.kind == target.kind
                && (target.kind == Kind::DeviceId
                        ? existing.value.compare(normalized, Qt::CaseInsensitive) == 0
                        : existing.value == normalized))
            {
                duplicate = true;
                break;
            }
        }
        if (!duplicate)
        {
            normalizedTargets.append(Target{target.id, target.kind, normalized});
        }
    }

    DbSession session;
    QSqlDatabase& db = session.db();
    if (!ensureSchemaAndSeed(db))
    {
        return false;
    }
    if (!db.transaction())
    {
        qWarning() << "small window compat: begin transaction failed:" << db.lastError().text();
        return false;
    }
    QSqlQuery clear(db);
    if (!clear.exec(QStringLiteral("DELETE FROM small_window_targets")))
    {
        qWarning() << "small window compat: clear failed:" << clear.lastError().text();
        db.rollback();
        return false;
    }
    QSqlQuery insert(db);
    insert.prepare(QStringLiteral(
        "INSERT INTO small_window_targets(kind, value) VALUES(?, ?)"));
    for (const Target& target : normalizedTargets)
    {
        insert.bindValue(0, kindToText(target.kind));
        insert.bindValue(1, target.value);
        if (!insert.exec())
        {
            qWarning() << "small window compat: save failed:" << insert.lastError().text();
            db.rollback();
            return false;
        }
    }
    if (!db.commit())
    {
        qWarning() << "small window compat: commit failed:" << db.lastError().text();
        db.rollback();
        return false;
    }
    return true;
}

bool matches(const DeviceInfo& info, const QVector<Target>& targets)
{
    const QString androidId = info.androidId.trimmed();
    for (const Target& target : targets)
    {
        if (target.kind == Kind::DeviceId)
        {
            const QString id = target.value.trimmed();
            if (!androidId.isEmpty() && !id.isEmpty()
                && androidId.compare(id, Qt::CaseInsensitive) == 0)
            {
                return true;
            }
        }
        else if (modelMatches(target.value, info))
        {
            return true;
        }
    }
    return false;
}

bool matchesDevice(const DeviceInfo& info)
{
    return matches(info, listTargets());
}

} // namespace SmallWindowCompat
