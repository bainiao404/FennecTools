#include "fennec/host/screen_time/sqlite_screen_time_repository.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <QtGlobal>

#include <algorithm>
#include <utility>

namespace fennec::host {
namespace {

constexpr int kSchemaVersion = 4;

constexpr char kSchemaSql[] = R"sql(
CREATE TABLE IF NOT EXISTS meta (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS app (
    app_key TEXT PRIMARY KEY,
    exe_path TEXT NOT NULL DEFAULT '',
    display_name TEXT NOT NULL,
    last_seen_at_ms INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS usage_hour (
    day TEXT NOT NULL,
    hour INTEGER NOT NULL,
    app_key TEXT NOT NULL,
    active_ms INTEGER NOT NULL DEFAULT 0,
    launches INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (day, hour, app_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS day_stat (
    day TEXT PRIMARY KEY,
    active_ms INTEGER NOT NULL DEFAULT 0,
    screen_on_ms INTEGER NOT NULL DEFAULT 0,
    unlock_count INTEGER NOT NULL DEFAULT 0,
    longest_session_ms INTEGER NOT NULL DEFAULT 0,
    launches INTEGER NOT NULL DEFAULT 0,
    first_active_at_ms INTEGER NOT NULL DEFAULT 0,
    last_active_at_ms INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS fired (
    day TEXT NOT NULL,
    kind TEXT NOT NULL,
    ref TEXT NOT NULL,
    at_ms INTEGER NOT NULL,
    PRIMARY KEY (day, kind, ref)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS input_day (
    day TEXT PRIMARY KEY,
    key_presses INTEGER NOT NULL DEFAULT 0,
    mouse_clicks INTEGER NOT NULL DEFAULT 0,
    wheel_notches INTEGER NOT NULL DEFAULT 0,
    mouse_move_px INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS input_hour (
    day TEXT NOT NULL,
    hour INTEGER NOT NULL,
    key_presses INTEGER NOT NULL DEFAULT 0,
    mouse_clicks INTEGER NOT NULL DEFAULT 0,
    wheel_notches INTEGER NOT NULL DEFAULT 0,
    mouse_move_px INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (day, hour)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS key_heat (
    day TEXT NOT NULL,
    key_code INTEGER NOT NULL,
    count INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (day, key_code)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS pointer_heat (
    day TEXT NOT NULL,
    kind INTEGER NOT NULL,
    cell INTEGER NOT NULL,
    count INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (day, kind, cell)
) WITHOUT ROWID;
)sql";

QStringList schemaStatements() {
    QStringList out;
    for (const auto& part : QString::fromLatin1(kSchemaSql).split(QLatin1Char(';'))) {
        const QString statement = part.trimmed();
        if (!statement.isEmpty()) out.push_back(statement);
    }
    return out;
}

QString sql_error(const QSqlQuery& query) {
    return query.lastError().text().trimmed();
}

}  // namespace

SqliteScreenTimeRepository::SqliteScreenTimeRepository(QString database_path)
    : database_path_(std::move(database_path)),
      connection_name_(
          QStringLiteral("fennec_screen_time_%1")
              .arg(QUuid::createUuid().toString(QUuid::WithoutBraces))) {}

SqliteScreenTimeRepository::~SqliteScreenTimeRepository() { closeDatabase(); }

bool SqliteScreenTimeRepository::open(QString* error) {
    if (db_.isOpen()) return true;
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        return fail(error, QStringLiteral("QSQLITE driver is not available"));
    }
    const QString directory = QFileInfo(database_path_).absolutePath();
    if (!directory.isEmpty() && !QDir().mkpath(directory)) {
        return fail(error, QStringLiteral("cannot create %1").arg(directory));
    }

    closeDatabase();
    QString first_error;
    bool corrupt = false;
    if (openOnce(&first_error, &corrupt)) {
        last_error_.clear();
        return true;
    }
    closeDatabase();

    if (corrupt && QFile::exists(database_path_)) {
        const QString bad_base =
            database_path_ + QStringLiteral(".bad-") +
            QString::number(QDateTime::currentSecsSinceEpoch());
        if (!QFile::rename(database_path_, bad_base)) {
            return fail(error, first_error);
        }
        // Best effort: move SQLite sidecars too.
        for (const QString& suffix : {QStringLiteral("-wal"), QStringLiteral("-shm")}) {
            if (QFile::exists(database_path_ + suffix)) {
                QFile::rename(database_path_ + suffix, bad_base + suffix);
            }
        }
        QString retry_error;
        if (openOnce(&retry_error, &corrupt)) {
            last_error_ = QStringLiteral("recovered corrupt database: %1").arg(first_error);
            return true;
        }
        return fail(error, retry_error);
    }
    return fail(error, first_error);
}

bool SqliteScreenTimeRepository::openOnce(QString* error, bool* corrupt) {
    if (corrupt != nullptr) *corrupt = false;
    db_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_name_);
    db_.setDatabaseName(database_path_);
    if (!db_.open()) {
        const QString message = db_.lastError().text().trimmed();
        closeDatabase();
        if (error) *error = message.isEmpty() ? QStringLiteral("cannot open database")
                                              : message;
        return false;
    }

    QSqlQuery pragma(db_);
    if (!pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL"))) {
        // WAL is an optimization; keep going on filesystems that refuse it.
        qWarning("screen_time: PRAGMA journal_mode=WAL failed: %s",
                 qPrintable(sql_error(pragma)));
    }
    pragma.exec(QStringLiteral("PRAGMA busy_timeout=3000"));

    int version = 0;
    QSqlQuery check(db_);
    if (check.exec(QStringLiteral("PRAGMA user_version")) && check.next()) {
        version = check.value(0).toInt();
    } else {
        if (corrupt != nullptr) *corrupt = true;
        if (error) *error = QStringLiteral("cannot read schema version: %1")
                                .arg(sql_error(check));
        closeDatabase();
        return false;
    }
    if (version > kSchemaVersion) {
        if (error) *error = QStringLiteral("unsupported screen_time schema %1").arg(version);
        closeDatabase();
        return false;
    }
    if (!createSchema(error)) {
        if (corrupt != nullptr) *corrupt = true;
        closeDatabase();
        return false;
    }
    // Schema v3 stored 64x36 pointer cells; v4 uses 128x72. Map each old cell to
    // the top-left of its corresponding 2x2 block (row*2, col*2), preserving the
    // coarse position. Old data stays visible as blockier heat.
    if (version == 3) {
        const QString migration =
            QStringLiteral(
                "UPDATE pointer_heat SET cell = (cell / %1) * %2 + (cell % %1) * 2 "
                "WHERE cell >= 0 AND cell < %3")
                .arg(fennec::domain::kLegacyScreenTimeHeatCols)
                .arg(fennec::domain::kScreenTimeHeatCols * 2)
                .arg(fennec::domain::kLegacyScreenTimeHeatCols *
                     fennec::domain::kLegacyScreenTimeHeatRows);
        if (!db_.transaction()) {
            if (error) *error = QStringLiteral("begin heatmap migration failed: %1")
                                    .arg(db_.lastError().text().trimmed());
            closeDatabase();
            return false;
        }
        QSqlQuery migrate(db_);
        if (!migrate.exec(migration)) {
            db_.rollback();
            if (error) *error = QStringLiteral("heatmap migration failed: %1")
                                    .arg(sql_error(migrate));
            closeDatabase();
            return false;
        }
        if (!db_.commit()) {
            db_.rollback();
            if (error) *error = QStringLiteral("heatmap migration commit failed: %1")
                                    .arg(db_.lastError().text().trimmed());
            closeDatabase();
            return false;
        }
    }
    if (version < kSchemaVersion) {
        QSqlQuery set_version(db_);
        if (!set_version.exec(QStringLiteral("PRAGMA user_version=%1").arg(kSchemaVersion))) {
            if (error) *error = QStringLiteral("cannot set schema version: %1")
                                    .arg(sql_error(set_version));
            closeDatabase();
            return false;
        }
    }
    return true;
}

bool SqliteScreenTimeRepository::createSchema(QString* error) {
    for (const auto& statement : schemaStatements()) {
        QSqlQuery query(db_);
        if (!query.exec(statement)) {
            return fail(error, QStringLiteral("screen_time schema failed: %1")
                                   .arg(sql_error(query)));
        }
    }
    return true;
}

void SqliteScreenTimeRepository::closeDatabase() {
    if (db_.isValid()) {
        db_.close();
        db_ = QSqlDatabase();
    }
    if (QSqlDatabase::contains(connection_name_)) {
        QSqlDatabase::removeDatabase(connection_name_);
    }
}

bool SqliteScreenTimeRepository::fail(QString* error, const QString& message) {
    last_error_ = message;
    if (error != nullptr) *error = message;
    return false;
}

bool SqliteScreenTimeRepository::loadDay(const QString& day,
                                         fennec::domain::ScreenTimeLoadResult* out,
                                         QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("null output"));
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    *out = fennec::domain::ScreenTimeLoadResult{};
    out->summary.day = day;

    QSqlQuery stat(db_);
    stat.prepare(QStringLiteral(
        "SELECT active_ms, screen_on_ms, unlock_count, longest_session_ms, launches, "
        "first_active_at_ms, last_active_at_ms FROM day_stat WHERE day = ?"));
    stat.addBindValue(day);
    if (!stat.exec()) return fail(error, sql_error(stat));
    if (stat.next()) {
        out->summary.active_ms = stat.value(0).toLongLong();
        out->summary.screen_on_ms = stat.value(1).toLongLong();
        out->summary.unlock_count = stat.value(2).toInt();
        out->summary.longest_session_ms = stat.value(3).toLongLong();
        out->summary.launches = stat.value(4).toInt();
        out->summary.first_active_at_ms = stat.value(5).toLongLong();
        out->summary.last_active_at_ms = stat.value(6).toLongLong();
    }

    QSqlQuery rows(db_);
    rows.prepare(QStringLiteral(
        "SELECT hour, app_key, active_ms, launches FROM usage_hour "
        "WHERE day = ? ORDER BY hour, app_key"));
    rows.addBindValue(day);
    if (!rows.exec()) return fail(error, sql_error(rows));
    while (rows.next()) {
        fennec::domain::ScreenTimeUsageRow row;
        row.day = day;
        row.hour = rows.value(0).toInt();
        row.app_key = rows.value(1).toString();
        row.active_ms = rows.value(2).toLongLong();
        row.launches = rows.value(3).toInt();
        out->rows.push_back(row);
    }

    QSqlQuery apps(db_);
    if (!apps.exec(QStringLiteral(
            "SELECT app_key, display_name, exe_path, last_seen_at_ms FROM app"))) {
        return fail(error, sql_error(apps));
    }
    while (apps.next()) {
        fennec::domain::ScreenTimeAppInfo info;
        info.app_key = apps.value(0).toString();
        info.display_name = apps.value(1).toString();
        info.exe_path = apps.value(2).toString();
        info.last_seen_at_ms = apps.value(3).toLongLong();
        out->apps.push_back(info);
    }

    QSqlQuery input(db_);
    input.prepare(QStringLiteral(
        "SELECT key_presses, mouse_clicks, wheel_notches, mouse_move_px "
        "FROM input_day WHERE day = ?"));
    input.addBindValue(day);
    if (!input.exec()) return fail(error, sql_error(input));
    if (input.next()) {
        out->input.key_presses = input.value(0).toLongLong();
        out->input.mouse_clicks = input.value(1).toLongLong();
        out->input.wheel_notches = input.value(2).toLongLong();
        out->input.mouse_move_px = input.value(3).toLongLong();
    }

    QSqlQuery input_rows(db_);
    input_rows.prepare(QStringLiteral(
        "SELECT hour, key_presses, mouse_clicks, wheel_notches, mouse_move_px "
        "FROM input_hour WHERE day = ? ORDER BY hour"));
    input_rows.addBindValue(day);
    if (!input_rows.exec()) return fail(error, sql_error(input_rows));
    while (input_rows.next()) {
        fennec::domain::ScreenTimeInputRow row;
        row.day = day;
        row.hour = input_rows.value(0).toInt();
        row.stats.key_presses = input_rows.value(1).toLongLong();
        row.stats.mouse_clicks = input_rows.value(2).toLongLong();
        row.stats.wheel_notches = input_rows.value(3).toLongLong();
        row.stats.mouse_move_px = input_rows.value(4).toLongLong();
        out->input_rows.push_back(row);
    }

    QSqlQuery key_heat(db_);
    key_heat.prepare(
        QStringLiteral("SELECT key_code, count FROM key_heat WHERE day = ?"));
    key_heat.addBindValue(day);
    if (!key_heat.exec()) return fail(error, sql_error(key_heat));
    while (key_heat.next()) {
        out->heat.keys[key_heat.value(0).toInt()] = key_heat.value(1).toLongLong();
    }

    QSqlQuery pointer_heat(db_);
    pointer_heat.prepare(
        QStringLiteral("SELECT kind, cell, count FROM pointer_heat WHERE day = ?"));
    pointer_heat.addBindValue(day);
    if (!pointer_heat.exec()) return fail(error, sql_error(pointer_heat));
    while (pointer_heat.next()) {
        const int kind = pointer_heat.value(0).toInt();
        const int cell = pointer_heat.value(1).toInt();
        const qint64 count = pointer_heat.value(2).toLongLong();
        if (kind == 0) {
            out->heat.move_cells[cell] = count;
        } else if (kind == 1) {
            out->heat.click_cells[cell] = count;
        }
    }
    return true;
}

bool SqliteScreenTimeRepository::saveDay(const fennec::domain::ScreenTimeFlushBatch& batch,
                                         QString* error) {
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    if (batch.summary.day.isEmpty()) return fail(error, QStringLiteral("empty day"));

    if (!db_.transaction()) {
        return fail(error, QStringLiteral("begin transaction failed: %1")
                               .arg(db_.lastError().text().trimmed()));
    }

    QSqlQuery app_query(db_);
    if (!app_query.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO app(app_key, exe_path, display_name, last_seen_at_ms) "
            "VALUES(?, ?, ?, ?)"))) {
        db_.rollback();
        return fail(error, sql_error(app_query));
    }
    for (const auto& app : batch.apps) {
        if (app.app_key.isEmpty()) continue;
        app_query.addBindValue(app.app_key);
        app_query.addBindValue(app.exe_path.isNull() ? QStringLiteral("") : app.exe_path);
        app_query.addBindValue(app.display_name.isEmpty() ? app.app_key : app.display_name);
        app_query.addBindValue(app.last_seen_at_ms);
        if (!app_query.exec()) {
            db_.rollback();
            return fail(error, sql_error(app_query));
        }
        app_query.finish();
    }

    QSqlQuery row_query(db_);
    if (!row_query.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO usage_hour(day, hour, app_key, active_ms, launches) "
            "VALUES(?, ?, ?, ?, ?)"))) {
        db_.rollback();
        return fail(error, sql_error(row_query));
    }
    for (const auto& row : batch.rows) {
        const QString day = row.day.isEmpty() ? batch.summary.day : row.day;
        row_query.addBindValue(day);
        row_query.addBindValue(row.hour);
        row_query.addBindValue(row.app_key);
        row_query.addBindValue(row.active_ms);
        row_query.addBindValue(row.launches);
        if (!row_query.exec()) {
            db_.rollback();
            return fail(error, sql_error(row_query));
        }
        row_query.finish();
    }

    QSqlQuery day_query(db_);
    day_query.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO day_stat(day, active_ms, screen_on_ms, unlock_count, "
        "longest_session_ms, launches, first_active_at_ms, last_active_at_ms) "
        "VALUES(?, ?, ?, ?, ?, ?, ?, ?)"));
    day_query.addBindValue(batch.summary.day);
    day_query.addBindValue(batch.summary.active_ms);
    day_query.addBindValue(batch.summary.screen_on_ms);
    day_query.addBindValue(batch.summary.unlock_count);
    day_query.addBindValue(batch.summary.longest_session_ms);
    day_query.addBindValue(batch.summary.launches);
    day_query.addBindValue(batch.summary.first_active_at_ms);
    day_query.addBindValue(batch.summary.last_active_at_ms);
    if (!day_query.exec()) {
        db_.rollback();
        return fail(error, sql_error(day_query));
    }

