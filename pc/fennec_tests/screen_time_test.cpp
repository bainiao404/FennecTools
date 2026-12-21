#include "doctest/doctest.h"

#include <QDate>
#include <QDateTime>
#include <QSet>
#include <QTime>

#include "fennec/domain/screen_time/screen_time_break_evaluator.h"
#include "fennec/domain/screen_time/screen_time_limit_evaluator.h"
#include "fennec/domain/screen_time/screen_time_model.h"
#include "fennec/domain/screen_time/screen_time_tracker.h"

using namespace fennec::domain;

namespace {

const QDateTime kBase(QDate(2026, 11, 30), QTime(10, 0));
const QString kDay = QStringLiteral("2026-11-30");

ScreenTimeSample sample(qint64 tick_ms, const QString& app, qint64 idle_ms = 0,
                        bool locked = false, bool display_on = true,
                        bool session_active = true) {
    ScreenTimeSample s;
    s.monotonic_ms = tick_ms;
    s.wall_ms = kBase.toMSecsSinceEpoch() + tick_ms;
    s.day = kDay;
    s.app_key = app;
    s.display_name = app;
    s.exe_path = app;
    s.idle_ms = idle_ms;
    s.locked = locked;
    s.display_on = display_on;
    s.session_active = session_active;
    return s;
}

ScreenTimeTracker make_tracker(int idle_seconds = 300) {
    ScreenTimeTracker tracker;
    ScreenTimeConfig config;
    config.enabled = true;
    config.idle_seconds = idle_seconds;
    tracker.set_config(config);
    tracker.start_day(kDay);
    return tracker;
}

}  // namespace

