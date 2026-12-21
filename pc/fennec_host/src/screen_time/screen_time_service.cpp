#include "fennec/host/screen_time/screen_time_service.h"

#include <QDate>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QHash>
#include <QTime>

#include <algorithm>
#include <utility>

#include "fennec/host/screen_time/sqlite_screen_time_repository.h"
#include "fennec/platform/desktop_monitor.h"
#include "fennec/platform/input_stats_monitor.h"

namespace fennec::host {
namespace {

const fennec::domain::AgentScreenTimeLimit* find_limit(
    const QVector<fennec::domain::AgentScreenTimeLimit>& limits, const QString& app_key) {
    for (const auto& limit : limits) {
        if (limit.app_key == app_key) return &limit;
    }
    return nullptr;
}

QString row_key(const fennec::domain::ScreenTimeUsageRow& row) {
    return row.day + QLatin1Char('|') + QString::number(row.hour) + QLatin1Char('|') +
           row.app_key;
}

}  // namespace

ScreenTimeService::ScreenTimeService(QString config_dir,
                                     const fennec::domain::AgentSettings& settings,
                                     QObject* parent)
    : QObject(parent),
      config_dir_(std::move(config_dir)),
      settings_(settings),
      repository_(std::make_unique<SqliteScreenTimeRepository>(
          QDir(config_dir_).filePath(QStringLiteral("screen_time.db")))) {
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &ScreenTimeService::onTick);
    tracker_.set_config(fennec::domain::ScreenTimeConfig{
        settings_.screen_time_enabled, settings_.screen_time_idle_seconds,
        settings_.screen_time_daily_goal_minutes});
}

ScreenTimeService::~ScreenTimeService() {
    stop();
    repository_.reset();
}

void ScreenTimeService::start() {
    if (started_) return;
    started_ = true;
    tracker_.set_config(fennec::domain::ScreenTimeConfig{
        settings_.screen_time_enabled, settings_.screen_time_idle_seconds,
        settings_.screen_time_daily_goal_minutes});
    openRepository();
    loadDay(QDate::currentDate().toString(Qt::ISODate));
    applySettings(settings_);
    timer_.start();
    if (repository_ != nullptr && repository_->isOpen()) prune();
}

void ScreenTimeService::stop() {
    if (!started_) return;
    flush(true);
    timer_.stop();
    stopMonitor();
    if (input_monitor_ != nullptr) {
        input_monitor_->set_enabled(false);
        input_monitor_->stop();
    }
    started_ = false;
}

void ScreenTimeService::setSettings(const fennec::domain::AgentSettings& settings) {
    const fennec::domain::AgentSettings previous = settings_;
    settings_ = settings;
    applySettings(previous);
}

void ScreenTimeService::applySettings(const fennec::domain::AgentSettings& previous) {
    tracker_.set_config(fennec::domain::ScreenTimeConfig{
        settings_.screen_time_enabled, settings_.screen_time_idle_seconds,
        settings_.screen_time_daily_goal_minutes});

    for (const auto& limit : settings_.screen_time_limits) {
        const fennec::domain::AgentScreenTimeLimit* old = find_limit(previous.screen_time_limits,
                                                             limit.app_key);
        if (old == nullptr || old->daily_minutes != limit.daily_minutes ||
            old->enabled != limit.enabled) {
            clearLimitFired(limit.app_key);
        }
    }

    if (previous.screen_time_daily_goal_minutes !=
        settings_.screen_time_daily_goal_minutes) {
        fired_.remove(QStringLiteral("goal|"));
        if (repository_ != nullptr && repository_->isOpen() && tracker_.has_day()) {
            QString error;
            if (!repository_->clearFired(tracker_.current_day(), QStringLiteral("goal"),
                                         QString(), &error)) {
                qWarning().noquote() << "[screen-time] clear goal fired:" << error;
            }
        }
    }

    if (previous.screen_time_quiet_enabled != settings_.screen_time_quiet_enabled ||
        previous.screen_time_quiet_start != settings_.screen_time_quiet_start ||
        previous.screen_time_quiet_end != settings_.screen_time_quiet_end) {
        quiet_active_ = false;
    }

    // A new run starts after re-enabling or changing the per-app thresholds.
    if (previous.screen_time_enabled != settings_.screen_time_enabled ||
        !(previous.screen_time_break_reminders ==
          settings_.screen_time_break_reminders)) {
        break_state_ = {};
    }

    if (settings_.screen_time_enabled) {
        if (!tracker_.has_day()) {
            loadDay(QDate::currentDate().toString(Qt::ISODate));
        }
        startMonitor();
    } else {
        flush(true);
        stopMonitor();
    }

    const bool input_enabled = settings_.screen_time_enabled &&
                               settings_.screen_time_input_stats_enabled &&
                               monitor_running_;
    if (input_enabled) {
        if (input_monitor_ == nullptr) {
            input_monitor_ = std::make_unique<fennec::platform::InputStatsMonitor>();
        }
        if (!input_monitor_->running()) {
            QString error;
            if (!input_monitor_->start(&error)) {
                last_error_ = error;
                qWarning().noquote() << "[screen-time] input monitor unavailable:" << error;
            }
        }
        if (input_monitor_->running()) {
            input_monitor_->set_enabled(true);
            input_monitor_->set_detailed_enabled(
                settings_.screen_time_input_heatmap_enabled);
        }
    } else if (input_monitor_ != nullptr) {
        input_monitor_->set_enabled(false);
        input_monitor_->stop();
    }
    emit changed();
}

