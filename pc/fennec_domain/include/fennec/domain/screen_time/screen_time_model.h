// Screen-time domain models (0.44.0, PC-only). Pure QtCore types so the tracker and
// limit evaluator can be unit-tested without Win32 or Qt Widgets.
#pragma once

#include <QHash>
#include <QString>
#include <QTime>
#include <QVector>
#include <QMetaType>

#include <array>
#include <cstdint>

namespace fennec::domain {

inline constexpr int kScreenTimeHoursPerDay = 24;
inline constexpr int kScreenTimeDefaultIdleSeconds = 300;
inline constexpr int kScreenTimeMaxLimits = 64;

// Input heatmaps keep only aggregate counts: a per-key press count and a coarse
// 128x72 grid over the virtual desktop for cursor dwell (1 Hz samples) and clicks.
// No key sequence, raw coordinate or window title is stored.
inline constexpr int kScreenTimeHeatCols = 128;
inline constexpr int kScreenTimeHeatRows = 72;
inline constexpr int kScreenTimeHeatCells = kScreenTimeHeatCols * kScreenTimeHeatRows;

// 0.44.0 beta schema v3 stored a 64x36 grid; schema v4 migrates old cells by
// doubling each axis (see SqliteScreenTimeRepository::openOnce).
inline constexpr int kLegacyScreenTimeHeatCols = 64;
inline constexpr int kLegacyScreenTimeHeatRows = 36;

// VK_RETURN is shared by the main and numpad Enter keys; the low-level hook's
// extended flag distinguishes the numpad one. Encode it outside the VK byte.
inline constexpr int kScreenTimeNumpadEnterCode = 0x10D;

// Maps a screen point (physical pixels) to a heatmap cell over the virtual desktop.
// Returns -1 when the desktop is invalid or the point is outside it.
inline int screen_time_heat_cell(int x, int y, int origin_x, int origin_y, int width,
                                 int height) {
    if (width <= 0 || height <= 0) return -1;
    const qint64 rel_x = static_cast<qint64>(x) - static_cast<qint64>(origin_x);
    const qint64 rel_y = static_cast<qint64>(y) - static_cast<qint64>(origin_y);
    if (rel_x < 0 || rel_y < 0 || rel_x >= width || rel_y >= height) return -1;
    const qint64 col = rel_x * kScreenTimeHeatCols / width;
    const qint64 row = rel_y * kScreenTimeHeatRows / height;
    if (col < 0 || col >= kScreenTimeHeatCols || row < 0 || row >= kScreenTimeHeatRows) {
        return -1;
    }
    return static_cast<int>(row) * kScreenTimeHeatCols + static_cast<int>(col);
}

// Display-state / lock-state snapshot for the page header.
enum class ScreenTimeState {
    Disabled,
    Tracking,
    Idle,
    Locked,
    DisplayOff,
    SessionInactive,
};

// Windows preserves path case but the app key must be stable for limits/history.
// Special keys ("shell:desktop", "self", "protected", "unknown") pass through.
inline QString normalize_screen_time_app_key(QString path) {
    path = path.trimmed();
    path.replace(QLatin1Char('/'), QLatin1Char('\\'));
    return path.toLower();
}

// Quiet-hours window helper: "HH:mm" strings, half-open [start, end), supports an
// overnight window such as 23:00-07:00. Invalid input or start==end is inactive.
inline bool screen_time_quiet_window_active(const QString& start_text,
                                            const QString& end_text, const QTime& now) {
    const QTime start = QTime::fromString(start_text, QStringLiteral("HH:mm"));
    const QTime end = QTime::fromString(end_text, QStringLiteral("HH:mm"));
    if (!start.isValid() || !end.isValid() || start == end) return false;
    if (start < end) return now >= start && now < end;
    return now >= start || now < end;
}

struct ScreenTimeLimit {
    QString app_key;
    QString display_name;
    int daily_minutes = 60;
    bool enabled = true;
};

// Per-app continuous-use reminder. Empty list = off (default).
struct ScreenTimeBreakReminder {
    QString app_key;
    QString display_name;
    int minutes = 45;  // 5..480
};

struct ScreenTimeAppUsage {
    QString app_key;
    QString display_name;
    QString exe_path;
    qint64 active_ms = 0;
    int launches = 0;
    // Filled by ScreenTimeService from the current settings snapshot.
    int limit_minutes = 0;
    bool limit_enabled = false;
};

struct ScreenTimeDaySummary {
    QString day;  // local YYYY-MM-DD
    qint64 active_ms = 0;
    qint64 screen_on_ms = 0;
    int unlock_count = 0;
    qint64 longest_session_ms = 0;
    int launches = 0;
    qint64 first_active_at_ms = 0;
    qint64 last_active_at_ms = 0;
};

struct ScreenTimeInputStats {
    qint64 key_presses = 0;
    qint64 mouse_clicks = 0;
    qint64 wheel_notches = 0;
    qint64 mouse_move_px = 0;

    void add(const ScreenTimeInputStats& other) {
        key_presses += other.key_presses;
        mouse_clicks += other.mouse_clicks;
        wheel_notches += other.wheel_notches;
        mouse_move_px += other.mouse_move_px;
    }

