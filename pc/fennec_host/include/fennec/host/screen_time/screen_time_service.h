// Screen-time collection/persistence service (0.44.0, PC-only). Owns the Win32
// sampler, the pure tracker, the SQLite repository and the 1 Hz tick. Runs on the host
// main thread; the page reads in-memory snapshots and the weekly history from SQLite.
#pragma once

#include <QDate>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTime>
#include <QTimer>
#include <QVector>

#include <memory>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/domain/screen_time/screen_time_break_evaluator.h"
#include "fennec/domain/screen_time/screen_time_limit_evaluator.h"
#include "fennec/domain/screen_time/screen_time_model.h"
#include "fennec/domain/screen_time/screen_time_tracker.h"

namespace fennec::platform {
class DesktopMonitor;
class InputStatsMonitor;
}

namespace fennec::host {

class SqliteScreenTimeRepository;

class ScreenTimeService : public QObject {
    Q_OBJECT

public:
    explicit ScreenTimeService(QString config_dir,
                               const fennec::domain::AgentSettings& settings,
                               QObject* parent = nullptr);
    ~ScreenTimeService() override;

    ScreenTimeService(const ScreenTimeService&) = delete;
    ScreenTimeService& operator=(const ScreenTimeService&) = delete;

    void start();
    void stop();
    void setSettings(const fennec::domain::AgentSettings& settings);

    [[nodiscard]] fennec::domain::ScreenTimeToday today() const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeDaySummary> days(int count) const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeAppUsage> appUsage(
        const QDate& start, const QDate& end) const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeInputDay> inputDays(int count) const;
    // Aggregated heatmap counts for the last `days` local days (today from memory).
    [[nodiscard]] fennec::domain::ScreenTimeInputHeat inputHeat(int days) const;
    // Aspect ratio of the current virtual desktop for drawing the pointer grid.
    [[nodiscard]] double pointerAspect() const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeLimit> limits() const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeBreakReminder> breakReminders() const;
    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] QString lastError() const { return last_error_; }
    [[nodiscard]] bool trackingEnabled() const { return settings_.screen_time_enabled; }

    void clearUsage();
    void prune();

signals:
    void notice(fennec::domain::ScreenTimeNotice notice);
    void changed();

private:
    void onTick();
    void flush(bool force);
    void loadDay(const QString& day);
    void openRepository();
    void applySettings(const fennec::domain::AgentSettings& previous);
    void startMonitor();
    void stopMonitor();
    void evaluateNotices();
    void checkQuietHours();
    void persistNotice(const fennec::domain::ScreenTimeNotice& notice);
    void clearLimitFired(const QString& app_key);
    [[nodiscard]] bool quietWindowActive(const QTime& now) const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeLimit> domainLimits() const;
    [[nodiscard]] QVector<fennec::domain::ScreenTimeBreakReminder> domainBreakReminders() const;
    void mergePendingRows(fennec::domain::ScreenTimeFlushBatch* batch);
    void mergePendingHeat(fennec::domain::ScreenTimeFlushBatch* batch);

    QString config_dir_;
    fennec::domain::AgentSettings settings_;
    std::unique_ptr<SqliteScreenTimeRepository> repository_;
    std::unique_ptr<fennec::platform::DesktopMonitor> monitor_;
    std::unique_ptr<fennec::platform::InputStatsMonitor> input_monitor_;
    fennec::domain::ScreenTimeTracker tracker_;
    fennec::domain::ScreenTimeLimitEvaluator evaluator_;
    fennec::domain::ScreenTimeBreakEvaluator break_evaluator_;
    fennec::domain::ScreenTimeBreakEvaluator::State break_state_;
    QTimer timer_;
    QSet<QString> fired_;
    QVector<fennec::domain::ScreenTimeUsageRow> pending_rows_;
    QVector<fennec::domain::ScreenTimeKeyHeatRow> pending_key_rows_;
    QVector<fennec::domain::ScreenTimePointerHeatRow> pending_pointer_rows_;
    QDate last_prune_day_;
    QString last_error_;
    bool started_ = false;
    bool monitor_running_ = false;
    bool quiet_active_ = false;
    int ticks_since_flush_ = 0;
    int ticks_since_changed_ = 0;
};

}  // namespace fennec::host