void ScreenTimeService::onTick() {
    if (!started_) return;
    checkQuietHours();
    if (!settings_.screen_time_enabled || !monitor_running_ || monitor_ == nullptr) {
        return;
    }

    const fennec::domain::ScreenTimeSample sample = monitor_->sample();
    if (!tracker_.has_day()) {
        loadDay(sample.day);
    } else if (sample.day != tracker_.current_day()) {
        flush(true);
        loadDay(sample.day);
        prune();
    }
    tracker_.tick(sample);
    if (input_monitor_ != nullptr && input_monitor_->running()) {
        const bool input_active =
            sample.session_active && !sample.locked && sample.display_on;
        if (input_active) input_monitor_->sample_pointer_cell();
        const fennec::platform::InputStatsSnapshot delta = input_monitor_->take_delta();
        if (input_active) {
            fennec::domain::ScreenTimeInputStats input;
            input.key_presses = static_cast<qint64>(delta.key_presses);
            input.mouse_clicks = static_cast<qint64>(delta.mouse_clicks);
            input.wheel_notches = static_cast<qint64>(delta.wheel_notches);
            input.mouse_move_px = static_cast<qint64>(delta.mouse_move_px);
            const int hour = QDateTime::fromMSecsSinceEpoch(sample.wall_ms).time().hour();
            tracker_.add_input(hour, input);

            fennec::domain::ScreenTimeInputHeat heat;
            for (auto it = delta.key_counts.cbegin(); it != delta.key_counts.cend(); ++it) {
                heat.keys.insert(it.key(), static_cast<qint64>(it.value()));
            }
            for (auto it = delta.move_cells.cbegin(); it != delta.move_cells.cend(); ++it) {
                heat.move_cells.insert(it.key(), static_cast<qint64>(it.value()));
            }
            for (auto it = delta.click_cells.cbegin(); it != delta.click_cells.cend();
                 ++it) {
                heat.click_cells.insert(it.key(), static_cast<qint64>(it.value()));
            }
            tracker_.add_input_heat(heat);
        }
    }
    evaluateNotices();

    ++ticks_since_flush_;
    if (ticks_since_flush_ >= 60) {
        ticks_since_flush_ = 0;
        flush(false);
    }
    ++ticks_since_changed_;
    if (ticks_since_changed_ >= 30) {
        ticks_since_changed_ = 0;
        emit changed();
    }
}

void ScreenTimeService::flush(bool force) {
    if (!tracker_.has_day()) return;
    fennec::domain::ScreenTimeFlushBatch batch = tracker_.take_flush_batch();
    mergePendingRows(&batch);
    mergePendingHeat(&batch);

    if (repository_ == nullptr || !repository_->isOpen()) openRepository();
    if (repository_ != nullptr && repository_->isOpen()) {
        QString error;
        if (repository_->saveDay(batch, &error)) {
            pending_rows_.clear();
            pending_key_rows_.clear();
            pending_pointer_rows_.clear();
        } else {
            pending_rows_ = batch.rows;
            pending_key_rows_ = batch.key_heat_rows;
            pending_pointer_rows_ = batch.pointer_heat_rows;
            last_error_ = error;
            qWarning().noquote() << "[screen-time] save failed:" << error;
        }
    } else {
        pending_rows_ = batch.rows;
        pending_key_rows_ = batch.key_heat_rows;
        pending_pointer_rows_ = batch.pointer_heat_rows;
    }
    if (force) emit changed();
}

