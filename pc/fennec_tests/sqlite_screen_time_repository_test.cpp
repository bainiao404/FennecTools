#include "doctest/doctest.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "fennec/domain/screen_time/screen_time_model.h"
#include "fennec/host/screen_time/sqlite_screen_time_repository.h"

using namespace fennec::domain;
using fennec::host::SqliteScreenTimeRepository;

namespace {

ScreenTimeFlushBatch batch_for(const QString& day, const QString& app_key,
                               qint64 active_ms, int hour = 10) {
    ScreenTimeFlushBatch batch;
    batch.summary.day = day;
    batch.summary.active_ms = active_ms;
    batch.summary.screen_on_ms = active_ms + 1000;
    batch.summary.unlock_count = 2;
    batch.summary.longest_session_ms = active_ms;
    batch.summary.launches = 1;
    batch.summary.first_active_at_ms = 1000;
    batch.summary.last_active_at_ms = 2000;

    ScreenTimeUsageRow row;
    row.day = day;
    row.hour = hour;
    row.app_key = app_key;
    row.active_ms = active_ms;
    row.launches = 1;
    batch.rows.push_back(row);

    ScreenTimeAppInfo info;
    info.app_key = app_key;
    info.display_name = app_key;
    info.exe_path = app_key;
    info.last_seen_at_ms = 2000;
    batch.apps.push_back(info);

    batch.input.key_presses = 11;
    batch.input.mouse_clicks = 5;
    batch.input.wheel_notches = 2;
    batch.input.mouse_move_px = 345;
    ScreenTimeInputRow input_row;
    input_row.day = day;
    input_row.hour = hour;
    input_row.stats = batch.input;
    batch.input_rows.push_back(input_row);

    ScreenTimeKeyHeatRow key_row;
    key_row.day = day;
    key_row.key_code = 0x41;
    key_row.count = 4;
    batch.key_heat_rows.push_back(key_row);
    key_row.key_code = kScreenTimeNumpadEnterCode;
    key_row.count = 1;
    batch.key_heat_rows.push_back(key_row);

    ScreenTimePointerHeatRow pointer_row;
    pointer_row.day = day;
    pointer_row.kind = 0;
    pointer_row.cell = 100;
    pointer_row.count = 7;
    batch.pointer_heat_rows.push_back(pointer_row);
    pointer_row.kind = 1;
    pointer_row.cell = 200;
    pointer_row.count = 2;
    batch.pointer_heat_rows.push_back(pointer_row);
    return batch;
}

}  // namespace

