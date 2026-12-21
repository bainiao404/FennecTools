#include "doctest/doctest.h"

#include <QString>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/host/settings/settings_controller.h"

TEST_CASE("settings controller: pointer/audio/mic and LAN delegation") {
    fennec::domain::AgentSettings settings;
    int saves = 0;
    double applied_scale = 0.0;
    int opened = 0;
    int removed_device = 0;

    fennec::host::SettingsControllerDeps deps;
    deps.save_settings = [&saves]() {
        ++saves;
        return true;
    };
    deps.apply_move_scale = [&applied_scale](double scale) { applied_scale = scale; };
    deps.config_dir = QStringLiteral("C:/tmp/fennectools");
    deps.open_config = [&opened]() { ++opened; };
    deps.hotkey_count = []() { return 11; };
    deps.gamepad_available = []() { return true; };
    deps.lan.connection_mode = [&settings]() { return settings.connection_mode; };
    deps.lan.set_connection_mode = [&settings](const QString& mode) {
        settings.connection_mode = mode;
        return true;
    };
    deps.lan.listening = []() { return false; };
    deps.lan.server_enabled = [&settings]() { return settings.lan_server_enabled; };
    deps.lan.set_server_enabled = [&settings](bool enabled) {
        settings.lan_server_enabled = enabled;
        return true;
    };
    deps.lan.discovery_enabled = [&settings]() { return settings.lan_discovery_enabled; };
    deps.lan.set_discovery_enabled = [&settings](bool enabled) {
        settings.lan_discovery_enabled = enabled;
        return true;
    };
    deps.lan.port = [&settings]() { return settings.lan_port; };
    deps.lan.set_port = [&settings](int port) {
        settings.lan_port = port;
        return true;
    };
    deps.lan.pair_code = [&settings]() { return settings.lan_pair_code; };
    deps.lan.set_pair_code = [&settings](const QString& code, QString*) {
        settings.lan_pair_code = code;
        return true;
    };
    deps.lan.regenerate_pair_code = [&settings]() {
        settings.lan_pair_code = QStringLiteral("ABC123");
        return settings.lan_pair_code;
    };
    deps.lan.paired_devices = [&settings]() { return settings.lan_paired_devices; };
    deps.lan.remove_paired_device = [&removed_device](const QString&) {
        ++removed_device;
        return true;
    };

    fennec::host::SettingsController controller(settings, std::move(deps));

    controller.setMoveScale(2.5);
    CHECK(settings.move_scale == doctest::Approx(2.5));
    CHECK(applied_scale == doctest::Approx(2.5));
    controller.setMoveScale(99.0);
    CHECK(settings.move_scale == doctest::Approx(3.0));

    CHECK(!controller.audioAvailable());
    CHECK(controller.audioOutputMode() == QStringLiteral("mirror"));
    CHECK(controller.setAudioOutputMode(QStringLiteral("driver")));
    CHECK(settings.audio_output_mode == QStringLiteral("driver"));
    CHECK(!controller.setAudioOutputMode(QStringLiteral("bogus")));
    controller.setAudioBitrate(10);
    CHECK(settings.audio_bitrate_kbps == 96);
    controller.setAudioBitrate(999);
    CHECK(settings.audio_bitrate_kbps == 256);
    controller.setAudioVirtualDevice(QStringLiteral("CABLE Input"));
    CHECK(settings.audio_virtual_device == QStringLiteral("CABLE Input"));

    CHECK(!controller.micAvailable());
    controller.setMicAutoTakeover(true);
    CHECK(settings.mic_auto_takeover);
    controller.setMicPreferredEndpoints(QStringLiteral("render"), QStringLiteral("capture"));
    CHECK(settings.mic_preferred_render == QStringLiteral("render"));
    CHECK(settings.mic_preferred_capture == QStringLiteral("capture"));

    controller.setConnectionMode(QStringLiteral("lan"));
    CHECK(settings.connection_mode == QStringLiteral("lan"));
    controller.setLanServerEnabled(false);
    CHECK(!settings.lan_server_enabled);
    controller.setLanDiscoveryEnabled(false);
    CHECK(!settings.lan_discovery_enabled);
    controller.setLanPort(50000);
    CHECK(settings.lan_port == 50000);
    CHECK(controller.setLanPairCode(QStringLiteral("PAIR01")));
    CHECK(settings.lan_pair_code == QStringLiteral("PAIR01"));
    CHECK(controller.regenerateLanPairCode() == QStringLiteral("ABC123"));
    CHECK(controller.removeLanPairedDevice(QStringLiteral("id")));
    CHECK(removed_device == 1);

    CHECK(controller.configDir() == QStringLiteral("C:/tmp/fennectools"));
    controller.openConfigFolder();
    CHECK(opened == 1);
    CHECK(controller.hotkeyCount() == 11);
    CHECK(controller.gamepadAvailable());
    CHECK(saves > 0);
}