// SQLite persistence for screen-time usage (0.44.0). One connection owned by the
// main/host thread; writes are absolute UPSERTs of the tracker's dirty rows plus the
// day summary in one transaction. Schema v3 adds heatmaps; v4 doubles the pointer
// grid to 128x72 and migrates old cells in place.
#pragma once

#include <QDate>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::host {

class SqliteScreenTimeRepository {
public:
    explicit SqliteScreenTimeRepository(QString database_path);
    ~SqliteScreenTimeRepository();

    SqliteScreenTimeRepository(const SqliteScreenTimeRepository&) = delete;
    SqliteScreenTimeRepository& operator=(const SqliteScreenTimeRepository&) = delete;

    // Opens/creates the database. On corruption the file is renamed to
    // `screen_time.db.bad-<timestamp>` and an empty database is recreated once.
    bool open(QString* error = nullptr);
    [[nodiscard]] bool isOpen() const { return db_.isOpen(); }
    [[nodiscard]] QString databasePath() const { return database_path_; }
    [[nodiscard]] QString lastError() const { return last_error_; }

    bool loadDay(const QString& day, fennec::domain::ScreenTimeLoadResult* out,
                 QString* error = nullptr);
    bool saveDay(const fennec::domain::ScreenTimeFlushBatch& batch, QString* error = nullptr);

    bool loadFired(const QString& day, QSet<QString>* out, QString* error = nullptr);
    bool addFired(const QString& day, const QString& kind, const QString& ref,
                  qint64 at_ms, QString* error = nullptr);
    bool clearLimitFired(const QString& day, const QString& app_key,
                         QString* error = nullptr);
    bool clearFired(const QString& day, const QString& kind, const QString& ref,
                    QString* error = nullptr);

    // Deletes raw details older than retention_days, day summaries older than 730
    // days and fired markers older than 90 days.
    bool prune(const QDate& today, int retention_days, QString* error = nullptr);
    bool clearUsage(QString* error = nullptr);

    bool queryDayRange(const QDate& start, const QDate& end,
                       QVector<fennec::domain::ScreenTimeDaySummary>* out,
                       QString* error = nullptr);
    bool queryAppUsage(const QDate& start, const QDate& end,
                       QVector<fennec::domain::ScreenTimeAppUsage>* out,
                       QString* error = nullptr);
    bool queryInputRange(const QDate& start, const QDate& end,
                         QVector<fennec::domain::ScreenTimeInputDay>* out,
                         QString* error = nullptr);
    // Aggregates per-key presses and 128x72 pointer cells over [start, end].
    bool queryHeatRange(const QDate& start, const QDate& end,
                        fennec::domain::ScreenTimeInputHeat* out,
                        QString* error = nullptr);

private:
    bool openOnce(QString* error, bool* corrupt);
    bool createSchema(QString* error);
    void closeDatabase();
    bool fail(QString* error, const QString& message);

    QString database_path_;
    QString connection_name_;
    QString last_error_;
    QSqlDatabase db_;
};

}  // namespace fennec::host