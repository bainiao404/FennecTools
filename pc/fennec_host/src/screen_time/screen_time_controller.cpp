#include "fennec/host/screen_time/screen_time_controller.h"

#include <QDir>
#include <QTime>

#include <algorithm>
#include <utility>

#include "fennec/host/screen_time/screen_time_service.h"

namespace fennec::host {

ScreenTimeController::ScreenTimeController(ScreenTimeService* service,
                                           fennec::domain::AgentSettings& settings,
                                           QString config_dir,
                                           SaveSettingsFn save_settings,
                                           OpenConfigFn open_config,
                                           QObject* parent)
    : QObject(parent),
      service_(service),
      settings_(settings),
      config_dir_(std::move(config_dir)),
      save_settings_(std::move(save_settings)),
      open_config_(std::move(open_config)) {
    if (service_ != nullptr) {
        connect(service_, &ScreenTimeService::changed, this,
                &ScreenTimeController::changed);
    }
}

bool ScreenTimeController::persist() {
    return save_settings_ ? save_settings_() : true;
}

void ScreenTimeController::apply() {
    if (service_ != nullptr) service_->setSettings(settings_);
}

void ScreenTimeController::setEnabled(bool enabled) {
    if (settings_.screen_time_enabled == enabled) return;
    settings_.screen_time_enabled = enabled;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setIdleSeconds(int seconds) {
    seconds = std::clamp(seconds, 0, 3600);
    if (settings_.screen_time_idle_seconds == seconds) return;
    settings_.screen_time_idle_seconds = seconds;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setDailyGoalMinutes(int minutes) {
    minutes = std::clamp(minutes, 0, 1440);
    if (settings_.screen_time_daily_goal_minutes == minutes) return;
    settings_.screen_time_daily_goal_minutes = minutes;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setRetentionDays(int days) {
    days = std::clamp(days, 30, 365);
    if (settings_.screen_time_retention_days == days) return;
    settings_.screen_time_retention_days = days;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setQuietEnabled(bool enabled) {
    if (settings_.screen_time_quiet_enabled == enabled) return;
    settings_.screen_time_quiet_enabled = enabled;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setQuietWindow(const QString& start, const QString& end) {
    const QTime start_time = QTime::fromString(start, QStringLiteral("HH:mm"));
    const QTime end_time = QTime::fromString(end, QStringLiteral("HH:mm"));
    if (!start_time.isValid() || !end_time.isValid()) return;
    const QString normalized_start = start_time.toString(QStringLiteral("HH:mm"));
    const QString normalized_end = end_time.toString(QStringLiteral("HH:mm"));
    if (settings_.screen_time_quiet_start == normalized_start &&
        settings_.screen_time_quiet_end == normalized_end) {
        return;
    }
    settings_.screen_time_quiet_start = normalized_start;
    settings_.screen_time_quiet_end = normalized_end;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setInputStatsEnabled(bool enabled) {
    if (settings_.screen_time_input_stats_enabled == enabled) return;
    settings_.screen_time_input_stats_enabled = enabled;
    persist();
    apply();
    emit changed();
}

void ScreenTimeController::setInputHeatmapEnabled(bool enabled) {
    if (settings_.screen_time_input_heatmap_enabled == enabled) return;
    settings_.screen_time_input_heatmap_enabled = enabled;
    persist();
    apply();
    emit changed();
}

fennec::domain::ScreenTimeToday ScreenTimeController::today() const {
    if (service_ != nullptr) return service_->today();
    fennec::domain::ScreenTimeToday empty;
    empty.summary.day = QDate::currentDate().toString(Qt::ISODate);
    empty.state = fennec::domain::ScreenTimeState::Disabled;
    return empty;
}

QVector<fennec::domain::ScreenTimeDaySummary> ScreenTimeController::days(int count) const {
    return service_ != nullptr ? service_->days(count)
                               : QVector<fennec::domain::ScreenTimeDaySummary>{};
}

QVector<fennec::domain::ScreenTimeAppUsage> ScreenTimeController::appUsage(
    const QDate& start, const QDate& end) const {
    return service_ != nullptr ? service_->appUsage(start, end)
                               : QVector<fennec::domain::ScreenTimeAppUsage>{};
}

QVector<fennec::domain::ScreenTimeInputDay> ScreenTimeController::inputDays(int count) const {
    return service_ != nullptr ? service_->inputDays(count)
                               : QVector<fennec::domain::ScreenTimeInputDay>{};
}

fennec::domain::ScreenTimeInputHeat ScreenTimeController::inputHeat(int days) const {
    return service_ != nullptr ? service_->inputHeat(days)
                               : fennec::domain::ScreenTimeInputHeat{};
}

double ScreenTimeController::pointerAspect() const {
    return service_ != nullptr ? service_->pointerAspect() : 16.0 / 9.0;
}

QVector<fennec::domain::ScreenTimeLimit> ScreenTimeController::limits() const {
    return service_ != nullptr ? service_->limits()
                               : QVector<fennec::domain::ScreenTimeLimit>{};
}


bool ScreenTimeController::setLimit(const QString& app_key, const QString& display_name,
                                    int daily_minutes, bool enabled, QString* error) {
    const QString key = fennec::domain::normalize_screen_time_app_key(app_key);
    if (key.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("应用标识为空");
        return false;
    }
    fennec::domain::AgentScreenTimeLimit* existing = nullptr;
    for (auto& limit : settings_.screen_time_limits) {
        if (limit.app_key == key) {
            existing = &limit;
            break;
        }
    }
    if (existing == nullptr &&
        settings_.screen_time_limits.size() >= fennec::domain::kScreenTimeMaxLimits) {
        if (error != nullptr) *error = QStringLiteral("最多只能配置 64 个限额");
        return false;
    }
    fennec::domain::AgentScreenTimeLimit limit;
    limit.app_key = key;
    limit.display_name = display_name.trimmed();
    if (limit.display_name.isEmpty()) limit.display_name = key;
    limit.daily_minutes = std::clamp(daily_minutes, 1, 1440);
    limit.enabled = enabled;
    if (existing != nullptr) {
        *existing = limit;
    } else {
        settings_.screen_time_limits.push_back(limit);
    }
    if (!persist()) {
        if (error != nullptr) *error = QStringLiteral("保存设置失败");
        return false;
    }
    apply();
    emit changed();
    return true;
}

bool ScreenTimeController::removeLimit(const QString& app_key) {
    const QString key = fennec::domain::normalize_screen_time_app_key(app_key);
    for (auto it = settings_.screen_time_limits.begin();
         it != settings_.screen_time_limits.end(); ++it) {
        if (it->app_key != key) continue;
        settings_.screen_time_limits.erase(it);
        persist();
        apply();
        emit changed();
        return true;
    }
    return false;
}

bool ScreenTimeController::setBreakReminder(const QString& app_key,
                                            const QString& display_name, int minutes,
                                            QString* error) {
    const QString key = fennec::domain::normalize_screen_time_app_key(app_key);
    if (key.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("应用标识为空");
        return false;
    }
    fennec::domain::AgentScreenTimeBreakReminder* existing = nullptr;
    for (auto& reminder : settings_.screen_time_break_reminders) {
        if (reminder.app_key == key) {
            existing = &reminder;
            break;
        }
    }
    if (existing == nullptr &&
        settings_.screen_time_break_reminders.size() >= fennec::domain::kScreenTimeMaxLimits) {
        if (error != nullptr) *error = QStringLiteral("最多只能配置 64 个连续提醒");
        return false;
    }
    fennec::domain::AgentScreenTimeBreakReminder reminder;
    reminder.app_key = key;
    reminder.display_name = display_name.trimmed();
    if (reminder.display_name.isEmpty()) reminder.display_name = key;
    reminder.minutes = std::clamp(minutes, 5, 480);
    if (existing != nullptr) {
        *existing = reminder;
    } else {
        settings_.screen_time_break_reminders.push_back(reminder);
    }
    if (!persist()) {
        if (error != nullptr) *error = QStringLiteral("保存设置失败");
        return false;
    }
    apply();
    emit changed();
    return true;
}

bool ScreenTimeController::removeBreakReminder(const QString& app_key) {
    const QString key = fennec::domain::normalize_screen_time_app_key(app_key);
    for (auto it = settings_.screen_time_break_reminders.begin();
         it != settings_.screen_time_break_reminders.end(); ++it) {
        if (it->app_key != key) continue;
        settings_.screen_time_break_reminders.erase(it);
        persist();
        apply();
        emit changed();
        return true;
    }
    return false;
}

void ScreenTimeController::clearUsage() {
    if (service_ != nullptr) {
        service_->clearUsage();
    } else {
        emit changed();
    }
}

void ScreenTimeController::openConfigFolder() const {
    if (open_config_) open_config_();
}

QString ScreenTimeController::databasePath() const {
    return service_ != nullptr ? service_->databasePath()
                               : QDir(config_dir_).filePath(
                                     QStringLiteral("screen_time.db"));
}

QString ScreenTimeController::lastError() const {
    return service_ != nullptr ? service_->lastError() : QString();
}

}  // namespace fennec::host