void ScreenTimeService::loadDay(const QString& day) {
    if (day.isEmpty()) return;
    if (repository_ == nullptr || !repository_->isOpen()) openRepository();
    fennec::domain::ScreenTimeLoadResult loaded;
    loaded.summary.day = day;
    if (repository_ != nullptr && repository_->isOpen()) {
        QString error;
        if (!repository_->loadDay(day, &loaded, &error)) {
            last_error_ = error;
            qWarning().noquote() << "[screen-time] load failed:" << error;
        }
    }
    tracker_.load(loaded);
    fired_.clear();
    if (repository_ != nullptr && repository_->isOpen()) {
        QString error;
        if (!repository_->loadFired(day, &fired_, &error)) {
            qWarning().noquote() << "[screen-time] load fired:" << error;
        }
    }
    ticks_since_flush_ = 0;
    ticks_since_changed_ = 0;
    quiet_active_ = quietWindowActive(QTime::currentTime());
    break_state_ = {};
}

void ScreenTimeService::openRepository() {
    if (repository_ == nullptr || repository_->isOpen()) return;
    QString error;
    if (!repository_->open(&error)) {
        last_error_ = error;
        qWarning().noquote() << "[screen-time] database unavailable:" << error;
    }
}

void ScreenTimeService::startMonitor() {
    if (monitor_running_) return;
    if (monitor_ == nullptr) monitor_ = std::make_unique<fennec::platform::DesktopMonitor>();
    QString error;
    if (!monitor_->start(&error)) {
        last_error_ = error;
        qWarning().noquote() << "[screen-time] monitor unavailable:" << error;
        return;
    }
    monitor_running_ = true;
}

void ScreenTimeService::stopMonitor() {
    if (monitor_ != nullptr && monitor_running_) monitor_->stop();
    monitor_running_ = false;
}

void ScreenTimeService::evaluateNotices() {
    const fennec::domain::ScreenTimeToday today = tracker_.snapshot();
    const auto notices =
        evaluator_.evaluate(today, domainLimits(),
                            settings_.screen_time_daily_goal_minutes, &fired_);
    for (const auto& item : notices) {
        persistNotice(item);
        emit notice(item);
    }
    // Continuous-use reminders are per uninterrupted run; no persistence.
    const auto break_notice = break_evaluator_.evaluate(
        today, domainBreakReminders(), &break_state_);
    if (break_notice.has_value()) emit notice(*break_notice);
}

void ScreenTimeService::checkQuietHours() {
    if (!settings_.screen_time_quiet_enabled) {
        quiet_active_ = false;
        return;
    }
    const bool active = quietWindowActive(QTime::currentTime());
    if (active && !quiet_active_) {
        quiet_active_ = true;
        fennec::domain::ScreenTimeNotice item;
        item.kind = fennec::domain::ScreenTimeNoticeKind::QuietHours;
        emit notice(item);
    } else if (!active) {
        quiet_active_ = false;
    }
}

void ScreenTimeService::persistNotice(const fennec::domain::ScreenTimeNotice& notice) {
    if (repository_ == nullptr || !repository_->isOpen() || !tracker_.has_day()) return;
    const QString day = tracker_.current_day();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QString error;
    auto add = [&](const QString& kind, const QString& ref) {
        if (!repository_->addFired(day, kind, ref, now, &error)) {
            qWarning().noquote() << "[screen-time] fired save:" << error;
        }
    };
    switch (notice.kind) {
        case fennec::domain::ScreenTimeNoticeKind::Limit80:
            add(QStringLiteral("limit80"), notice.app_key);
            break;
        case fennec::domain::ScreenTimeNoticeKind::Limit100:
            add(QStringLiteral("limit80"), notice.app_key);
            add(QStringLiteral("limit100"), notice.app_key);
            break;
        case fennec::domain::ScreenTimeNoticeKind::DailyGoal:
            add(QStringLiteral("goal"), QString());
            break;
        case fennec::domain::ScreenTimeNoticeKind::QuietHours:
        case fennec::domain::ScreenTimeNoticeKind::BreakReminder:
            break;
    }
}