    [[nodiscard]] bool empty() const {
        return key_presses == 0 && mouse_clicks == 0 && wheel_notches == 0 &&
               mouse_move_px == 0;
    }
};

struct ScreenTimeInputRow {
    QString day;
    int hour = 0;
    ScreenTimeInputStats stats;
};

struct ScreenTimeInputDay {
    QString day;
    ScreenTimeInputStats stats;
};

// Per-key and per-cell aggregate counts for the current local day (heatmap).
struct ScreenTimeInputHeat {
    QHash<int, qint64> keys;         // key code -> presses
    QHash<int, qint64> move_cells;   // 128x72 cell -> 1 Hz cursor samples
    QHash<int, qint64> click_cells;  // 128x72 cell -> clicks

    void add(const ScreenTimeInputHeat& other) {
        for (auto it = other.keys.cbegin(); it != other.keys.cend(); ++it) {
            keys[it.key()] += it.value();
        }
        for (auto it = other.move_cells.cbegin(); it != other.move_cells.cend(); ++it) {
            move_cells[it.key()] += it.value();
        }
        for (auto it = other.click_cells.cbegin(); it != other.click_cells.cend(); ++it) {
            click_cells[it.key()] += it.value();
        }
    }

    [[nodiscard]] bool empty() const {
        return keys.isEmpty() && move_cells.isEmpty() && click_cells.isEmpty();
    }

    [[nodiscard]] qint64 key_total() const {
        qint64 total = 0;
        for (const qint64 value : keys) total += value;
        return total;
    }

    [[nodiscard]] qint64 move_total() const {
        qint64 total = 0;
        for (const qint64 value : move_cells) total += value;
        return total;
    }

    [[nodiscard]] qint64 click_total() const {
        qint64 total = 0;
        for (const qint64 value : click_cells) total += value;
        return total;
    }
};

struct ScreenTimeKeyHeatRow {
    QString day;
    int key_code = 0;
    qint64 count = 0;
};

struct ScreenTimePointerHeatRow {
    QString day;
    int kind = 0;  // 0 = move samples, 1 = clicks
    int cell = 0;
    qint64 count = 0;
};

struct ScreenTimeUsageRow {
    QString day;
    int hour = 0;
    QString app_key;
    qint64 active_ms = 0;
    int launches = 0;
};

struct ScreenTimeAppInfo {
    QString app_key;
    QString display_name;
    QString exe_path;
    qint64 last_seen_at_ms = 0;
};

struct ScreenTimeLoadResult {
    ScreenTimeDaySummary summary;
    QVector<ScreenTimeUsageRow> rows;
    QVector<ScreenTimeAppInfo> apps;
    ScreenTimeInputStats input;
    QVector<ScreenTimeInputRow> input_rows;
    ScreenTimeInputHeat heat;
};

struct ScreenTimeFlushBatch {
    ScreenTimeDaySummary summary;
    QVector<ScreenTimeUsageRow> rows;
    QVector<ScreenTimeAppInfo> apps;
    ScreenTimeInputStats input;
    QVector<ScreenTimeInputRow> input_rows;
    QVector<ScreenTimeKeyHeatRow> key_heat_rows;
    QVector<ScreenTimePointerHeatRow> pointer_heat_rows;
};

struct ScreenTimeToday {
    ScreenTimeDaySummary summary;
    std::array<qint64, kScreenTimeHoursPerDay> hourly_ms{};
    QVector<ScreenTimeAppUsage> apps;
    ScreenTimeInputStats input;
    std::array<ScreenTimeInputStats, kScreenTimeHoursPerDay> input_hourly{};
    ScreenTimeInputHeat heat;
    ScreenTimeState state = ScreenTimeState::Disabled;
    qint64 idle_ms = 0;
    // Current foreground app's uninterrupted active run; empty/0 when idle or paused.
    QString current_app_key;
    qint64 current_app_ms = 0;
};

struct ScreenTimeSample {
    qint64 monotonic_ms = 0;  // QElapsedTimer::msecsSinceReference()
    qint64 wall_ms = 0;       // QDateTime::currentMSecsSinceEpoch()
    QString day;              // local YYYY-MM-DD
    QString app_key;          // normalized exe path or shell:desktop/self/protected
    QString display_name;
    QString exe_path;
    bool session_active = true;
    bool locked = false;
    bool display_on = true;
    qint64 idle_ms = 0;
};

struct ScreenTimeConfig {
    bool enabled = true;
    int idle_seconds = kScreenTimeDefaultIdleSeconds;
    int daily_goal_minutes = 0;
};

enum class ScreenTimeNoticeKind {
    Limit80,
    Limit100,
    DailyGoal,
    QuietHours,
    BreakReminder,  // per-app continuous use; in-memory only, not persisted
};

struct ScreenTimeNotice {
    ScreenTimeNoticeKind kind = ScreenTimeNoticeKind::Limit80;
    QString app_key;
    QString app_name;
    qint64 used_ms = 0;
    qint64 limit_ms = 0;
};

// Keys stored in the `fired` table: "limit80|app", "limit100|app", "goal|".
inline QString screen_time_notice_key(ScreenTimeNoticeKind kind, const QString& app_key) {
    switch (kind) {
        case ScreenTimeNoticeKind::Limit80: return QStringLiteral("limit80|") + app_key;
        case ScreenTimeNoticeKind::Limit100: return QStringLiteral("limit100|") + app_key;
        case ScreenTimeNoticeKind::DailyGoal: return QStringLiteral("goal|");
        case ScreenTimeNoticeKind::QuietHours: return QStringLiteral("quiet|");
        case ScreenTimeNoticeKind::BreakReminder:
            return QStringLiteral("break|") + app_key;
    }
    return {};
}

}  // namespace fennec::domain

Q_DECLARE_METATYPE(fennec::domain::ScreenTimeNotice)