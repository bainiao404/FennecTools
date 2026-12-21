#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/domain/screen_time/screen_time_model.h"

using fennec::domain::AgentSettings;

TEST_CASE("agent settings: missing file is created with defaults") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("settings.json"));
    QString error;
    const auto settings = AgentSettings::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    CHECK(QFile::exists(path));
    CHECK(settings.move_scale == doctest::Approx(1.0));
    CHECK(settings.device_name.isEmpty());
    CHECK(settings.reconnect_retries == 0);
    CHECK(settings.clipboard_text_enabled);
    CHECK(settings.clipboard_push_on_connect);
    CHECK(settings.clipboard_image_enabled);
    CHECK(settings.clipboard_image_max_kb == 2048);
    CHECK(settings.file_save_directory.isEmpty());
    CHECK(settings.audio_output_mode == QStringLiteral("mirror"));
    CHECK(!settings.mic_auto_takeover);
    CHECK(settings.connection_mode == QStringLiteral("auto"));
    CHECK(settings.lan_server_enabled);
    CHECK(settings.lan_discovery_enabled);
    CHECK(settings.lan_port == 47821);
    CHECK(settings.lan_pair_code.isEmpty());
    CHECK(settings.lan_pc_id.isEmpty());
    CHECK(settings.lan_paired_devices.isEmpty());
}

