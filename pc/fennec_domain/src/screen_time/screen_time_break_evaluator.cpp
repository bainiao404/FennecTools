#include "fennec/domain/screen_time/screen_time_break_evaluator.h"

#include <algorithm>

namespace fennec::domain {

std::optional<ScreenTimeNotice> ScreenTimeBreakEvaluator::evaluate(
    const ScreenTimeToday& today, const QVector<ScreenTimeBreakReminder>& reminders,
    State* state) const {
    if (state == nullptr) return std::nullopt;

    // Idle/lock/display-off ends the uninterrupted run.
    if (today.state != ScreenTimeState::Tracking || today.current_app_key.isEmpty() ||
        today.current_app_ms <= 0) {
        state->app_key.clear();
        state->fired = false;
        return std::nullopt;
    }

    const QString app_key = normalize_screen_time_app_key(today.current_app_key);
    if (state->app_key != app_key) {
        state->app_key = app_key;
        state->fired = false;
    }
    if (state->fired) return std::nullopt;

    const ScreenTimeBreakReminder* rule = nullptr;
    for (const auto& reminder : reminders) {
        if (normalize_screen_time_app_key(reminder.app_key) != app_key) continue;
        rule = &reminder;
        break;
    }
    if (rule == nullptr || rule->minutes <= 0) return std::nullopt;

    const qint64 threshold_ms = static_cast<qint64>(rule->minutes) * 60 * 1000;
    if (today.current_app_ms < threshold_ms) return std::nullopt;

    // One notice per uninterrupted run; an app switch / idle resets the state above.
    state->fired = true;
    ScreenTimeNotice notice;
    notice.kind = ScreenTimeNoticeKind::BreakReminder;
    notice.app_key = app_key;
    notice.app_name =
        rule->display_name.isEmpty() ? app_key : rule->display_name;
    notice.used_ms = today.current_app_ms;
    notice.limit_ms = threshold_ms;
    return notice;
}

}  // namespace fennec::domain