TEST_SUITE("sqlite_screen_time") {
    TEST_CASE("creates schema and round-trips an absolute day snapshot") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString path = QDir(dir.path()).filePath(QStringLiteral("screen_time.db"));
        SqliteScreenTimeRepository repo(path);
        QString error;
        REQUIRE(repo.open(&error));
        CHECK(error.isEmpty());
        CHECK(repo.isOpen());
        CHECK(QFile::exists(path));

        auto batch = batch_for(QStringLiteral("2026-11-30"),
                               QStringLiteral("c:\\apps\\chrome.exe"), 5000);
        REQUIRE(repo.saveDay(batch, &error));
        ScreenTimeLoadResult loaded;
        REQUIRE(repo.loadDay(QStringLiteral("2026-11-30"), &loaded, &error));
        CHECK(loaded.summary.active_ms == 5000);
        CHECK(loaded.summary.screen_on_ms == 6000);
        CHECK(loaded.summary.unlock_count == 2);
        REQUIRE(loaded.rows.size() == 1);
        CHECK(loaded.rows[0].app_key == QStringLiteral("c:\\apps\\chrome.exe"));
        CHECK(loaded.rows[0].active_ms == 5000);
        REQUIRE(loaded.apps.size() == 1);
        CHECK(loaded.apps[0].display_name == QStringLiteral("c:\\apps\\chrome.exe"));

        // Absolute UPSERT: a second smaller snapshot must replace, not add.
        auto second = batch_for(QStringLiteral("2026-11-30"),
                                QStringLiteral("c:\\apps\\chrome.exe"), 1000);
        REQUIRE(repo.saveDay(second, &error));
        REQUIRE(repo.loadDay(QStringLiteral("2026-11-30"), &loaded, &error));
        CHECK(loaded.summary.active_ms == 1000);
        REQUIRE(loaded.rows.size() == 1);
        CHECK(loaded.rows[0].active_ms == 1000);
    }

    TEST_CASE("query ranges and weekly app aggregation") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        SqliteScreenTimeRepository repo(
            QDir(dir.path()).filePath(QStringLiteral("screen_time.db")));
        QString error;
        REQUIRE(repo.open(&error));
        REQUIRE(repo.saveDay(batch_for(QStringLiteral("2026-11-24"),
                                       QStringLiteral("a.exe"), 1000, 9), &error));
        auto day25 = batch_for(QStringLiteral("2026-11-25"), QStringLiteral("a.exe"),
                               2000, 9);
        ScreenTimeUsageRow b_row;
        b_row.day = QStringLiteral("2026-11-25");
        b_row.hour = 11;
        b_row.app_key = QStringLiteral("b.exe");
        b_row.active_ms = 500;
        b_row.launches = 1;
        day25.rows.push_back(b_row);
        ScreenTimeAppInfo b_info;
        b_info.app_key = QStringLiteral("b.exe");
        b_info.display_name = QStringLiteral("b.exe");
        b_info.exe_path = QStringLiteral("b.exe");
        b_info.last_seen_at_ms = 2000;
        day25.apps.push_back(b_info);
        day25.summary.active_ms = 2500;
        day25.summary.screen_on_ms = 3500;
        day25.summary.launches = 2;
        REQUIRE(repo.saveDay(day25, &error));

        QVector<ScreenTimeDaySummary> days;
        REQUIRE(repo.queryDayRange(QDate(2026, 11, 24), QDate(2026, 11, 25), &days,
                                   &error));
        REQUIRE(days.size() == 2);
        CHECK(days[0].day == QStringLiteral("2026-11-24"));
        CHECK(days[0].active_ms == 1000);
        CHECK(days[1].active_ms == 2500);

        QVector<ScreenTimeAppUsage> apps;
        REQUIRE(repo.queryAppUsage(QDate(2026, 11, 24), QDate(2026, 11, 25), &apps,
                                   &error));
        REQUIRE(apps.size() == 2);
        CHECK(apps[0].app_key == QStringLiteral("a.exe"));
        CHECK(apps[0].active_ms == 3000);
        CHECK(apps[1].app_key == QStringLiteral("b.exe"));
        CHECK(apps[1].active_ms == 500);
    }

    TEST_CASE("fired markers and limit reset") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        SqliteScreenTimeRepository repo(
            QDir(dir.path()).filePath(QStringLiteral("screen_time.db")));
        QString error;
        REQUIRE(repo.open(&error));
        REQUIRE(repo.addFired(QStringLiteral("2026-11-30"), QStringLiteral("limit80"),
                              QStringLiteral("a.exe"), 100, &error));
        REQUIRE(repo.addFired(QStringLiteral("2026-11-30"), QStringLiteral("goal"),
                              QString(), 200, &error));
        QSet<QString> fired;
        REQUIRE(repo.loadFired(QStringLiteral("2026-11-30"), &fired, &error));
        CHECK(fired.contains(QStringLiteral("limit80|a.exe")));
        CHECK(fired.contains(QStringLiteral("goal|")));
        REQUIRE(repo.clearLimitFired(QStringLiteral("2026-11-30"),
                                     QStringLiteral("a.exe"), &error));
        REQUIRE(repo.loadFired(QStringLiteral("2026-11-30"), &fired, &error));
        CHECK(!fired.contains(QStringLiteral("limit80|a.exe")));
        CHECK(fired.contains(QStringLiteral("goal|")));
    }

    TEST_CASE("input stats round-trip and range query") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        SqliteScreenTimeRepository repo(
            QDir(dir.path()).filePath(QStringLiteral("screen_time.db")));
        QString error;
        REQUIRE(repo.open(&error));
        REQUIRE(repo.saveDay(batch_for(QStringLiteral("2026-11-29"),
                                       QStringLiteral("a.exe"), 1000), &error));
        REQUIRE(repo.saveDay(batch_for(QStringLiteral("2026-11-30"),
                                       QStringLiteral("a.exe"), 2000), &error));

        ScreenTimeLoadResult loaded;
        REQUIRE(repo.loadDay(QStringLiteral("2026-11-30"), &loaded, &error));
        CHECK(loaded.input.key_presses == 11);
        CHECK(loaded.input.mouse_clicks == 5);
        CHECK(loaded.input.wheel_notches == 2);
        CHECK(loaded.input.mouse_move_px == 345);
        REQUIRE(loaded.input_rows.size() == 1);
        CHECK(loaded.input_rows[0].day == QStringLiteral("2026-11-30"));
        CHECK(loaded.input_rows[0].stats.key_presses == 11);

        CHECK(loaded.heat.keys.value(0x41) == 4);
        CHECK(loaded.heat.keys.value(kScreenTimeNumpadEnterCode) == 1);
        CHECK(loaded.heat.move_cells.value(100) == 7);
        CHECK(loaded.heat.click_cells.value(200) == 2);

        QVector<ScreenTimeInputDay> days;
        REQUIRE(repo.queryInputRange(QDate(2026, 11, 29), QDate(2026, 11, 30), &days,
                                     &error));
        REQUIRE(days.size() == 2);
        CHECK(days[0].stats.key_presses == 11);
        CHECK(days[1].stats.mouse_move_px == 345);

        ScreenTimeInputHeat heat;
        REQUIRE(repo.queryHeatRange(QDate(2026, 11, 29), QDate(2026, 11, 30), &heat,
                                    &error));
        CHECK(heat.keys.value(0x41) == 8);  // aggregated over both days
        CHECK(heat.keys.value(kScreenTimeNumpadEnterCode) == 2);
        CHECK(heat.move_cells.value(100) == 14);
        CHECK(heat.click_cells.value(200) == 4);
        CHECK(heat.key_total() == 10);
    }

    TEST_CASE("schema v2 database is upgraded in place and keeps input history") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString path = QDir(dir.path()).filePath(QStringLiteral("screen_time.db"));
        QString error;
        {
            SqliteScreenTimeRepository repo(path);
            REQUIRE(repo.open(&error));
            REQUIRE(repo.saveDay(batch_for(QStringLiteral("2026-11-30"),
                                           QStringLiteral("a.exe"), 2000), &error));
        }
        {
            // Simulate a 0.44.0 beta database: v2 without the heatmap tables.
            const QString connection = QStringLiteral("fennec_screen_time_migrate_test");
            {
                auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
                db.setDatabaseName(path);
                REQUIRE(db.open());
                QSqlQuery query(db);
                REQUIRE(query.exec(QStringLiteral("DROP TABLE key_heat")));
                REQUIRE(query.exec(QStringLiteral("DROP TABLE pointer_heat")));
                REQUIRE(query.exec(QStringLiteral("PRAGMA user_version=2")));
                db.close();
            }
            QSqlDatabase::removeDatabase(connection);
        }
        {
            SqliteScreenTimeRepository repo(path);
            REQUIRE(repo.open(&error));
            ScreenTimeLoadResult loaded;
            REQUIRE(repo.loadDay(QStringLiteral("2026-11-30"), &loaded, &error));
            CHECK(loaded.input.key_presses == 11);  // old rows preserved
            ScreenTimeInputHeat heat;
            REQUIRE(repo.queryHeatRange(QDate(2026, 11, 30), QDate(2026, 11, 30), &heat,
                                        &error));
            CHECK(heat.empty());  // recreated tables, no heat rows yet
            auto batch = batch_for(QStringLiteral("2026-11-30"),
                                   QStringLiteral("a.exe"), 2000);
            REQUIRE(repo.saveDay(batch, &error));
            REQUIRE(repo.queryHeatRange(QDate(2026, 11, 30), QDate(2026, 11, 30), &heat,
                                        &error));
            CHECK(heat.keys.value(0x41) == 4);
        }
    }

    TEST_CASE("schema v3 pointer cells migrate to the 128x72 grid") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString path = QDir(dir.path()).filePath(QStringLiteral("screen_time.db"));
        QString error;
        {
            SqliteScreenTimeRepository repo(path);
            REQUIRE(repo.open(&error));
            REQUIRE(repo.saveDay(batch_for(QStringLiteral("2026-11-30"),
                                           QStringLiteral("a.exe"), 2000), &error));
        }
        {
            // Simulate the 0.44.0 beta v3 layout: cells 100/200 on a 64x36 grid.
            const QString connection = QStringLiteral("fennec_screen_time_v3_migrate_test");
            {
                auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
                db.setDatabaseName(path);
                REQUIRE(db.open());
                QSqlQuery query(db);
                REQUIRE(query.exec(QStringLiteral("PRAGMA user_version=3")));
                db.close();
            }
            QSqlDatabase::removeDatabase(connection);
        }
        {
            SqliteScreenTimeRepository repo(path);
            REQUIRE(repo.open(&error));
            ScreenTimeInputHeat heat;
            REQUIRE(repo.queryHeatRange(QDate(2026, 11, 30), QDate(2026, 11, 30), &heat,
                                        &error));
            // old (row 1, col 36) -> new (row 2, col 72) = 328
            CHECK(heat.move_cells.value(328) == 7);
            CHECK(!heat.move_cells.contains(100));
            // old (row 3, col 8) -> new (row 6, col 16) = 784
            CHECK(heat.click_cells.value(784) == 2);
            CHECK(!heat.click_cells.contains(200));
        }
        {
            const QString connection = QStringLiteral("fennec_screen_time_v4_check");
            {
                auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
                db.setDatabaseName(path);
                REQUIRE(db.open());
                QSqlQuery query(db);
                REQUIRE(query.exec(QStringLiteral("PRAGMA user_version")));
                REQUIRE(query.next());
                CHECK(query.value(0).toInt() == 4);
                db.close();
            }
            QSqlDatabase::removeDatabase(connection);
        }
    }

    TEST_CASE("prune keeps recent rows and clearUsage empties history") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        SqliteScreenTimeRepository repo(
            QDir(dir.path()).filePath(QStringLiteral("screen_time.db")));
        QString error;
        REQUIRE(repo.open(&error));
        const QDate today(2026, 11, 30);
        const QString old100 = today.addDays(-100).toString(Qt::ISODate);
        const QString old800 = today.addDays(-800).toString(Qt::ISODate);
        const QString recent = today.addDays(-10).toString(Qt::ISODate);
        REQUIRE(repo.saveDay(batch_for(old100, QStringLiteral("old.exe"), 100), &error));
        REQUIRE(repo.saveDay(batch_for(old800, QStringLiteral("ancient.exe"), 200),
                             &error));
        REQUIRE(repo.saveDay(batch_for(recent, QStringLiteral("new.exe"), 300), &error));
        REQUIRE(repo.prune(today, 90, &error));

        ScreenTimeInputHeat heat;
        REQUIRE(repo.queryHeatRange(today.addDays(-900), today, &heat, &error));
        CHECK(heat.keys.value(0x41) == 4);  // only the recent raw day survives

        // Raw usage is pruned after 90 days, but day summaries live for 730 days.
        QVector<ScreenTimeDaySummary> days;
        REQUIRE(repo.queryDayRange(today.addDays(-900), today, &days, &error));
        REQUIRE(days.size() == 2);
        CHECK(days[0].day == old100);
        CHECK(days[1].day == recent);

        ScreenTimeLoadResult old_loaded;
        REQUIRE(repo.loadDay(old100, &old_loaded, &error));
        CHECK(old_loaded.rows.isEmpty());
        CHECK(old_loaded.summary.active_ms == 100);
        ScreenTimeLoadResult ancient_loaded;
        REQUIRE(repo.loadDay(old800, &ancient_loaded, &error));
        CHECK(ancient_loaded.summary.active_ms == 0);

        REQUIRE(repo.clearUsage(&error));
        REQUIRE(repo.queryDayRange(today.addDays(-900), today, &days, &error));
        CHECK(days.isEmpty());
        ScreenTimeLoadResult loaded;
        REQUIRE(repo.loadDay(recent, &loaded, &error));
        CHECK(loaded.rows.isEmpty());
        CHECK(loaded.apps.isEmpty());
        QVector<ScreenTimeInputDay> input_days;
        REQUIRE(repo.queryInputRange(today.addDays(-900), today, &input_days, &error));
        CHECK(input_days.isEmpty());
        REQUIRE(repo.queryHeatRange(today.addDays(-900), today, &heat, &error));
        CHECK(heat.empty());
    }

    TEST_CASE("corrupt database is renamed and recreated") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString path = QDir(dir.path()).filePath(QStringLiteral("screen_time.db"));
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("this is not a sqlite database");
        file.close();

        SqliteScreenTimeRepository repo(path);
        QString error;
        CHECK(repo.open(&error));
        CHECK(QFile::exists(path));
        const auto bad_files =
            QDir(dir.path()).entryList({QStringLiteral("screen_time.db.bad-*")},
                                       QDir::Files);
        CHECK(bad_files.size() == 1);
    }
}