TEST_CASE("agent settings: reads .NET keys, preserves unknown keys on save") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("settings.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"({
        "moveScale": 1.5,
        "deviceName": "Pad",
        "audioBitrateKbps": 192,
        "customUnknown": {"x": 1},
        "btAddress": "AA:BB:CC:DD:EE:FF",
        "reconnectRetries": 4,
        "clipboardTextEnabled": false,
        "clipboardPushOnConnect": false
    })");
    file.close();

    QString error;
    auto settings = AgentSettings::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    CHECK(settings.move_scale == doctest::Approx(1.5));
    CHECK(settings.device_name == QStringLiteral("Pad"));
    CHECK(settings.address == QStringLiteral("AA:BB:CC:DD:EE:FF"));
    CHECK(settings.reconnect_retries == 4);
    CHECK(!settings.clipboard_text_enabled);
    CHECK(!settings.clipboard_push_on_connect);

    settings.device_name = QStringLiteral("NewPad");
    CHECK(settings.save(path, &error));
    QFile reload(path);
    REQUIRE(reload.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(reload.readAll());
    REQUIRE(doc.isObject());
    const auto object = doc.object();
    CHECK(object.value(QStringLiteral("deviceName")).toString() == QStringLiteral("NewPad"));
    CHECK(object.value(QStringLiteral("audioBitrateKbps")).toInt() == 192);
    CHECK(object.value(QStringLiteral("customUnknown")).toObject().value(QStringLiteral("x")).toInt() == 1);
    CHECK(object.value(QStringLiteral("moveScale")).toDouble() == doctest::Approx(1.5));
}

TEST_CASE("agent settings: invalid values are clamped or fall back") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("settings.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"({"moveScale": 9.0, "reconnectRetries": 5000})");
    file.close();

    QString error;
    const auto settings = AgentSettings::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    CHECK(settings.move_scale == doctest::Approx(3.0));
    CHECK(settings.reconnect_retries == 1000);

    QFile broken(path);
    REQUIRE(broken.open(QIODevice::WriteOnly | QIODevice::Truncate));
    broken.write("{oops");
    broken.close();
    QString broken_error;
    const auto fallback = AgentSettings::loadOrCreate(path, &broken_error);
    CHECK(!broken_error.isEmpty());
    CHECK(fallback.move_scale == doctest::Approx(1.0));
}

TEST_CASE("agent settings: LAN fields round-trip, malformed entries are dropped") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("settings.json"));

    QByteArray token(32, '\0');
    for (int i = 0; i < token.size(); ++i) token[i] = static_cast<char>(i);
    const QString token_b64 = QString::fromLatin1(token.toBase64());

    QJsonObject first;
    first.insert(QStringLiteral("deviceId"), QStringLiteral("00112233445566778899aabbccddeeff"));
    first.insert(QStringLiteral("name"), QStringLiteral("Xiaomi Pad 5 Pro"));
    first.insert(QStringLiteral("token"), token_b64);
    first.insert(QStringLiteral("pairedAt"), 1000);
    first.insert(QStringLiteral("lastSeenAt"), 2000);
    QJsonObject second = first;
    second.insert(QStringLiteral("deviceId"), QStringLiteral("ffeeddccbbaa99887766554433221100"));
    second.insert(QStringLiteral("lastSeenAt"), 1000);
    QJsonObject bad_id = first;
    bad_id.insert(QStringLiteral("deviceId"), QStringLiteral("not-hex"));
    QJsonObject bad_token = first;
    bad_token.insert(QStringLiteral("token"), QStringLiteral("AAAA"));
    QJsonObject zero_time = first;
    zero_time.insert(QStringLiteral("deviceId"), QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    zero_time.insert(QStringLiteral("lastSeenAt"), 0);

    QJsonObject root;
    root.insert(QStringLiteral("connectionMode"), QStringLiteral("lan"));
    root.insert(QStringLiteral("lanServerEnabled"), false);
    root.insert(QStringLiteral("lanDiscoveryEnabled"), false);
    root.insert(QStringLiteral("lanPort"), 51234);
    root.insert(QStringLiteral("lanPairCode"), QStringLiteral("AB12CD34"));
    root.insert(QStringLiteral("lanPcId"), QStringLiteral("00112233445566778899aabbccddeeff"));
    root.insert(QStringLiteral("lanPairedDevices"),
                QJsonArray{first, second, bad_id, bad_token, zero_time});
    root.insert(QStringLiteral("futureKey"), QStringLiteral("keep-me"));

    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(root).toJson());
    file.close();

    QString error;
    auto settings = AgentSettings::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    CHECK(settings.connection_mode == QStringLiteral("lan"));
    CHECK(!settings.lan_server_enabled);
    CHECK(!settings.lan_discovery_enabled);
    CHECK(settings.lan_port == 51234);
    CHECK(settings.lan_pair_code == QStringLiteral("AB12CD34"));
    CHECK(settings.lan_pc_id == QStringLiteral("00112233445566778899aabbccddeeff"));
    REQUIRE(settings.lan_paired_devices.size() == 3);
    CHECK(settings.lan_paired_devices[0].device_id ==
          QStringLiteral("00112233445566778899aabbccddeeff"));
    CHECK(settings.lan_paired_devices[0].token == token);
    CHECK(settings.lan_paired_devices[0].paired_at == 1000);
    CHECK(settings.lan_paired_devices[0].last_seen_at == 2000);
    CHECK(settings.lan_paired_devices[1].device_id ==
          QStringLiteral("ffeeddccbbaa99887766554433221100"));
    CHECK(settings.lan_paired_devices[2].last_seen_at == 0);

    settings.lan_pair_code = QStringLiteral("ZZ99YY88");
    CHECK(settings.save(path, &error));
    QFile reload(path);
    REQUIRE(reload.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(reload.readAll());
    REQUIRE(doc.isObject());
    const auto saved = doc.object();
    CHECK(saved.value(QStringLiteral("lanPort")).toInt() == 51234);
    CHECK(saved.value(QStringLiteral("lanPairCode")).toString() == QStringLiteral("ZZ99YY88"));
    CHECK(saved.value(QStringLiteral("futureKey")).toString() == QStringLiteral("keep-me"));
    const auto saved_devices = saved.value(QStringLiteral("lanPairedDevices")).toArray();
    REQUIRE(saved_devices.size() == 3);
    CHECK(saved_devices[0].toObject().value(QStringLiteral("token")).toString() == token_b64);

    // Invalid or out-of-range values fall back safely.
    root.insert(QStringLiteral("connectionMode"), QStringLiteral("wifi"));
    root.insert(QStringLiteral("lanPort"), 70000);
    root.insert(QStringLiteral("lanPcId"), QStringLiteral("0011"));
    root.insert(QStringLiteral("lanPairedDevices"), QJsonArray());
    QFile overwrite(path);
    REQUIRE(overwrite.open(QIODevice::WriteOnly | QIODevice::Truncate));
    overwrite.write(QJsonDocument(root).toJson());
    overwrite.close();
    const auto sanitized = AgentSettings::loadOrCreate(path, &error);
    CHECK(sanitized.connection_mode == QStringLiteral("auto"));
    CHECK(sanitized.lan_port == 65535);
    CHECK(sanitized.lan_pc_id.isEmpty());
}
TEST_CASE("agent settings: M6 clipboard/file fields round-trip") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("settings.json"));
    AgentSettings settings;
    settings.clipboard_text_enabled = false;
    settings.clipboard_push_on_connect = false;
    settings.clipboard_image_enabled = false;
    settings.clipboard_image_max_kb = 4096;
    settings.file_save_directory = QStringLiteral("D:/Incoming");
    QString error;
    REQUIRE(settings.save(path, &error));

    const auto loaded = AgentSettings::loadOrCreate(path, &error);
    CHECK(!loaded.clipboard_text_enabled);
    CHECK(!loaded.clipboard_push_on_connect);
    CHECK(!loaded.clipboard_image_enabled);
    CHECK(loaded.clipboard_image_max_kb == 4096);
    CHECK(loaded.file_save_directory == QStringLiteral("D:/Incoming"));

    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto object = QJsonDocument::fromJson(file.readAll()).object();
    CHECK(object.value(QStringLiteral("clipboardImageEnabled")).toBool() == false);
    CHECK(object.value(QStringLiteral("clipboardImageMaxKb")).toInt() == 4096);
    CHECK(object.value(QStringLiteral("fileSaveDirectory")).toString() ==
          QStringLiteral("D:/Incoming"));
}

