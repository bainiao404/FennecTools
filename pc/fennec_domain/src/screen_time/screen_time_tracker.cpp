#include "fennec/domain/screen_time/screen_time_tracker.h"

#include <QDateTime>
#include <QtGlobal>

#include <algorithm>

namespace fennec::domain {
namespace {

QString app_display_name(const ScreenTimeAppInfo& info, const QString& app_key) {
    if (!info.display_name.isEmpty()) return info.display_name;
    if (!info.exe_path.isEmpty()) return info.exe_path;
    return app_key;
}

}  // namespace

void ScreenTimeTracker::set_config(const ScreenTimeConfig& config) {
    config_ = config;
    if (!config_.enabled) {
        state_ = ScreenTimeState::Disabled;
        end_session();
        last_app_key_.clear();
        current_app_key_.clear();
        current_app_ms_ = 0;
        has_last_tick_ = false;
    } else if (state_ == ScreenTimeState::Disabled) {
        state_ = day_.isEmpty() ? ScreenTimeState::Disabled : ScreenTimeState::Tracking;
    }
}

void ScreenTimeTracker::load(const ScreenTimeLoadResult& loaded) {
    reset_counters();
    apps_.clear();
    hour_totals_.fill(0);
    dirty_app_hours_.clear();
    input_day_ = {};
    input_hourly_ = {};
    dirty_input_hours_.clear();
    heat_day_ = {};
    dirty_key_heat_.clear();
    dirty_move_heat_.clear();
    dirty_click_heat_.clear();
    last_app_key_.clear();
    current_app_key_.clear();
    current_app_ms_ = 0;
    was_locked_ = false;
    has_last_tick_ = false;
    last_monotonic_ms_ = 0;
    last_wall_ms_ = 0;

    day_ = loaded.summary.day;
    const auto& s = loaded.summary;
    active_ms_ = std::max<qint64>(0, s.active_ms);
    screen_on_ms_ = std::max<qint64>(0, s.screen_on_ms);
    unlock_count_ = std::max(0, s.unlock_count);
    longest_session_ms_ = std::max<qint64>(0, s.longest_session_ms);
    launches_ = std::max(0, s.launches);
    first_active_at_ms_ = std::max<qint64>(0, s.first_active_at_ms);
    last_active_at_ms_ = std::max<qint64>(0, s.last_active_at_ms);

    QHash<QString, ScreenTimeAppInfo> infos;
    for (const auto& info : loaded.apps) infos.insert(info.app_key, info);

    for (const auto& row : loaded.rows) {
        if (row.hour < 0 || row.hour >= kScreenTimeHoursPerDay) continue;
        const qint64 active = std::max<qint64>(0, row.active_ms);
        const int row_launches = std::max(0, row.launches);
        if (active == 0 && row_launches == 0) continue;

        AppCell& cell = apps_[row.app_key];
        if (cell.info.app_key.isEmpty()) {
            cell.info = infos.value(row.app_key);
            cell.info.app_key = row.app_key;
        }
        cell.active_ms += active;
        cell.launches += row_launches;
        cell.hour_active[row.hour] += active;
        cell.hour_launches[row.hour] += row_launches;
        hour_totals_[row.hour] += active;
    }

    input_day_ = loaded.input;
    for (const auto& row : loaded.input_rows) {
        if (row.hour < 0 || row.hour >= kScreenTimeHoursPerDay) continue;
        input_hourly_[row.hour].add(row.stats);
    }
    heat_day_ = loaded.heat;
    // Loaded values are already persisted; only new deltas should be flushed.
    dirty_key_heat_.clear();
    dirty_move_heat_.clear();
    dirty_click_heat_.clear();

    state_ = config_.enabled && !day_.isEmpty() ? ScreenTimeState::Tracking
                                                : ScreenTimeState::Disabled;
}

void ScreenTimeTracker::start_day(const QString& day) {
    reset_counters();
    apps_.clear();
    hour_totals_.fill(0);
    dirty_app_hours_.clear();
    input_day_ = {};
    input_hourly_ = {};
    dirty_input_hours_.clear();
    heat_day_ = {};
    dirty_key_heat_.clear();
    dirty_move_heat_.clear();
    dirty_click_heat_.clear();
    last_app_key_.clear();
    current_app_key_.clear();
    current_app_ms_ = 0;
    day_ = day;
    state_ = config_.enabled && !day_.isEmpty() ? ScreenTimeState::Tracking
                                                : ScreenTimeState::Disabled;
    // Monotonic clock deliberately survives midnight; the first tick of the new day
    // accounts for the ~1 s interval that straddles the boundary. Reset the wall
    // baseline so a legitimate midnight jump is not mistaken for a clock change.
    last_wall_ms_ = 0;
    // Keep was_locked_ across midnight: an unlock after 00:00 belongs to the new day.
}

void ScreenTimeTracker::tick(const ScreenTimeSample& sample) {
    if (sample.day.isEmpty()) return;
    if (day_.isEmpty()) start_day(sample.day);
    if (sample.day != day_) return;

    if (!config_.enabled) {
        state_ = ScreenTimeState::Disabled;
        idle_ms_ = sample.idle_ms;
        has_last_tick_ = false;
        last_app_key_.clear();
        current_app_key_.clear();
        current_app_ms_ = 0;
        end_session();
        return;
    }

    qint64 dt = 0;
    if (has_last_tick_) {
        dt = sample.monotonic_ms - last_monotonic_ms_;
        if (dt < 0) dt = 0;
        // A >5 s interval is a sleep/resume, a blocked UI loop or a clock anomaly.
        if (dt > 5000) dt = 0;
        // Wall clock jumps must not move time into another day/hour bucket.
        if (dt > 0 && last_wall_ms_ > 0 &&
            qAbs(sample.wall_ms - last_wall_ms_) > 120000) {
            dt = 0;
        }
    }
    last_monotonic_ms_ = sample.monotonic_ms;
    last_wall_ms_ = sample.wall_ms;
    has_last_tick_ = true;
    idle_ms_ = sample.idle_ms;

    const bool paused = !sample.session_active || sample.locked || !sample.display_on;
    if (sample.locked) {
        state_ = ScreenTimeState::Locked;
    } else if (!sample.session_active) {
        state_ = ScreenTimeState::SessionInactive;
    } else if (!sample.display_on) {
        state_ = ScreenTimeState::DisplayOff;
    }

    const bool unlocked_now = was_locked_ && !sample.locked;
    if (unlocked_now) ++unlock_count_;
    was_locked_ = sample.locked;

    if (paused) {
        end_session();
        last_app_key_.clear();
        current_app_key_.clear();
        current_app_ms_ = 0;
        return;
    }

    const bool idle = config_.idle_seconds > 0 &&
                      sample.idle_ms > static_cast<qint64>(config_.idle_seconds) * 1000;
    // Screen-on time includes idle periods; active time does not.
    if (dt > 0) screen_on_ms_ += dt;
    if (idle) {
        state_ = ScreenTimeState::Idle;
        end_session();
        last_app_key_.clear();
        current_app_key_.clear();
        current_app_ms_ = 0;
        return;
    }

    state_ = ScreenTimeState::Tracking;
    if (dt <= 0) return;

    active_ms_ += dt;
    current_session_ms_ += dt;
    longest_session_ms_ = std::max(longest_session_ms_, current_session_ms_);
    if (first_active_at_ms_ == 0) first_active_at_ms_ = sample.wall_ms;
    last_active_at_ms_ = sample.wall_ms;

    int hour = QDateTime::fromMSecsSinceEpoch(sample.wall_ms).time().hour();
    if (hour < 0 || hour >= kScreenTimeHoursPerDay) hour = 0;

    const QString key = sample.app_key.isEmpty()
                            ? QStringLiteral("unknown")
                            : normalize_screen_time_app_key(sample.app_key);
    AppCell& cell = apps_[key];
    if (cell.info.app_key.isEmpty()) cell.info.app_key = key;
    if (!sample.display_name.isEmpty()) cell.info.display_name = sample.display_name;
    if (!sample.exe_path.isEmpty()) cell.info.exe_path = sample.exe_path;
    cell.info.last_seen_at_ms = sample.wall_ms;

    if (key != last_app_key_) {
        ++launches_;
        ++cell.launches;
        ++cell.hour_launches[hour];
        last_app_key_ = key;
        // A switch starts a new uninterrupted run for the continuous reminder.
        current_app_ms_ = 0;
    }

    cell.active_ms += dt;
    cell.hour_active[hour] += dt;
    hour_totals_[hour] += dt;
    dirty_app_hours_[key].insert(hour);
    current_app_key_ = key;
    current_app_ms_ += dt;
}

void ScreenTimeTracker::add_input(int hour, const ScreenTimeInputStats& delta) {
    if (delta.empty()) return;
    if (hour < 0 || hour >= kScreenTimeHoursPerDay) hour = 0;
    input_day_.add(delta);
    input_hourly_[hour].add(delta);
    dirty_input_hours_.insert(hour);
}

void ScreenTimeTracker::add_input_heat(const ScreenTimeInputHeat& delta) {
    constexpr int kMaxKeyCode = 0x1FF;
    for (auto it = delta.keys.cbegin(); it != delta.keys.cend(); ++it) {
        if (it.key() < 0 || it.key() > kMaxKeyCode || it.value() <= 0) continue;
        heat_day_.keys[it.key()] += it.value();
        dirty_key_heat_.insert(it.key());
    }
    for (auto it = delta.move_cells.cbegin(); it != delta.move_cells.cend(); ++it) {
        if (it.key() < 0 || it.key() >= kScreenTimeHeatCells || it.value() <= 0) continue;
        heat_day_.move_cells[it.key()] += it.value();
        dirty_move_heat_.insert(it.key());
    }
    for (auto it = delta.click_cells.cbegin(); it != delta.click_cells.cend(); ++it) {
        if (it.key() < 0 || it.key() >= kScreenTimeHeatCells || it.value() <= 0) continue;
        heat_day_.click_cells[it.key()] += it.value();
        dirty_click_heat_.insert(it.key());
    }
}

ScreenTimeDaySummary ScreenTimeTracker::summary() const {
    ScreenTimeDaySummary out;
    out.day = day_;
    out.active_ms = active_ms_;
    out.screen_on_ms = screen_on_ms_;
    out.unlock_count = unlock_count_;
    out.longest_session_ms = longest_session_ms_;
    out.launches = launches_;
    out.first_active_at_ms = first_active_at_ms_;
    out.last_active_at_ms = last_active_at_ms_;
    return out;
}

ScreenTimeToday ScreenTimeTracker::snapshot() const {
    ScreenTimeToday out;
    out.summary = summary();
    out.hourly_ms = hour_totals_;
    out.input = input_day_;
    out.input_hourly = input_hourly_;
    out.heat = heat_day_;
    out.state = state_;
    out.idle_ms = idle_ms_;
    out.current_app_key = current_app_key_;
    out.current_app_ms = current_app_ms_;
    out.apps.reserve(apps_.size());
    for (auto it = apps_.cbegin(); it != apps_.cend(); ++it) {
        const auto& cell = it.value();
        ScreenTimeAppUsage usage;
        usage.app_key = it.key();
        usage.display_name = app_display_name(cell.info, it.key());
        usage.exe_path = cell.info.exe_path;
        usage.active_ms = cell.active_ms;
        usage.launches = cell.launches;
        out.apps.push_back(usage);
    }
    std::sort(out.apps.begin(), out.apps.end(),
              [](const ScreenTimeAppUsage& a, const ScreenTimeAppUsage& b) {
                  if (a.active_ms != b.active_ms) return a.active_ms > b.active_ms;
                  return a.display_name < b.display_name;
              });
    return out;
}

ScreenTimeFlushBatch ScreenTimeTracker::take_flush_batch() {
    ScreenTimeFlushBatch out;
    out.summary = summary();
    for (auto it = dirty_app_hours_.cbegin(); it != dirty_app_hours_.cend(); ++it) {
        const auto app_it = apps_.constFind(it.key());
        if (app_it == apps_.cend()) continue;
        for (const int hour : it.value()) {
            if (hour < 0 || hour >= kScreenTimeHoursPerDay) continue;
            ScreenTimeUsageRow row;
            row.day = day_;
            row.hour = hour;
            row.app_key = it.key();
            row.active_ms = app_it->hour_active[hour];
            row.launches = app_it->hour_launches[hour];
            if (row.active_ms == 0 && row.launches == 0) continue;
            out.rows.push_back(row);
        }
    }
    out.apps.reserve(apps_.size());
    for (auto it = apps_.cbegin(); it != apps_.cend(); ++it) out.apps.push_back(it->info);
    out.input = input_day_;
    for (const int hour : dirty_input_hours_) {
        if (hour < 0 || hour >= kScreenTimeHoursPerDay) continue;
        if (input_hourly_[hour].empty()) continue;
        ScreenTimeInputRow row;
        row.day = day_;
        row.hour = hour;
        row.stats = input_hourly_[hour];
        out.input_rows.push_back(row);
    }
    for (const int code : dirty_key_heat_) {
        const qint64 count = heat_day_.keys.value(code, 0);
        if (count <= 0) continue;
        ScreenTimeKeyHeatRow row;
        row.day = day_;
        row.key_code = code;
        row.count = count;
        out.key_heat_rows.push_back(row);
    }
    for (const int cell : dirty_move_heat_) {
        const qint64 count = heat_day_.move_cells.value(cell, 0);
        if (count <= 0) continue;
        ScreenTimePointerHeatRow row;
        row.day = day_;
        row.kind = 0;
        row.cell = cell;
        row.count = count;
        out.pointer_heat_rows.push_back(row);
    }
    for (const int cell : dirty_click_heat_) {
        const qint64 count = heat_day_.click_cells.value(cell, 0);
        if (count <= 0) continue;
        ScreenTimePointerHeatRow row;
        row.day = day_;
        row.kind = 1;
        row.cell = cell;
        row.count = count;
        out.pointer_heat_rows.push_back(row);
    }
    dirty_app_hours_.clear();
    dirty_input_hours_.clear();
    dirty_key_heat_.clear();
    dirty_move_heat_.clear();
    dirty_click_heat_.clear();
    return out;
}

void ScreenTimeTracker::end_session() {
    longest_session_ms_ = std::max(longest_session_ms_, current_session_ms_);
    current_session_ms_ = 0;
}

void ScreenTimeTracker::reset_counters() {
    active_ms_ = 0;
    screen_on_ms_ = 0;
    unlock_count_ = 0;
    longest_session_ms_ = 0;
    launches_ = 0;
    first_active_at_ms_ = 0;
    last_active_at_ms_ = 0;
    current_session_ms_ = 0;
    idle_ms_ = 0;
}

}  // namespace fennec::domain