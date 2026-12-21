// Per-app continuous-use reminder evaluator (0.44.0). Pure: the service passes the
// current tracker snapshot and per-app thresholds; the state remembers the current
// uninterrupted run so each run produces at most one notice.
#pragma once

#include <QString>
#include <QVector>

#include <optional>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::domain {

class ScreenTimeBreakEvaluator {
public:
    struct State {
        QString app_key;
        bool fired = false;
    };

    [[nodiscard]] std::optional<ScreenTimeNotice> evaluate(
        const ScreenTimeToday& today,
        const QVector<ScreenTimeBreakReminder>& reminders, State* state) const;
};

}  // namespace fennec::domain