TEST_SUITE("screen_time") {
    TEST_CASE("quiet-hours window supports overnight and half-open boundaries") {
        CHECK(screen_time_quiet_window_active(QStringLiteral("23:00"),
                                              QStringLiteral("07:00"),
                                              QTime(23, 30)));
        CHECK(screen_time_quiet_window_active(QStringLiteral("23:00"),
                                              QStringLiteral("07:00"),
                                              QTime(0, 30)));
        CHECK(screen_time_quiet_window_active(QStringLiteral("23:00"),
                                              QStringLiteral("07:00"),
                                              QTime(6, 59)));
        CHECK(!screen_time_quiet_window_active(QStringLiteral("23:00"),
                                               QStringLiteral("07:00"),
                                               QTime(7, 0)));
        CHECK(!screen_time_quiet_window_active(QStringLiteral("23:00"),
                                               QStringLiteral("07:00"),
                                               QTime(12, 0)));
        CHECK(screen_time_quiet_window_active(QStringLiteral("09:00"),
                                              QStringLiteral("10:00"),
                                              QTime(9, 0)));
        CHECK(!screen_time_quiet_window_active(QStringLiteral("09:00"),
                                               QStringLiteral("10:00"),
                                               QTime(10, 0)));
        CHECK(!screen_time_quiet_window_active(QStringLiteral("09:00"),
                                               QStringLiteral("09:00"),
                                               QTime(9, 0)));
        CHECK(!screen_time_quiet_window_active(QStringLiteral("bad"),
                                               QStringLiteral("10:00"),
                                               QTime(9, 0)));
    }

    TEST_CASE("input stats bucket by hour and survive flush/load") {
        auto tracker = make_tracker();
        ScreenTimeInputStats first;
        first.key_presses = 3;
        first.mouse_clicks = 2;
        first.wheel_notches = 1;
        first.mouse_move_px = 100;
        tracker.add_input(10, first);
        ScreenTimeInputStats second;
        second.key_presses = 1;
        second.mouse_clicks = 4;
        tracker.add_input(11, second);

        const auto snap = tracker.snapshot();
        CHECK(snap.input.key_presses == 4);
        CHECK(snap.input.mouse_clicks == 6);
        CHECK(snap.input.wheel_notches == 1);
        CHECK(snap.input.mouse_move_px == 100);
        CHECK(snap.input_hourly[10].key_presses == 3);
        CHECK(snap.input_hourly[11].mouse_clicks == 4);

        auto batch = tracker.take_flush_batch();
        CHECK(batch.input.key_presses == 4);
        REQUIRE(batch.input_rows.size() == 2);

        ScreenTimeLoadResult loaded;
        loaded.summary.day = kDay;
        loaded.input = batch.input;
        loaded.input_rows = batch.input_rows;
        ScreenTimeTracker restored;
        restored.load(loaded);
        const auto restored_snap = restored.snapshot();
        CHECK(restored_snap.input.key_presses == 4);
        CHECK(restored_snap.input_hourly[11].mouse_clicks == 4);

        restored.start_day(QStringLiteral("2026-12-01"));
        CHECK(restored.snapshot().input.empty());
    }

    TEST_CASE("heatmap cells map the virtual desktop and reject out-of-range points") {
        CHECK(screen_time_heat_cell(0, 0, 0, 0, 1920, 1080) == 0);
        CHECK(screen_time_heat_cell(1919, 1079, 0, 0, 1920, 1080) ==
              kScreenTimeHeatCells - 1);
        CHECK(screen_time_heat_cell(960, 540, 0, 0, 1920, 1080) ==
              (kScreenTimeHeatRows / 2) * kScreenTimeHeatCols + kScreenTimeHeatCols / 2);
        CHECK(screen_time_heat_cell(1920, 0, 0, 0, 1920, 1080) == -1);
        CHECK(screen_time_heat_cell(-1, 0, 0, 0, 1920, 1080) == -1);
        CHECK(screen_time_heat_cell(0, 1080, 0, 0, 1920, 1080) == -1);
        CHECK(screen_time_heat_cell(10, 10, 0, 0, 0, 1080) == -1);
        // Negative virtual-desktop origins (monitor left/above the primary).
        CHECK(screen_time_heat_cell(0, -100, -100, -200, 400, 400) ==
              18 * kScreenTimeHeatCols + 32);
        CHECK(screen_time_heat_cell(-101, -100, -100, -200, 400, 400) == -1);
    }

    TEST_CASE("key and pointer heat accumulate, flush dirty rows and reset daily") {
        auto tracker = make_tracker();
        ScreenTimeInputHeat delta;
        delta.keys[0x41] = 5;                        // A
        delta.keys[kScreenTimeNumpadEnterCode] = 2;  // numpad Enter
        delta.keys[-1] = 9;                          // ignored
        delta.move_cells[100] = 3;
        delta.click_cells[200] = 1;
        delta.click_cells[kScreenTimeHeatCells] = 9;  // ignored
        tracker.add_input_heat(delta);

        const auto snap = tracker.snapshot();
        CHECK(snap.heat.keys.value(0x41) == 5);
        CHECK(snap.heat.keys.value(kScreenTimeNumpadEnterCode) == 2);
        CHECK(!snap.heat.keys.contains(-1));
        CHECK(snap.heat.key_total() == 7);
        CHECK(snap.heat.move_cells.value(100) == 3);
        CHECK(snap.heat.click_cells.value(200) == 1);
        CHECK(!snap.heat.click_cells.contains(kScreenTimeHeatCells));

        auto batch = tracker.take_flush_batch();
        REQUIRE(batch.key_heat_rows.size() == 2);
        REQUIRE(batch.pointer_heat_rows.size() == 2);
        const auto find_pointer = [&](int kind, int cell) -> qint64 {
            for (const auto& row : batch.pointer_heat_rows) {
                if (row.kind == kind && row.cell == cell) return row.count;
            }
            return -1;
        };
        CHECK(find_pointer(0, 100) == 3);
        CHECK(find_pointer(1, 200) == 1);

        // Dirty sets were cleared; a no-change flush writes nothing.
        CHECK(tracker.take_flush_batch().key_heat_rows.isEmpty());
        CHECK(tracker.take_flush_batch().pointer_heat_rows.isEmpty());

        ScreenTimeInputHeat more;
        more.keys[0x41] = 3;
        tracker.add_input_heat(more);
        batch = tracker.take_flush_batch();
        REQUIRE(batch.key_heat_rows.size() == 1);
        CHECK(batch.key_heat_rows[0].count == 8);  // absolute snapshot, not delta

        ScreenTimeLoadResult loaded;
        loaded.summary.day = kDay;
        loaded.heat = tracker.snapshot().heat;
        ScreenTimeTracker restored;
        restored.load(loaded);
        CHECK(restored.snapshot().heat.keys.value(0x41) == 8);
        // Loaded counts are not dirty again.
        CHECK(restored.take_flush_batch().key_heat_rows.isEmpty());
        restored.start_day(QStringLiteral("2026-12-01"));
        CHECK(restored.snapshot().heat.empty());
    }

    TEST_CASE("tracks the current app's uninterrupted active run") {
        auto tracker = make_tracker();
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        tracker.tick(sample(2000, "a"));
        auto snap = tracker.snapshot();
        CHECK(snap.current_app_key == QStringLiteral("a"));
        CHECK(snap.current_app_ms == 2000);

        // Switching apps starts the new run at the interval length.
        tracker.tick(sample(3000, "b"));
        snap = tracker.snapshot();
        CHECK(snap.current_app_key == QStringLiteral("b"));
        CHECK(snap.current_app_ms == 1000);

        // Idle breaks the run and clears the current app.
        tracker.tick(sample(4000, "b", 301000));
        snap = tracker.snapshot();
        CHECK(snap.current_app_ms == 0);
        CHECK(snap.current_app_key.isEmpty());

        // Resuming starts a new run.
        tracker.tick(sample(5000, "b"));
        snap = tracker.snapshot();
        CHECK(snap.current_app_key == QStringLiteral("b"));
        CHECK(snap.current_app_ms == 1000);
    }

    TEST_CASE("continuous-use reminder fires once per uninterrupted run") {
        ScreenTimeBreakEvaluator evaluator;
        ScreenTimeBreakEvaluator::State state;
        ScreenTimeToday today;
        today.state = ScreenTimeState::Tracking;
        today.current_app_key = QStringLiteral("C:/Apps/Code.EXE");
        today.current_app_ms = 29 * 60 * 1000;
        const QVector<ScreenTimeBreakReminder> rules = {
            {QStringLiteral("c:/apps/code.exe"), QStringLiteral("VS Code"), 30},
        };

        CHECK(!evaluator.evaluate(today, rules, &state).has_value());
        today.current_app_ms = 30 * 60 * 1000;
        const auto notice = evaluator.evaluate(today, rules, &state);
        REQUIRE(notice.has_value());
        CHECK(notice->kind == ScreenTimeNoticeKind::BreakReminder);
        CHECK(notice->app_name == QStringLiteral("VS Code"));
        CHECK(notice->used_ms == 30 * 60 * 1000);
        CHECK(notice->limit_ms == 30 * 60 * 1000);
        CHECK(!evaluator.evaluate(today, rules, &state).has_value());
        today.current_app_ms = 45 * 60 * 1000;
        CHECK(!evaluator.evaluate(today, rules, &state).has_value());

        // A different app starts a new run; switching back with a fresh run can fire again.
        today.current_app_key = QStringLiteral("c:/apps/chrome.exe");
        today.current_app_ms = 5 * 60 * 1000;
        CHECK(!evaluator.evaluate(today, rules, &state).has_value());
        today.current_app_key = QStringLiteral("c:/apps/code.exe");
        today.current_app_ms = 30 * 60 * 1000;
        CHECK(evaluator.evaluate(today, rules, &state).has_value());

        // Idle/pause resets state.
        today.state = ScreenTimeState::Idle;
        today.current_app_ms = 0;
        CHECK(!evaluator.evaluate(today, rules, &state).has_value());
        today.state = ScreenTimeState::Tracking;
        today.current_app_ms = 1000;
        CHECK(!evaluator.evaluate(today, rules, &state).has_value());
        today.current_app_ms = 30 * 60 * 1000;
        CHECK(evaluator.evaluate(today, rules, &state).has_value());

        // No rule = feature off.
        state = ScreenTimeBreakEvaluator::State{};
        CHECK(!evaluator.evaluate(today, {}, &state).has_value());
    }

    TEST_CASE("normalizes app keys for limits and history") {
        CHECK(normalize_screen_time_app_key(QStringLiteral("C:/Program Files/App.EXE")) ==
              QStringLiteral("c:\\program files\\app.exe"));
        CHECK(normalize_screen_time_app_key(QStringLiteral("shell:desktop")) ==
              QStringLiteral("shell:desktop"));
        CHECK(normalize_screen_time_app_key(QStringLiteral(" C:\\Temp\\a.exe ")) ==
              QStringLiteral("c:\\temp\\a.exe"));
    }

    TEST_CASE("accumulates active time, app ranking and launches") {
        auto tracker = make_tracker();
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        tracker.tick(sample(2000, "a"));
        tracker.tick(sample(3000, "b"));
        const auto snap = tracker.snapshot();
        CHECK(snap.summary.day == kDay);
        CHECK(snap.summary.active_ms == 3000);
        CHECK(snap.summary.screen_on_ms == 3000);
        CHECK(snap.summary.launches == 2);
        REQUIRE(snap.apps.size() == 2);
        CHECK(snap.apps[0].app_key == QStringLiteral("a"));
        CHECK(snap.apps[0].active_ms == 2000);
        CHECK(snap.apps[1].app_key == QStringLiteral("b"));
        CHECK(snap.apps[1].active_ms == 1000);
        CHECK(snap.hourly_ms[10] == 3000);
    }

    TEST_CASE("idle threshold pauses active but keeps screen-on time") {
        auto tracker = make_tracker(30);
        tracker.tick(sample(0, "a", 0));
        for (int i = 1; i <= 30; ++i) {
            tracker.tick(sample(i * 1000LL, "a", i * 1000LL));
        }
        CHECK(tracker.snapshot().summary.active_ms == 30000);
        CHECK(tracker.snapshot().summary.screen_on_ms == 30000);
        tracker.tick(sample(31000, "a", 31000));
        CHECK(tracker.snapshot().summary.active_ms == 30000);
        CHECK(tracker.snapshot().summary.screen_on_ms == 31000);
        CHECK(tracker.snapshot().state == ScreenTimeState::Idle);
        tracker.tick(sample(32000, "a", 32000));
        CHECK(tracker.snapshot().summary.active_ms == 30000);
        tracker.tick(sample(33000, "a", 0));
        CHECK(tracker.snapshot().summary.active_ms == 31000);
        CHECK(tracker.snapshot().summary.screen_on_ms == 33000);
        CHECK(tracker.snapshot().summary.launches == 2);  // resumed after idle
    }

    TEST_CASE("lock pauses both counters and counts one unlock") {
        auto tracker = make_tracker();
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        tracker.tick(sample(2000, "a", 0, true));
        tracker.tick(sample(3000, "a", 0, true));
        // locked at t=2000/3000, unlocked at t=4000
        tracker.tick(sample(4000, "a"));
        tracker.tick(sample(5000, "a"));
        const auto snap = tracker.snapshot();
        CHECK(snap.summary.active_ms == 3000);
        CHECK(snap.summary.screen_on_ms == 3000);
        CHECK(snap.summary.unlock_count == 1);
    }

    TEST_CASE("display-off and inactive session pause accumulation") {
        auto tracker = make_tracker();
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        tracker.tick(sample(2000, "a", 0, false, false));
        tracker.tick(sample(3000, "a", 0, false, true, false));
        CHECK(tracker.snapshot().summary.screen_on_ms == 1000);
        CHECK(tracker.snapshot().summary.active_ms == 1000);
        tracker.tick(sample(4000, "a"));
        CHECK(tracker.snapshot().summary.active_ms == 2000);
    }

    TEST_CASE("long tick gaps are discarded") {
        auto tracker = make_tracker();
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        tracker.tick(sample(8000, "a"));
        CHECK(tracker.snapshot().summary.active_ms == 1000);
        CHECK(tracker.snapshot().summary.screen_on_ms == 1000);
    }

    TEST_CASE("midnight flush keeps the old day and starts a new one") {
        auto tracker = make_tracker();
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        auto old = tracker.take_flush_batch();
        CHECK(old.summary.day == kDay);
        CHECK(old.summary.active_ms == 1000);
        REQUIRE(old.rows.size() == 1);
        CHECK(old.rows[0].day == kDay);
        CHECK(old.rows[0].app_key == QStringLiteral("a"));

        tracker.start_day(QStringLiteral("2026-12-01"));
        auto next = sample(2000, "a");
        next.day = QStringLiteral("2026-12-01");
        next.wall_ms = kBase.toMSecsSinceEpoch() + 24LL * 60 * 60 * 1000 + 2000;
        tracker.tick(next);
        const auto snap = tracker.snapshot();
        CHECK(snap.summary.day == QStringLiteral("2026-12-01"));
        CHECK(snap.summary.active_ms == 1000);
    }

    TEST_CASE("disabled tracking does not accumulate") {
        auto tracker = make_tracker();
        ScreenTimeConfig config = tracker.config();
        config.enabled = false;
        tracker.set_config(config);
        tracker.tick(sample(0, "a"));
        tracker.tick(sample(1000, "a"));
        CHECK(tracker.snapshot().summary.active_ms == 0);
        CHECK(tracker.snapshot().state == ScreenTimeState::Disabled);
    }

    TEST_CASE("limit evaluator emits 80/100 once and marks both") {
        ScreenTimeTracker tracker = make_tracker();
        tracker.tick(sample(0, "chrome"));
        // Simulate 80% of a 1-minute limit in 100 ms ticks is too slow; build a day
        // directly from the tracker by loading a summary instead.
        ScreenTimeLoadResult loaded;
        loaded.summary.day = kDay;
        loaded.summary.active_ms = 48000;
        ScreenTimeUsageRow row;
        row.day = kDay;
        row.hour = 10;
        row.app_key = QStringLiteral("c:/apps/chrome.exe");
        row.active_ms = 48000;
        row.launches = 1;
        loaded.rows.push_back(row);
        ScreenTimeAppInfo info;
        info.app_key = row.app_key;
        info.display_name = QStringLiteral("Chrome");
        loaded.apps.push_back(info);
        tracker.load(loaded);

        ScreenTimeLimit limit;
        limit.app_key = row.app_key;
        limit.display_name = QStringLiteral("Chrome");
        limit.daily_minutes = 1;
        QSet<QString> fired;
        ScreenTimeLimitEvaluator evaluator;
        auto notices = evaluator.evaluate(tracker.snapshot(), {limit}, 0, &fired);
        REQUIRE(notices.size() == 1);
        CHECK(notices[0].kind == ScreenTimeNoticeKind::Limit80);
        notices = evaluator.evaluate(tracker.snapshot(), {limit}, 0, &fired);
        CHECK(notices.isEmpty());

        loaded.summary.active_ms = 60000;
        loaded.rows[0].active_ms = 60000;
        tracker.load(loaded);
        notices = evaluator.evaluate(tracker.snapshot(), {limit}, 0, &fired);
        REQUIRE(notices.size() == 1);
        CHECK(notices[0].kind == ScreenTimeNoticeKind::Limit100);
        CHECK(fired.contains(QStringLiteral("limit80|c:/apps/chrome.exe")));
        CHECK(fired.contains(QStringLiteral("limit100|c:/apps/chrome.exe")));
    }

    TEST_CASE("daily goal fires once") {
        ScreenTimeLoadResult loaded;
        loaded.summary.day = kDay;
        loaded.summary.active_ms = 60000;
        ScreenTimeTracker tracker;
        tracker.load(loaded);
        ScreenTimeLimitEvaluator evaluator;
        QSet<QString> fired;
        auto notices = evaluator.evaluate(tracker.snapshot(), {}, 1, &fired);
        REQUIRE(notices.size() == 1);
        CHECK(notices[0].kind == ScreenTimeNoticeKind::DailyGoal);
        notices = evaluator.evaluate(tracker.snapshot(), {}, 1, &fired);
        CHECK(notices.isEmpty());
    }
}