TEST_CASE("agent settings: screen time fields round-trip and sanitize") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("settings.json"));
    AgentSettings settings;
    settings.screen_time_enabled = false;
    settings.screen_time_idle_seconds = 60;
    settings.screen_time_daily_goal_minutes = 480;
    settings.screen_time_retention_days = 180;
    settings.screen_time_input_stats_enabled = false;
    settings.screen_time_input_heatmap_enabled = false;
    settings.screen_time_quiet_enabled = true;
    settings.screen_time_quiet_start = QStringLiteral("22:30");
    settings.screen_time_quiet_end = QStringLiteral("07:15");
    settings.screen_time_limits = {
        {QStringLiteral("C:/Apps/Chrome.EXE"), QStringLiteral("Chrome"), 180, true},
        {QStringLiteral("c:/apps/chrome.exe"), QStringLiteral("Duplicate"), 30, false},
        {QString(), QStringLiteral("bad"), 10, true},
        {QStringLiteral("C:/Apps/Code.exe"), QString(), 0, true},
    };
    settings.screen_time_break_reminders = {
        {QStringLiteral("C:/Apps/Code.EXE"), QStringLiteral("VS Code"), 45},
        {QStringLiteral("c:/apps/code.exe"), QStringLiteral("Duplicate"), 90},
        {QStringLiteral("C:/Apps/Chrome.EXE"), QString(), 0},
        {QString(), QStringLiteral("bad"), 30},
    };
    QString error;
    REQUIRE(settings.save(path, &error));

    const auto loaded = AgentSettings::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    CHECK(!loaded.screen_time_enabled);
    CHECK(loaded.screen_time_idle_seconds == 60);
    CHECK(loaded.screen_time_daily_goal_minutes == 480);
    CHECK(loaded.screen_time_retention_days == 180);
    CHECK(!loaded.screen_time_input_stats_enabled);
    CHECK(!loaded.screen_time_input_heatmap_enabled);
    CHECK(loaded.screen_time_quiet_enabled);
    CHECK(loaded.screen_time_quiet_start == QStringLiteral("22:30"));
    CHECK(loaded.screen_time_quiet_end == QStringLiteral("07:15"));
    REQUIRE(loaded.screen_time_limits.size() == 2);
    const QString chrome_key =
        fennec::domain::normalize_screen_time_app_key(QStringLiteral("C:/Apps/Chrome.EXE"));
    const QString code_key =
        fennec::domain::normalize_screen_time_app_key(QStringLiteral("C:/Apps/Code.exe"));
    CHECK(loaded.screen_time_limits[0].app_key == chrome_key);
    CHECK(loaded.screen_time_limits[0].daily_minutes == 180);
    CHECK(loaded.screen_time_limits[0].enabled);
    CHECK(loaded.screen_time_limits[1].app_key == code_key);
    CHECK(loaded.screen_time_limits[1].daily_minutes == 1);
    CHECK(loaded.screen_time_limits[1].display_name == code_key);
    REQUIRE(loaded.screen_time_break_reminders.size() == 2);
    CHECK(loaded.screen_time_break_reminders[0].app_key == code_key);
    CHECK(loaded.screen_time_break_reminders[0].display_name == QStringLiteral("VS Code"));
    CHECK(loaded.screen_time_break_reminders[0].minutes == 45);
    CHECK(loaded.screen_time_break_reminders[1].app_key == chrome_key);
    CHECK(loaded.screen_time_break_reminders[1].display_name == chrome_key);
    CHECK(loaded.screen_time_break_reminders[1].minutes == 1);  // clamp

    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto object = QJsonDocument::fromJson(file.readAll()).object();
    CHECK(object.value(QStringLiteral("screenTimeEnabled")).toBool() == false);
    CHECK(object.value(QStringLiteral("screenTimeIdleSeconds")).toInt() == 60);
    CHECK(object.value(QStringLiteral("screenTimeInputStatsEnabled")).toBool() == false);
    CHECK(object.value(QStringLiteral("screenTimeInputHeatmapEnabled")).toBool() == false);
    CHECK(object.value(QStringLiteral("screenTimeLimits")).toArray().size() == 2);
    CHECK(object.value(QStringLiteral("screenTimeBreakReminders")).toArray().size() == 2);

    QJsonObject invalid;
    invalid.insert(QStringLiteral("screenTimeIdleSeconds"), 9999);
    invalid.insert(QStringLiteral("screenTimeDailyGoalMinutes"), -5);
    invalid.insert(QStringLiteral("screenTimeRetentionDays"), 999);
    invalid.insert(QStringLiteral("screenTimeQuietStart"), QStringLiteral("9:00"));
    invalid.insert(QStringLiteral("screenTimeQuietEnd"), QStringLiteral("25:00"));
    invalid.insert(QStringLiteral("screenTimeLimits"), QJsonArray{QJsonObject{}});
    invalid.insert(QStringLiteral("screenTimeBreakReminders"), QJsonArray{QJsonObject{}});
    QFile overwrite(path);
    REQUIRE(overwrite.open(QIODevice::WriteOnly | QIODevice::Truncate));
    overwrite.write(QJsonDocument(invalid).toJson());
    overwrite.close();
    const auto sanitized = AgentSettings::loadOrCreate(path, &error);
    CHECK(sanitized.screen_time_idle_seconds == 3600);
    CHECK(sanitized.screen_time_daily_goal_minutes == 0);
    CHECK(sanitized.screen_time_retention_days == 365);
    CHECK(sanitized.screen_time_quiet_start == QStringLiteral("23:00"));
    CHECK(sanitized.screen_time_quiet_end == QStringLiteral("07:00"));
    CHECK(sanitized.screen_time_input_heatmap_enabled);  // additive key defaults on
    CHECK(sanitized.screen_time_limits.isEmpty());
    CHECK(sanitized.screen_time_break_reminders.isEmpty());  // default off
}
