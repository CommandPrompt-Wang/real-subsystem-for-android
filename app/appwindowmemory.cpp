// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "appwindowmemory.h"

#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>
#include <QDebug>

namespace {

QSqlDatabase openDatabase(const QString& connectionName)
{
    QSqlDatabase db = QSqlDatabase::contains(connectionName)
        ? QSqlDatabase::database(connectionName)
        : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    db.setDatabaseName(AppWindowMemory::databasePath());
    return db;
}

bool ensureSchema(QSqlDatabase& db)
{
    if (!db.open())
    {
        qWarning() << "app window memory: open SQLite failed:"
                   << db.databaseName() << db.lastError().text();
        return false;
    }

    QSqlQuery query(db);
    return query.exec(
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS app_window_size("
            "serial TEXT NOT NULL,"
            "window_key TEXT NOT NULL,"
            "width INTEGER NOT NULL,"
            "height INTEGER NOT NULL,"
            "updated_at INTEGER NOT NULL,"
            "PRIMARY KEY(serial, window_key))"));
}

}

QString AppWindowMemory::databasePath()
{
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("app-window-memory.sqlite3"));
}

QSize AppWindowMemory::load(const QString& serial, const QString& windowKey)
{
    if (serial.isEmpty() || windowKey.isEmpty())
    {
        return QSize();
    }

    QSqlDatabase db = openDatabase(QStringLiteral("app_window_memory_read"));
    if (!ensureSchema(db))
    {
        return QSize();
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "SELECT width, height FROM app_window_size "
        "WHERE serial=? AND window_key=?"));
    query.addBindValue(serial);
    query.addBindValue(windowKey);
    if (!query.exec() || !query.next())
    {
        return QSize();
    }

    QSize size(query.value(0).toInt(), query.value(1).toInt());
    return size.isValid() ? size : QSize();
}

bool AppWindowMemory::save(const QString& serial,
                           const QString& windowKey,
                           const QSize& androidSize)
{
    if (serial.isEmpty() || windowKey.isEmpty() || !androidSize.isValid())
    {
        return false;
    }

    QSqlDatabase db = openDatabase(QStringLiteral("app_window_memory_write"));
    if (!ensureSchema(db))
    {
        return false;
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "INSERT INTO app_window_size(serial, window_key, width, height, updated_at) "
        "VALUES(?, ?, ?, ?, strftime('%s','now')) "
        "ON CONFLICT(serial, window_key) DO UPDATE SET "
        "width=excluded.width, height=excluded.height, updated_at=excluded.updated_at"));
    query.addBindValue(serial);
    query.addBindValue(windowKey);
    query.addBindValue(androidSize.width());
    query.addBindValue(androidSize.height());
    const bool ok = query.exec();
    if (!ok)
    {
        qWarning() << "app window memory: save failed:" << query.lastError().text();
    }
    return ok;
}

bool AppWindowMemory::clearSerial(const QString& serial)
{
    if (serial.isEmpty())
    {
        return false;
    }

    QSqlDatabase db = openDatabase(QStringLiteral("app_window_memory_clear"));
    if (!ensureSchema(db))
    {
        return false;
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral("DELETE FROM app_window_size WHERE serial=?"));
    query.addBindValue(serial);
    return query.exec();
}

bool AppWindowMemory::clearAll()
{
    QSqlDatabase db = openDatabase(QStringLiteral("app_window_memory_clear_all"));
    if (!ensureSchema(db))
    {
        return false;
    }

    QSqlQuery query(db);
    return query.exec(QStringLiteral("DELETE FROM app_window_size"));
}

QStringList AppWindowMemory::serials()
{
    QSqlDatabase db = openDatabase(QStringLiteral("app_window_memory_list"));
    if (!ensureSchema(db))
    {
        return {};
    }

    QStringList result;
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT DISTINCT serial FROM app_window_size ORDER BY serial")))
    {
        return result;
    }
    while (query.next())
    {
        const QString serial = query.value(0).toString().trimmed();
        if (!serial.isEmpty())
        {
            result.append(serial);
        }
    }
    return result;
}