void ScreenTimeService::clearLimitFired(const QString& app_key) {
    const QString normalized = fennec::domain::normalize_screen_time_app_key(app_key);
    fired_.remove(QStringLiteral("limit80|") + normalized);
    fired_.remove(QStringLiteral("limit100|") + normalized);
    if (repository_ != nullptr && repository_->isOpen() && tracker_.has_day()) {
        QString error;
        if (!repository_->clearLimitFired(tracker_.current_day(), normalized, &error)) {
            qWarning().noquote() << "[screen-time] clear limit fired:" << error;
        }
    }
}

bool ScreenTimeService::quietWindowActive(const QTime& now) const {
    return fennec::domain::screen_time_quiet_window_active(
        settings_.screen_time_quiet_start, settings_.screen_time_quiet_end, now);
}

QVector<fennec::domain::ScreenTimeLimit> ScreenTimeService::domainLimits() const {
    QVector<fennec::domain::ScreenTimeLimit> out;
    out.reserve(settings_.screen_time_limits.size());
    for (const auto& limit : settings_.screen_time_limits) {
        fennec::domain::ScreenTimeLimit converted;
        converted.app_key =
            fennec::domain::normalize_screen_time_app_key(limit.app_key);
        converted.display_name = limit.display_name;
        converted.daily_minutes = limit.daily_minutes;
        converted.enabled = limit.enabled;
        out.push_back(converted);
    }
    return out;
}

QVector<fennec::domain::ScreenTimeBreakReminder>
ScreenTimeService::domainBreakReminders() const {
    QVector<fennec::domain::ScreenTimeBreakReminder> out;
    out.reserve(settings_.screen_time_break_reminders.size());
    for (const auto& reminder : settings_.screen_time_break_reminders) {
        fennec::domain::ScreenTimeBreakReminder converted;
        converted.app_key =
            fennec::domain::normalize_screen_time_app_key(reminder.app_key);
        converted.display_name = reminder.display_name;
        converted.minutes = reminder.minutes;
        out.push_back(converted);
    }
    return out;
}

void ScreenTimeService::mergePendingRows(fennec::domain::ScreenTimeFlushBatch* batch) {
    if (batch == nullptr || pending_rows_.isEmpty()) return;
    QVector<fennec::domain::ScreenTimeUsageRow> merged;
    QHash<QString, int> index;
    const auto add = [&](const fennec::domain::ScreenTimeUsageRow& row, bool overwrite) {
        const QString key = row_key(row);
        const auto it = index.constFind(key);
        if (it == index.cend()) {
            index.insert(key, merged.size());
            merged.push_back(row);
        } else if (overwrite) {
            merged[it.value()] = row;
        }
    };
    for (const auto& row : pending_rows_) add(row, false);
    for (const auto& row : batch->rows) add(row, true);
    batch->rows = merged;
    pending_rows_.clear();
}

void ScreenTimeService::mergePendingHeat(fennec::domain::ScreenTimeFlushBatch* batch) {
    if (batch == nullptr) return;
    if (!pending_key_rows_.isEmpty()) {
        QHash<QString, fennec::domain::ScreenTimeKeyHeatRow> merged;
        const auto key_of = [](const fennec::domain::ScreenTimeKeyHeatRow& row) {
            return row.day + QLatin1Char('|') + QString::number(row.key_code);
        };
        for (const auto& row : pending_key_rows_) merged.insert(key_of(row), row);
        // Newer rows carry the larger absolute count for the same day/key.
        for (const auto& row : batch->key_heat_rows) merged.insert(key_of(row), row);
        batch->key_heat_rows.clear();
        for (auto it = merged.cbegin(); it != merged.cend(); ++it) {
            batch->key_heat_rows.push_back(it.value());
        }
        pending_key_rows_.clear();
    }
    if (!pending_pointer_rows_.isEmpty()) {
        QHash<QString, fennec::domain::ScreenTimePointerHeatRow> merged;
        const auto key_of = [](const fennec::domain::ScreenTimePointerHeatRow& row) {
            return row.day + QLatin1Char('|') + QString::number(row.kind) +
                   QLatin1Char('|') + QString::number(row.cell);
        };
        for (const auto& row : pending_pointer_rows_) merged.insert(key_of(row), row);
        for (const auto& row : batch->pointer_heat_rows) merged.insert(key_of(row), row);
        batch->pointer_heat_rows.clear();
        for (auto it = merged.cbegin(); it != merged.cend(); ++it) {
            batch->pointer_heat_rows.push_back(it.value());
        }
        pending_pointer_rows_.clear();
    }
}

