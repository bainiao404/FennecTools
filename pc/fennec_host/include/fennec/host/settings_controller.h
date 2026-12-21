// Settings page facade (S2B): pointer/audio/mic settings, LAN settings delegation and
// config/about info. Owns the settings-page contract so the page no longer depends on
// the AppController god object.
#pragma once

#include <QString>
#include <QVector>

#include <functional>

#include "fennec/domain/config/agent_settings.h"

namespace fennec::host {

class AudioStreamService;
class MicStreamService;

struct AudioEndpointChoice {
    QString id;
    QString friendly_name;
    QString interface_name;
    QString display_name;
    bool suspected_virtual = false;
};

// LAN settings live in AppController until the LAN/connection facade lands.
struct SettingsLanOps {
    std::function<QString()> connection_mode;
    std::function<bool(const QString&)> set_connection_mode;
    std::function<bool()> listening;
    std::function<bool()> server_enabled;
    std::function<bool(bool)> set_server_enabled;
    std::function<bool()> discovery_enabled;
    std::function<bool(bool)> set_discovery_enabled;
    std::function<int()> port;
    std::function<bool(int)> set_port;
    std::function<QString()> pair_code;
    std::function<bool(const QString&, QString*)> set_pair_code;
    std::function<QString()> regenerate_pair_code;
    std::function<QVector<fennec::domain::AgentPairedLanDevice>()> paired_devices;
    std::function<bool(const QString&)> remove_paired_device;
};

struct SettingsControllerDeps {
    AudioStreamService* audio = nullptr;
    MicStreamService* mic = nullptr;
    std::function<bool()> save_settings;
    std::function<void(double)> apply_move_scale;
    QString config_dir;
    std::function<void()> open_config;
    std::function<int()> hotkey_count;
    std::function<bool()> gamepad_available;
    SettingsLanOps lan;
};

class SettingsController {
public:
    SettingsController(fennec::domain::AgentSettings& settings, SettingsControllerDeps deps);

    [[nodiscard]] double moveScale() const { return settings_.move_scale; }
    void setMoveScale(double scale);

    [[nodiscard]] bool audioAvailable() const;
    [[nodiscard]] QString audioOutputMode() const {
        return settings_.audio_output_mode;
    }
    [[nodiscard]] int audioBitrateKbps() const { return settings_.audio_bitrate_kbps; }
    [[nodiscard]] QString audioVirtualDevice() const {
        return settings_.audio_virtual_device;
    }
    [[nodiscard]] QString audioActiveVirtualName() const;
    [[nodiscard]] QVector<AudioEndpointChoice> audioRenderEndpoints() const;
    [[nodiscard]] QVector<AudioEndpointChoice> audioCaptureEndpoints() const;
    void setAudioBitrate(int kbps);
    bool setAudioOutputMode(const QString& mode);
    void setAudioVirtualDevice(const QString& id_or_name);

    [[nodiscard]] bool micAvailable() const;
    [[nodiscard]] bool micAutoTakeover() const { return settings_.mic_auto_takeover; }
    [[nodiscard]] QString micPreferredRender() const {
        return settings_.mic_preferred_render;
    }
    [[nodiscard]] QString micPreferredCapture() const {
        return settings_.mic_preferred_capture;
    }
    [[nodiscard]] QString micActiveRenderName() const;
    void setMicAutoTakeover(bool enabled);
    void setMicPreferredEndpoints(const QString& render, const QString& capture);

    [[nodiscard]] QString connectionMode() const { return deps_.lan.connection_mode(); }
    bool setConnectionMode(const QString& mode) {
        return deps_.lan.set_connection_mode(mode);
    }
    [[nodiscard]] bool lanListening() const { return deps_.lan.listening(); }
    [[nodiscard]] bool lanServerEnabled() const {
        return deps_.lan.server_enabled();
    }
    bool setLanServerEnabled(bool enabled) {
        return deps_.lan.set_server_enabled(enabled);
    }
    [[nodiscard]] bool lanDiscoveryEnabled() const {
        return deps_.lan.discovery_enabled();
    }
    bool setLanDiscoveryEnabled(bool enabled) {
        return deps_.lan.set_discovery_enabled(enabled);
    }
    [[nodiscard]] int lanConfiguredPort() const { return deps_.lan.port(); }
    bool setLanPort(int port) { return deps_.lan.set_port(port); }
    [[nodiscard]] QString lanPairCode() const { return deps_.lan.pair_code(); }
    bool setLanPairCode(const QString& code, QString* error = nullptr) {
        return deps_.lan.set_pair_code(code, error);
    }
    QString regenerateLanPairCode() { return deps_.lan.regenerate_pair_code(); }
    [[nodiscard]] QVector<fennec::domain::AgentPairedLanDevice> lanPairedDevices() const {
        return deps_.lan.paired_devices();
    }
    bool removeLanPairedDevice(const QString& device_id) {
        return deps_.lan.remove_paired_device(device_id);
    }

    [[nodiscard]] QString configDir() const { return deps_.config_dir; }
    void openConfigFolder() const {
        if (deps_.open_config) deps_.open_config();
    }
    [[nodiscard]] int hotkeyCount() const {
        return deps_.hotkey_count ? deps_.hotkey_count() : 0;
    }
    [[nodiscard]] bool gamepadAvailable() const {
        return deps_.gamepad_available ? deps_.gamepad_available() : false;
    }

private:
    void persist();

    fennec::domain::AgentSettings& settings_;
    SettingsControllerDeps deps_;
};

}  // namespace fennec::host