    QSqlQuery input_day(db_);
    input_day.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO input_day(day, key_presses, mouse_clicks, wheel_notches, "
        "mouse_move_px) VALUES(?, ?, ?, ?, ?)"));
    input_day.addBindValue(batch.summary.day);
    input_day.addBindValue(batch.input.key_presses);
    input_day.addBindValue(batch.input.mouse_clicks);
    input_day.addBindValue(batch.input.wheel_notches);
    input_day.addBindValue(batch.input.mouse_move_px);
    if (!input_day.exec()) {
        db_.rollback();
        return fail(error, sql_error(input_day));
    }

    QSqlQuery input_row(db_);
    input_row.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO input_hour(day, hour, key_presses, mouse_clicks, "
        "wheel_notches, mouse_move_px) VALUES(?, ?, ?, ?, ?, ?)"));
    for (const auto& row : batch.input_rows) {
        input_row.addBindValue(row.day.isEmpty() ? batch.summary.day : row.day);
        input_row.addBindValue(row.hour);
        input_row.addBindValue(row.stats.key_presses);
        input_row.addBindValue(row.stats.mouse_clicks);
        input_row.addBindValue(row.stats.wheel_notches);
        input_row.addBindValue(row.stats.mouse_move_px);
        if (!input_row.exec()) {
            db_.rollback();
            return fail(error, sql_error(input_row));
        }
        input_row.finish();
    }

    QSqlQuery key_row(db_);
    key_row.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO key_heat(day, key_code, count) VALUES(?, ?, ?)"));
    for (const auto& row : batch.key_heat_rows) {
        key_row.addBindValue(row.day.isEmpty() ? batch.summary.day : row.day);
        key_row.addBindValue(row.key_code);
        key_row.addBindValue(row.count);
        if (!key_row.exec()) {
            db_.rollback();
            return fail(error, sql_error(key_row));
        }
        key_row.finish();
    }

    QSqlQuery pointer_row(db_);
    pointer_row.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO pointer_heat(day, kind, cell, count) VALUES(?, ?, ?, ?)"));
    for (const auto& row : batch.pointer_heat_rows) {
        pointer_row.addBindValue(row.day.isEmpty() ? batch.summary.day : row.day);
        pointer_row.addBindValue(row.kind);
        pointer_row.addBindValue(row.cell);
        pointer_row.addBindValue(row.count);
        if (!pointer_row.exec()) {
            db_.rollback();
            return fail(error, sql_error(pointer_row));
        }
        pointer_row.finish();
    }
    if (!db_.commit()) {
        db_.rollback();
        return fail(error, QStringLiteral("commit failed: %1")
                               .arg(db_.lastError().text().trimmed()));
    }
    return true;
}