fennec::domain::ScreenTimeToday ScreenTimeService::today() const {
    const QString day = QDate::currentDate().toString(Qt::ISODate);
    if (!tracker_.has_day() || tracker_.current_day() != day) {
        fennec::domain::ScreenTimeToday empty;
        empty.summary.day = day;
        empty.state = settings_.screen_time_enabled && started_
                          ? fennec::domain::ScreenTimeState::Tracking
                          : fennec::domain::ScreenTimeState::Disabled;
        return empty;
    }
    fennec::domain::ScreenTimeToday out = tracker_.snapshot();
    if (!settings_.screen_time_enabled) out.state = fennec::domain::ScreenTimeState::Disabled;

    QHash<QString, const fennec::domain::AgentScreenTimeLimit*> limits;
    for (const auto& limit : settings_.screen_time_limits) {
        limits.insert(fennec::domain::normalize_screen_time_app_key(limit.app_key), &limit);
    }
    for (auto& app : out.apps) {
        const auto it = limits.constFind(app.app_key);
        if (it == limits.cend()) continue;
        app.limit_minutes = it.value()->daily_minutes;
        app.limit_enabled = it.value()->enabled;
    }
    return out;
}

QVector<fennec::domain::ScreenTimeDaySummary> ScreenTimeService::days(int count) const {
    QVector<fennec::domain::ScreenTimeDaySummary> out;
    if (count <= 0) return out;
    const QDate end = QDate::currentDate();
    const QDate start = end.addDays(-(count - 1));
    QHash<QString, fennec::domain::ScreenTimeDaySummary> by_day;
    if (repository_ != nullptr && repository_->isOpen()) {
        QVector<fennec::domain::ScreenTimeDaySummary> loaded;
        QString error;
        if (repository_->queryDayRange(start, end, &loaded, &error)) {
            for (const auto& day : loaded) by_day.insert(day.day, day);
        } else {
            qWarning().noquote() << "[screen-time] query days:" << error;
        }
    }
    for (QDate day = start; day <= end; day = day.addDays(1)) {
        const QString key = day.toString(Qt::ISODate);
        auto it = by_day.constFind(key);
        if (it != by_day.cend()) {
            out.push_back(it.value());
        } else if (day == end && tracker_.has_day() && tracker_.current_day() == key) {
            out.push_back(tracker_.summary());
        } else {
            fennec::domain::ScreenTimeDaySummary empty;
            empty.day = key;
            out.push_back(empty);
        }
    }
    return out;
}

QVector<fennec::domain::ScreenTimeAppUsage> ScreenTimeService::appUsage(
    const QDate& start, const QDate& end) const {
    QVector<fennec::domain::ScreenTimeAppUsage> out;
    if (!start.isValid() || !end.isValid() || start > end) return out;
    if (repository_ != nullptr && repository_->isOpen()) {
        QString error;
        if (!repository_->queryAppUsage(start, end, &out, &error)) {
            qWarning().noquote() << "[screen-time] query apps:" << error;
            out.clear();
        }
    }
    const QDate today = QDate::currentDate();
    if (out.isEmpty() && today >= start && today <= end && tracker_.has_day() &&
        tracker_.current_day() == today.toString(Qt::ISODate)) {
        out = tracker_.snapshot().apps;
    }

    QHash<QString, const fennec::domain::AgentScreenTimeLimit*> limits;
    for (const auto& limit : settings_.screen_time_limits) {
        limits.insert(fennec::domain::normalize_screen_time_app_key(limit.app_key), &limit);
    }
    for (auto& app : out) {
        const auto it = limits.constFind(app.app_key);
        if (it == limits.cend()) continue;
        app.limit_minutes = it.value()->daily_minutes;
        app.limit_enabled = it.value()->enabled;
    }
    return out;
}

