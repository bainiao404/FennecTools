#include "fennec/domain/screen_time/screen_time_limit_evaluator.h"

#include <QHash>

namespace fennec::domain {

QVector<ScreenTimeNotice> ScreenTimeLimitEvaluator::evaluate(
    const ScreenTimeToday& today, const QVector<ScreenTimeLimit>& limits,
    int daily_goal_minutes, QSet<QString>* fired) const {
    QVector<ScreenTimeNotice> out;
    if (fired == nullptr) return out;

    if (daily_goal_minutes > 0) {
        const qint64 goal_ms = static_cast<qint64>(daily_goal_minutes) * 60 * 1000;
        const QString key = screen_time_notice_key(ScreenTimeNoticeKind::DailyGoal, {});
        if (today.summary.active_ms >= goal_ms && !fired->contains(key)) {
            fired->insert(key);
            ScreenTimeNotice notice;
            notice.kind = ScreenTimeNoticeKind::DailyGoal;
            notice.used_ms = today.summary.active_ms;
            notice.limit_ms = goal_ms;
            out.push_back(notice);
        }
    }

    QHash<QString, const ScreenTimeAppUsage*> usage_by_key;
    usage_by_key.reserve(today.apps.size());
    for (const auto& usage : today.apps) usage_by_key.insert(usage.app_key, &usage);

    for (const auto& limit : limits) {
        if (!limit.enabled || limit.daily_minutes <= 0) continue;
        const auto usage_it = usage_by_key.constFind(limit.app_key);
        if (usage_it == usage_by_key.cend()) continue;
        const ScreenTimeAppUsage& usage = *usage_it.value();
        const qint64 limit_ms = static_cast<qint64>(limit.daily_minutes) * 60 * 1000;
        const qint64 warn_ms = limit_ms * 80 / 100;
        const QString key80 =
            screen_time_notice_key(ScreenTimeNoticeKind::Limit80, limit.app_key);
        const QString key100 =
            screen_time_notice_key(ScreenTimeNoticeKind::Limit100, limit.app_key);

        if (usage.active_ms >= limit_ms) {
            if (!fired->contains(key100)) {
                fired->insert(key80);
                fired->insert(key100);
                ScreenTimeNotice notice;
                notice.kind = ScreenTimeNoticeKind::Limit100;
                notice.app_key = limit.app_key;
                notice.app_name = usage.display_name.isEmpty() ? limit.display_name
                                                               : usage.display_name;
                notice.used_ms = usage.active_ms;
                notice.limit_ms = limit_ms;
                out.push_back(notice);
            }
        } else if (usage.active_ms >= warn_ms && !fired->contains(key80)) {
            fired->insert(key80);
            ScreenTimeNotice notice;
            notice.kind = ScreenTimeNoticeKind::Limit80;
            notice.app_key = limit.app_key;
            notice.app_name = usage.display_name.isEmpty() ? limit.display_name
                                                           : usage.display_name;
            notice.used_ms = usage.active_ms;
            notice.limit_ms = limit_ms;
            out.push_back(notice);
        }
    }
    return out;
}

}  // namespace fennec::domain