bool SqliteScreenTimeRepository::loadFired(const QString& day, QSet<QString>* out,
                                           QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("null output"));
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    out->clear();
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("SELECT kind, ref FROM fired WHERE day = ?"));
    query.addBindValue(day);
    if (!query.exec()) return fail(error, sql_error(query));
    while (query.next()) {
        out->insert(query.value(0).toString() + QLatin1Char('|') +
                    query.value(1).toString());
    }
    return true;
}

bool SqliteScreenTimeRepository::addFired(const QString& day, const QString& kind,
                                          const QString& ref, qint64 at_ms,
                                          QString* error) {
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO fired(day, kind, ref, at_ms) VALUES(?, ?, ?, ?)"));
    query.addBindValue(day);
    query.addBindValue(kind);
    query.addBindValue(ref.isNull() ? QStringLiteral("") : ref);
    query.addBindValue(at_ms);
    if (!query.exec()) return fail(error, sql_error(query));
    return true;
}

bool SqliteScreenTimeRepository::clearFired(const QString& day, const QString& kind,
                                            const QString& ref, QString* error) {
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("DELETE FROM fired WHERE day = ? AND kind = ? AND ref = ?"));
    query.addBindValue(day);
    query.addBindValue(kind);
    query.addBindValue(ref.isNull() ? QStringLiteral("") : ref);
    if (!query.exec()) return fail(error, sql_error(query));
    return true;
}