QVector<fennec::domain::ScreenTimeLimit> ScreenTimeService::limits() const {
    return domainLimits();
}

QVector<fennec::domain::ScreenTimeBreakReminder>
ScreenTimeService::breakReminders() const {
    return domainBreakReminders();
}

fennec::domain::ScreenTimeInputHeat ScreenTimeService::inputHeat(int days) const {
    fennec::domain::ScreenTimeInputHeat out;
    if (days <= 0) return out;
    const QDate today = QDate::currentDate();
    const QDate start = today.addDays(-(days - 1));
    const QString today_text = today.toString(Qt::ISODate);
    const bool live_today =
        tracker_.has_day() && tracker_.current_day() == today_text;
    const QDate db_end = live_today ? today.addDays(-1) : today;
    if (repository_ != nullptr && repository_->isOpen() && start <= db_end) {
        QString error;
        if (!repository_->queryHeatRange(start, db_end, &out, &error)) {
            qWarning().noquote() << "[screen-time] query heat:" << error;
            out = fennec::domain::ScreenTimeInputHeat{};
        }
    }
    // Today's in-memory totals are absolute (loaded + live), so they replace the
    // database's partial 60 s snapshots without double counting.
    if (live_today) out.add(tracker_.snapshot().heat);
    return out;
}

double ScreenTimeService::pointerAspect() const {
    return fennec::platform::InputStatsMonitor::virtual_screen_aspect();
}

QVector<fennec::domain::ScreenTimeInputDay> ScreenTimeService::inputDays(int count) const {
    QVector<fennec::domain::ScreenTimeInputDay> out;
    if (count <= 0) return out;
    const QDate end = QDate::currentDate();
    const QDate start = end.addDays(-(count - 1));
    QHash<QString, fennec::domain::ScreenTimeInputStats> by_day;
    if (repository_ != nullptr && repository_->isOpen()) {
        QVector<fennec::domain::ScreenTimeInputDay> loaded;
        QString error;
        if (repository_->queryInputRange(start, end, &loaded, &error)) {
            for (const auto& day : loaded) by_day.insert(day.day, day.stats);
        } else {
            qWarning().noquote() << "[screen-time] query input days:" << error;
        }
    }
    for (QDate day = start; day <= end; day = day.addDays(1)) {
        const QString key = day.toString(Qt::ISODate);
        fennec::domain::ScreenTimeInputDay entry;
        entry.day = key;
        const auto it = by_day.constFind(key);
        if (it != by_day.cend()) {
            entry.stats = it.value();
        } else if (day == end && tracker_.has_day() && tracker_.current_day() == key) {
            entry.stats = tracker_.snapshot().input;
        }
        out.push_back(entry);
    }
    return out;
}

QString ScreenTimeService::databasePath() const {
    return repository_ != nullptr
               ? repository_->databasePath()
               : QDir(config_dir_).filePath(QStringLiteral("screen_time.db"));
}

void ScreenTimeService::clearUsage() {
    if (input_monitor_ != nullptr) {
        const auto discarded = input_monitor_->take_delta();
        Q_UNUSED(discarded);
    }
    if (repository_ != nullptr && repository_->isOpen()) {
        QString error;
        if (!repository_->clearUsage(&error)) {
            last_error_ = error;
            qWarning().noquote() << "[screen-time] clear usage:" << error;
        }
    }
    pending_rows_.clear();
    pending_key_rows_.clear();
    pending_pointer_rows_.clear();
    tracker_.start_day(QDate::currentDate().toString(Qt::ISODate));
    fired_.clear();
    break_state_ = {};
    emit changed();
}

void ScreenTimeService::prune() {
    if (repository_ == nullptr || !repository_->isOpen()) return;
    const QDate today = QDate::currentDate();
    if (last_prune_day_ == today) return;
    QString error;
    if (!repository_->prune(today, settings_.screen_time_retention_days, &error)) {
        qWarning().noquote() << "[screen-time] prune:" << error;
    } else {
        last_prune_day_ = today;
    }
}

}  // namespace fennec::host