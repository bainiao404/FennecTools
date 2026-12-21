// Pure screen-time accumulator: consumes 1 Hz DesktopSamples and keeps today's
// absolute counters in memory. The host service owns persistence and flushes
// `take_flush_batch()` every 60 s (absolute UPSERT, idempotent).
#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QVector>

#include <array>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::domain {

class ScreenTimeTracker {
public:
    ScreenTimeTracker() = default;

    void set_config(const ScreenTimeConfig& config);
    [[nodiscard]] ScreenTimeConfig config() const { return config_; }

    // Loads the persisted current day. Resets the tick clock so time spent before
    // the service started is not counted.
    void load(const ScreenTimeLoadResult& loaded);

    // Starts an empty local day. Used at midnight after flushing the previous day;
    // the monotonic tick clock is preserved so the new day continues immediately.
    void start_day(const QString& day);

    [[nodiscard]] QString current_day() const { return day_; }
    [[nodiscard]] bool has_day() const { return !day_.isEmpty(); }

    // Sample.day must equal current_day(); the service handles rollover. dt is
    // derived from monotonic_ms, capped at 5 s (sleep / blocked loop gaps are lost).
    void tick(const ScreenTimeSample& sample);

    // Aggregate keyboard/mouse counts for the current local hour. The service only
    // calls this while the session/display are on; content/coordinates never reach it.
    void add_input(int hour, const ScreenTimeInputStats& delta);

    // Per-key / coarse-grid deltas for the heatmaps. Invalid key codes or cells are
    // ignored so a stale platform layer cannot poison the day.
    void add_input_heat(const ScreenTimeInputHeat& delta);

    [[nodiscard]] ScreenTimeToday snapshot() const;
    [[nodiscard]] ScreenTimeDaySummary summary() const;

    // Returns dirty per-app/hour rows and all known app infos. Clears the dirty set.
    [[nodiscard]] ScreenTimeFlushBatch take_flush_batch();

private:
    struct AppCell {
        ScreenTimeAppInfo info;
        qint64 active_ms = 0;
        int launches = 0;
        std::array<qint64, kScreenTimeHoursPerDay> hour_active{};
        std::array<int, kScreenTimeHoursPerDay> hour_launches{};
    };

    void end_session();
    void reset_counters();

    ScreenTimeConfig config_;
    QString day_;
    qint64 active_ms_ = 0;
    qint64 screen_on_ms_ = 0;
    int unlock_count_ = 0;
    qint64 longest_session_ms_ = 0;
    int launches_ = 0;
    qint64 first_active_at_ms_ = 0;
    qint64 last_active_at_ms_ = 0;
    qint64 current_session_ms_ = 0;
    qint64 idle_ms_ = 0;
    ScreenTimeState state_ = ScreenTimeState::Disabled;
    // Per-app uninterrupted run for continuous-use reminders; reset on app switch,
    // idle/pause and day rollover. Not persisted (a restart starts a fresh run).
    QString current_app_key_;
    qint64 current_app_ms_ = 0;

    QHash<QString, AppCell> apps_;
    std::array<qint64, kScreenTimeHoursPerDay> hour_totals_{};
    QHash<QString, QSet<int>> dirty_app_hours_;

    ScreenTimeInputStats input_day_;
    std::array<ScreenTimeInputStats, kScreenTimeHoursPerDay> input_hourly_{};
    QSet<int> dirty_input_hours_;

    ScreenTimeInputHeat heat_day_;
    QSet<int> dirty_key_heat_;
    QSet<int> dirty_move_heat_;
    QSet<int> dirty_click_heat_;

    qint64 last_monotonic_ms_ = 0;
    qint64 last_wall_ms_ = 0;
    bool has_last_tick_ = false;
    bool was_locked_ = false;
    QString last_app_key_;
};

}  // namespace fennec::domain