bool SqliteScreenTimeRepository::clearLimitFired(const QString& day,
                                                 const QString& app_key,
                                                 QString* error) {
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "DELETE FROM fired WHERE day = ? AND ref = ? AND (kind = 'limit80' OR kind = 'limit100')"));
    query.addBindValue(day);
    query.addBindValue(app_key);
    if (!query.exec()) return fail(error, sql_error(query));
    return true;
}

bool SqliteScreenTimeRepository::prune(const QDate& today, int retention_days,
                                       QString* error) {
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    if (!today.isValid()) return fail(error, QStringLiteral("invalid date"));
    const int retention = std::max(1, retention_days);
    const QString raw_cutoff = today.addDays(-retention).toString(Qt::ISODate);
    const QString day_cutoff = today.addDays(-730).toString(Qt::ISODate);
    const QString fired_cutoff = today.addDays(-90).toString(Qt::ISODate);

    if (!db_.transaction()) {
        return fail(error, QStringLiteral("begin transaction failed: %1")
                               .arg(db_.lastError().text().trimmed()));
    }
    const struct {
        const char* sql;
        QString cutoff;
    } statements[] = {
        {"DELETE FROM usage_hour WHERE day < ?", raw_cutoff},
        {"DELETE FROM input_hour WHERE day < ?", raw_cutoff},
        {"DELETE FROM key_heat WHERE day < ?", raw_cutoff},
        {"DELETE FROM pointer_heat WHERE day < ?", raw_cutoff},
        {"DELETE FROM day_stat WHERE day < ?", day_cutoff},
        {"DELETE FROM input_day WHERE day < ?", day_cutoff},
        {"DELETE FROM fired WHERE day < ?", fired_cutoff},
    };
    for (const auto& statement : statements) {
        QSqlQuery query(db_);
        query.prepare(QString::fromLatin1(statement.sql));
        query.addBindValue(statement.cutoff);
        if (!query.exec()) {
            db_.rollback();
            return fail(error, sql_error(query));
        }
    }
    if (!db_.commit()) {
        db_.rollback();
        return fail(error, QStringLiteral("commit failed: %1")
                               .arg(db_.lastError().text().trimmed()));
    }
    return true;
}

