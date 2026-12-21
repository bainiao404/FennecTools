#include "doctest/doctest.h"

#include <QDir>
#include <QObject>
#include <QString>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/host/screen_time/screen_time_controller.h"

TEST_CASE("screen time controller: settings, limits and fallbacks") {
    fennec::domain::AgentSettings settings;
    settings.screen_time_enabled = false;
    int saves = 0;
    int opened = 0;
    int changed = 0;
    fennec::host::ScreenTimeController controller(
        nullptr, settings, QStringLiteral("C:/tmp/fennectools"),
        [&saves]() {
            ++saves;
            return true;
        },
        [&opened]() { ++opened; });
    QObject::connect(&controller, &fennec::host::ScreenTimeController::changed,
                     [&changed]() { ++changed; });

    controller.setEnabled(true);
    CHECK(settings.screen_time_enabled);
    CHECK(controller.enabled());
    CHECK(saves == 1);

    controller.setIdleSeconds(-1);
    CHECK(settings.screen_time_idle_seconds == 0);
    controller.setIdleSeconds(9999);
    CHECK(settings.screen_time_idle_seconds == 3600);
    controller.setDailyGoalMinutes(5000);
    CHECK(settings.screen_time_daily_goal_minutes == 1440);
    controller.setRetentionDays(1);
    CHECK(settings.screen_time_retention_days == 30);
    controller.setRetentionDays(999);
    CHECK(settings.screen_time_retention_days == 365);

    controller.setQuietWindow(QStringLiteral("09:00"), QStringLiteral("07:00"));
    CHECK(settings.screen_time_quiet_start == QStringLiteral("09:00"));
    CHECK(settings.screen_time_quiet_end == QStringLiteral("07:00"));
    controller.setQuietWindow(QStringLiteral("25:00"), QStringLiteral("07:00"));
    CHECK(settings.screen_time_quiet_start == QStringLiteral("09:00"));

    QString error;
    CHECK(controller.setLimit(QStringLiteral("C:\\Foo\\Bar.EXE"), QString(), 0, true,
                              &error));
    const auto limits = settings.screen_time_limits;
    REQUIRE(limits.size() == 1);
    CHECK(limits.front().daily_minutes == 1);
    CHECK(!limits.front().app_key.isEmpty());
    CHECK(controller.removeLimit(limits.front().app_key));

    CHECK(controller.setBreakReminder(QStringLiteral("C:\\Foo\\Bar.EXE"), QString(), 1,
                                      &error));
    REQUIRE(settings.screen_time_break_reminders.size() == 1);
    CHECK(settings.screen_time_break_reminders.front().minutes == 5);
    CHECK(controller.setBreakReminder(QStringLiteral("C:\\Foo\\Bar.EXE"), QString(), 999,
                                      &error));
    CHECK(settings.screen_time_break_reminders.front().minutes == 480);
    CHECK(controller.removeBreakReminder(
        settings.screen_time_break_reminders.front().app_key));

    controller.openConfigFolder();
    CHECK(opened == 1);
    CHECK(controller.databasePath() ==
          QDir(QStringLiteral("C:/tmp/fennectools"))
              .filePath(QStringLiteral("screen_time.db")));
    CHECK(controller.lastError().isEmpty());
    CHECK(controller.today().state == fennec::domain::ScreenTimeState::Disabled);
    CHECK(controller.limits().isEmpty());
    CHECK(controller.days(7).isEmpty());
    CHECK(controller.pointerAspect() == doctest::Approx(16.0 / 9.0));
    CHECK(changed > 0);
}