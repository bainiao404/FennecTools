// Idempotent 80%/100% daily-limit and daily-goal notice evaluator. The host owns
// the `fired` persistence; this class only decides which notices are new.
#pragma once

#include <QSet>
#include <QVector>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::domain {

class ScreenTimeLimitEvaluator {
public:
    // Adds newly fired keys to `fired` and returns the notices to show. At most one
    // notice per app per call: crossing 100% emits 100% and marks 80% fired too.
    [[nodiscard]] QVector<ScreenTimeNotice> evaluate(const ScreenTimeToday& today,
                                                     const QVector<ScreenTimeLimit>& limits,
                                                     int daily_goal_minutes,
                                                     QSet<QString>* fired) const;
};

}  // namespace fennec::domain