bool SqliteScreenTimeRepository::clearUsage(QString* error) {
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    if (!db_.transaction()) {
        return fail(error, QStringLiteral("begin transaction failed: %1")
                               .arg(db_.lastError().text().trimmed()));
    }
    for (const QString& table : {QStringLiteral("usage_hour"), QStringLiteral("day_stat"),
                                 QStringLiteral("fired"), QStringLiteral("app"),
                                 QStringLiteral("input_hour"),
                                 QStringLiteral("input_day"),
                                 QStringLiteral("key_heat"),
                                 QStringLiteral("pointer_heat")}) {
        QSqlQuery query(db_);
        if (!query.exec(QStringLiteral("DELETE FROM %1").arg(table))) {
            db_.rollback();
            return fail(error, sql_error(query));
        }
    }
    if (!db_.commit()) {
        db_.rollback();
        return fail(error, QStringLiteral("commit failed: %1")
                               .arg(db_.lastError().text().trimmed()));
    }
    return true;
}

bool SqliteScreenTimeRepository::queryDayRange(
    const QDate& start, const QDate& end,
    QVector<fennec::domain::ScreenTimeDaySummary>* out, QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("null output"));
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    out->clear();
    if (!start.isValid() || !end.isValid() || start > end) return true;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT day, active_ms, screen_on_ms, unlock_count, longest_session_ms, launches, "
        "first_active_at_ms, last_active_at_ms FROM day_stat "
        "WHERE day >= ? AND day <= ? ORDER BY day"));
    query.addBindValue(start.toString(Qt::ISODate));
    query.addBindValue(end.toString(Qt::ISODate));
    if (!query.exec()) return fail(error, sql_error(query));
    while (query.next()) {
        fennec::domain::ScreenTimeDaySummary summary;
        summary.day = query.value(0).toString();
        summary.active_ms = query.value(1).toLongLong();
        summary.screen_on_ms = query.value(2).toLongLong();
        summary.unlock_count = query.value(3).toInt();
        summary.longest_session_ms = query.value(4).toLongLong();
        summary.launches = query.value(5).toInt();
        summary.first_active_at_ms = query.value(6).toLongLong();
        summary.last_active_at_ms = query.value(7).toLongLong();
        out->push_back(summary);
    }
    return true;
}

