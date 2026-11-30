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

#include "st/domain/config/agent_settings.h"
#include "st/domain/screen_time/screen_time_break_evaluator.h"
#include "st/domain/screen_time/screen_time_limit_evaluator.h"
#include "st/domain/screen_time/screen_time_model.h"
#include "st/domain/screen_time/screen_time_tracker.h"

namespace st::platform {
class DesktopMonitor;
class InputStatsMonitor;
}

namespace st::host {

class SqliteScreenTimeRepository;

class ScreenTimeService : public QObject {
    Q_OBJECT

public:
    explicit ScreenTimeService(QString config_dir,
                               const st::domain::AgentSettings& settings,
                               QObject* parent = nullptr);
    ~ScreenTimeService() override;

    ScreenTimeService(const ScreenTimeService&) = delete;
    ScreenTimeService& operator=(const ScreenTimeService&) = delete;

    void start();
    void stop();
    void setSettings(const st::domain::AgentSettings& settings);

    [[nodiscard]] st::domain::ScreenTimeToday today() const;
    [[nodiscard]] QVector<st::domain::ScreenTimeDaySummary> days(int count) const;
    [[nodiscard]] QVector<st::domain::ScreenTimeAppUsage> appUsage(
        const QDate& start, const QDate& end) const;
    [[nodiscard]] QVector<st::domain::ScreenTimeInputDay> inputDays(int count) const;
    // Aggregated heatmap counts for the last `days` local days (today from memory).
    [[nodiscard]] st::domain::ScreenTimeInputHeat inputHeat(int days) const;
    // Aspect ratio of the current virtual desktop for drawing the pointer grid.
    [[nodiscard]] double pointerAspect() const;
    [[nodiscard]] QVector<st::domain::ScreenTimeLimit> limits() const;
    [[nodiscard]] QVector<st::domain::ScreenTimeBreakReminder> breakReminders() const;
    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] QString lastError() const { return last_error_; }
    [[nodiscard]] bool trackingEnabled() const { return settings_.screen_time_enabled; }

    void clearUsage();
    void prune();

signals:
    void notice(st::domain::ScreenTimeNotice notice);
    void changed();

private:
    void onTick();
    void flush(bool force);
    void loadDay(const QString& day);
    void openRepository();
    void applySettings(const st::domain::AgentSettings& previous);
    void startMonitor();
    void stopMonitor();
    void evaluateNotices();
    void checkQuietHours();
    void persistNotice(const st::domain::ScreenTimeNotice& notice);
    void clearLimitFired(const QString& app_key);
    [[nodiscard]] bool quietWindowActive(const QTime& now) const;
    [[nodiscard]] QVector<st::domain::ScreenTimeLimit> domainLimits() const;
    [[nodiscard]] QVector<st::domain::ScreenTimeBreakReminder> domainBreakReminders() const;
    void mergePendingRows(st::domain::ScreenTimeFlushBatch* batch);
    void mergePendingHeat(st::domain::ScreenTimeFlushBatch* batch);

    QString config_dir_;
    st::domain::AgentSettings settings_;
    std::unique_ptr<SqliteScreenTimeRepository> repository_;
    std::unique_ptr<st::platform::DesktopMonitor> monitor_;
    std::unique_ptr<st::platform::InputStatsMonitor> input_monitor_;
    st::domain::ScreenTimeTracker tracker_;
    st::domain::ScreenTimeLimitEvaluator evaluator_;
    st::domain::ScreenTimeBreakEvaluator break_evaluator_;
    st::domain::ScreenTimeBreakEvaluator::State break_state_;
    QTimer timer_;
    QSet<QString> fired_;
    QVector<st::domain::ScreenTimeUsageRow> pending_rows_;
    QVector<st::domain::ScreenTimeKeyHeatRow> pending_key_rows_;
    QVector<st::domain::ScreenTimePointerHeatRow> pending_pointer_rows_;
    QDate last_prune_day_;
    QString last_error_;
    bool started_ = false;
    bool monitor_running_ = false;
    bool quiet_active_ = false;
    int ticks_since_flush_ = 0;
    int ticks_since_changed_ = 0;
};

}  // namespace st::host