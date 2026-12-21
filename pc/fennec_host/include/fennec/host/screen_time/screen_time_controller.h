// Screen-time feature facade (S2B): owns screen-time settings, per-app limits and
// break reminders; data queries delegate to ScreenTimeService. AppController keeps
// only composition and the tray notice forwarding.
#pragma once

#include <QDate>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::host {

class ScreenTimeService;

class ScreenTimeController : public QObject {
    Q_OBJECT

public:
    using SaveSettingsFn = std::function<bool()>;
    using OpenConfigFn = std::function<void()>;

    ScreenTimeController(ScreenTimeService* service,
                         fennec::domain::AgentSettings& settings, QString config_dir,
                         SaveSettingsFn save_settings, OpenConfigFn open_config,
                         QObject* parent = nullptr);

    [[nodiscard]] bool enabled() const { return settings_.screen_time_enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] int idleSeconds() const { return settings_.screen_time_idle_seconds; }
    void setIdleSeconds(int seconds);
    [[nodiscard]] int dailyGoalMinutes() const {
        return settings_.screen_time_daily_goal_minutes;
    }
    void setDailyGoalMinutes(int minutes);
    [[nodiscard]] int retentionDays() const {
        return settings_.screen_time_retention_days;
    }
    void setRetentionDays(int days);
    [[nodiscard]] bool quietEnabled() const {
        return settings_.screen_time_quiet_enabled;
    }
    void setQuietEnabled(bool enabled);
    [[nodiscard]] QString quietStart() const {
        return settings_.screen_time_quiet_start;
    }
    [[nodiscard]] QString quietEnd() const { return settings_.screen_time_quiet_end; }
    void setQuietWindow(const QString& start, const QString& end);
    [[nodiscard]] bool inputStatsEnabled() const {
        return settings_.screen_time_input_stats_enabled;
    }
    void setInputStatsEnabled(bool enabled);
    [[nodiscard]] bool inputHeatmapEnabled() const {
        return settings_.screen_time_input_heatmap_enabled;
    }
    void setInputHeatmapEnabled(bool enabled);

    [[nodiscard]] fennec::domain::ScreenTimeToday today() const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeDaySummary> days(int count) const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeAppUsage> appUsage(
        const QDate& start, const QDate& end) const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeInputDay> inputDays(int count) const;
    [[nodiscard]] fennec::domain::ScreenTimeInputHeat inputHeat(int days) const;
    [[nodiscard]] double pointerAspect() const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeLimit> limits() const;
    [[nodiscard]] QVector<fennec::domain::AgentScreenTimeBreakReminder> breakReminders() const {
        return settings_.screen_time_break_reminders;
    }

    bool setLimit(const QString& app_key, const QString& display_name,
                  int daily_minutes, bool enabled, QString* error = nullptr);
    bool removeLimit(const QString& app_key);
    bool setBreakReminder(const QString& app_key, const QString& display_name,
                          int minutes, QString* error = nullptr);
    bool removeBreakReminder(const QString& app_key);

    void clearUsage();
    void openConfigFolder() const;
    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] QString lastError() const;

signals:
    void changed();

private:
    bool persist();
    void apply();

    ScreenTimeService* service_ = nullptr;
    fennec::domain::AgentSettings& settings_;
    QString config_dir_;
    SaveSettingsFn save_settings_;
    OpenConfigFn open_config_;
};

}  // namespace fennec::host