bool SqliteScreenTimeRepository::queryAppUsage(
    const QDate& start, const QDate& end,
    QVector<fennec::domain::ScreenTimeAppUsage>* out, QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("null output"));
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    out->clear();
    if (!start.isValid() || !end.isValid() || start > end) return true;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT u.app_key, COALESCE(a.display_name, ''), COALESCE(a.exe_path, ''), "
        "SUM(u.active_ms), SUM(u.launches) "
        "FROM usage_hour u LEFT JOIN app a ON a.app_key = u.app_key "
        "WHERE u.day >= ? AND u.day <= ? GROUP BY u.app_key "
        "ORDER BY SUM(u.active_ms) DESC LIMIT 200"));
    query.addBindValue(start.toString(Qt::ISODate));
    query.addBindValue(end.toString(Qt::ISODate));
    if (!query.exec()) return fail(error, sql_error(query));
    while (query.next()) {
        fennec::domain::ScreenTimeAppUsage usage;
        usage.app_key = query.value(0).toString();
        usage.display_name = query.value(1).toString();
        if (usage.display_name.isEmpty()) usage.display_name = usage.app_key;
        usage.exe_path = query.value(2).toString();
        usage.active_ms = query.value(3).toLongLong();
        usage.launches = query.value(4).toInt();
        out->push_back(usage);
    }
    return true;
}

