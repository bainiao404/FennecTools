// PC screen-time page (0.44.0): today's ring/usage composition, 7-day + 24-hour
// chart, app ranking, per-app limits and quiet-hours reminder. Data comes from
// ScreenTimeController; this page never touches Win32 or SQLite directly.
#pragma once

#include <QFileIconProvider>
#include <QHash>
#include <QIcon>
#include <QWidget>

#include "components/input_heatmap_widgets.h"
#include "fennec/domain/config/agent_settings.h"
#include "fennec/domain/screen_time/screen_time_model.h"

class QCheckBox;
class QHideEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QTimer;

namespace fennec::host {
class ScreenTimeController;
}

namespace fennec::ui {

class ScreenTimeRing;
class StackedUsageBar;
class UsageBarChart;

class ScreenTimePage : public QWidget {
    Q_OBJECT

public:
    explicit ScreenTimePage(fennec::host::ScreenTimeController* controller,
                            QWidget* parent = nullptr);

    void refresh();
    void setDarkTheme(bool dark);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void buildUi();
    void buildHero(QWidget* parent);
    void buildChart(QWidget* parent);
    void buildRanking(QWidget* parent);
    void buildInputStats(QWidget* parent);
    void buildHeatHeader(QWidget* parent);
    void buildKeyboardHeat(QWidget* parent);
    void buildPointerHeat(QWidget* parent);
    void buildLimits(QWidget* parent);
    void buildBreakReminders(QWidget* parent);
    void buildQuietHours(QWidget* parent);
    void refreshHero();
    void refreshChart();
    void refreshRanking();
    void refreshInputStats();
    void refreshHeatmaps();
    void refreshLimits();
    void refreshBreakReminders();
    void refreshQuietHours();
    void rebuildRanking();
    void rebuildLimits();
    void openSettings();
    void openAddLimit();
    void openBreakReminderDialog(const QString& edit_key = QString());
    void openAppDetail(const QString& app_key);
    [[nodiscard]] QIcon iconFor(const QString& app_key, const QString& exe_path,
                                const QString& display_name) const;
    [[nodiscard]] QString formatDuration(qint64 ms) const;
    [[nodiscard]] QString formatCompact(qint64 ms) const;
    [[nodiscard]] QString stateText(fennec::domain::ScreenTimeState state) const;
    [[nodiscard]] QString stateTone(fennec::domain::ScreenTimeState state) const;
    void updateStatusTag();

    fennec::host::ScreenTimeController* controller_ = nullptr;
    bool dark_ = false;
    bool chart_day_mode_ = false;
    bool week_ranking_ = false;
    bool updating_ = false;
    int heat_days_ = 1;
    HeatLayer pointer_layer_ = HeatLayer::Both;

    fennec::domain::ScreenTimeToday today_;
    QVector<fennec::domain::ScreenTimeDaySummary> week_;
    QVector<fennec::domain::ScreenTimeLimit> limits_;
    QVector<fennec::domain::AgentScreenTimeBreakReminder> break_reminders_;
    QVector<fennec::domain::ScreenTimeAppUsage> ranking_apps_;

    QLabel* durationLabel_ = nullptr;
    QLabel* goalLabel_ = nullptr;
    QLabel* metaLabel_ = nullptr;
    QLabel* statusTag_ = nullptr;
    QLabel* chartSummaryLabel_ = nullptr;
    QLabel* stackedLegend_ = nullptr;
    QLabel* inputKeyLabel_ = nullptr;
    QLabel* inputClickLabel_ = nullptr;
    QLabel* inputWheelLabel_ = nullptr;
    QLabel* inputMoveLabel_ = nullptr;
    QLabel* inputWeekLabel_ = nullptr;
    QLabel* inputStatusLabel_ = nullptr;
    QLabel* keyboardHeatStats_ = nullptr;
    QLabel* pointerHeatStats_ = nullptr;
    QLabel* heatHeaderHint_ = nullptr;
    QLabel* quietStatus_ = nullptr;
    ScreenTimeRing* ring_ = nullptr;
    StackedUsageBar* stacked_ = nullptr;
    UsageBarChart* chart_ = nullptr;
    QWidget* rankingHost_ = nullptr;
    QWidget* limitsHost_ = nullptr;
    QWidget* breakHost_ = nullptr;
    QPushButton* addBreakButton_ = nullptr;
    KeyboardHeatmapWidget* keyboardHeat_ = nullptr;
    PointerHeatmapWidget* pointerHeat_ = nullptr;
    QPushButton* addLimitButton_ = nullptr;
    QPushButton* settingsButton_ = nullptr;
    QPushButton* chartWeekButton_ = nullptr;
    QPushButton* chartDayButton_ = nullptr;
    QPushButton* rankTodayButton_ = nullptr;
    QPushButton* rankWeekButton_ = nullptr;
    QCheckBox* quietCheck_ = nullptr;
    QLineEdit* quietStart_ = nullptr;
    QLineEdit* quietEnd_ = nullptr;
    QTimer* refreshTimer_ = nullptr;
    QFileIconProvider iconProvider_;
    mutable QHash<QString, QIcon> iconCache_;
};

}  // namespace fennec::ui