bool SqliteScreenTimeRepository::queryInputRange(
    const QDate& start, const QDate& end,
    QVector<fennec::domain::ScreenTimeInputDay>* out, QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("null output"));
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    out->clear();
    if (!start.isValid() || !end.isValid() || start > end) return true;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT day, key_presses, mouse_clicks, wheel_notches, mouse_move_px "
        "FROM input_day WHERE day >= ? AND day <= ? ORDER BY day"));
    query.addBindValue(start.toString(Qt::ISODate));
    query.addBindValue(end.toString(Qt::ISODate));
    if (!query.exec()) return fail(error, sql_error(query));
    while (query.next()) {
        fennec::domain::ScreenTimeInputDay day;
        day.day = query.value(0).toString();
        day.stats.key_presses = query.value(1).toLongLong();
        day.stats.mouse_clicks = query.value(2).toLongLong();
        day.stats.wheel_notches = query.value(3).toLongLong();
        day.stats.mouse_move_px = query.value(4).toLongLong();
        out->push_back(day);
    }
    return true;
}

bool SqliteScreenTimeRepository::queryHeatRange(const QDate& start, const QDate& end,
                                                fennec::domain::ScreenTimeInputHeat* out,
                                                QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("null output"));
    if (!db_.isOpen()) return fail(error, QStringLiteral("database is not open"));
    *out = fennec::domain::ScreenTimeInputHeat{};
    if (!start.isValid() || !end.isValid() || start > end) return true;

    const QString start_text = start.toString(Qt::ISODate);
    const QString end_text = end.toString(Qt::ISODate);

    QSqlQuery keys(db_);
    keys.prepare(QStringLiteral(
        "SELECT key_code, SUM(count) FROM key_heat WHERE day >= ? AND day <= ? "
        "GROUP BY key_code"));
    keys.addBindValue(start_text);
    keys.addBindValue(end_text);
    if (!keys.exec()) return fail(error, sql_error(keys));
    while (keys.next()) {
        out->keys[keys.value(0).toInt()] = keys.value(1).toLongLong();
    }

    QSqlQuery cells(db_);
    cells.prepare(QStringLiteral(
        "SELECT kind, cell, SUM(count) FROM pointer_heat WHERE day >= ? AND day <= ? "
        "GROUP BY kind, cell"));
    cells.addBindValue(start_text);
    cells.addBindValue(end_text);
    if (!cells.exec()) return fail(error, sql_error(cells));
    while (cells.next()) {
        const int kind = cells.value(0).toInt();
        const int cell = cells.value(1).toInt();
        const qint64 count = cells.value(2).toLongLong();
        if (kind == 0) {
            out->move_cells[cell] = count;
        } else if (kind == 1) {
            out->click_cells[cell] = count;
        }
    }
    return true;
}

}  // namespace fennec::host