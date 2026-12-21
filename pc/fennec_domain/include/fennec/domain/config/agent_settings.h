// Host settings (subset needed by the M2 shell). Reads/writes settings.json in the
// configured directory, preserves unknown keys from an existing .NET 0.37.0 file, and
// adds only the keys the Qt agent needs.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

#include <cstdint>

namespace fennec::domain {

struct AgentPairedLanDevice {
    QString device_id;  // 32 lowercase hex
    QString name;
    QByteArray token;  // 32 bytes
    std::int64_t paired_at = 0;
    std::int64_t last_seen_at = 0;
};

struct AgentSharedFolder {
    QString id;    // 32 lowercase hex = MD5(normalized lowercase full path) first 16B
    QString name;  // display name, <=64 UTF-8 bytes
    QString path;  // PC absolute path, <=400 UTF-8 bytes
    bool sync_writable = false;  // v2.1: allow paired phone two-way sync writes
};

struct AgentScreenTimeLimit {
    QString app_key;        // normalized absolute exe path (lowercase, backslash)
    QString display_name;
    int daily_minutes = 60;
    bool enabled = true;
};

// Per-app continuous-use reminder (0.44.0 additive). No entries = feature off.
struct AgentScreenTimeBreakReminder {
    QString app_key;        // normalized absolute exe path (lowercase, backslash)
    QString display_name;
    int minutes = 45;       // continuous foreground threshold, 5..480

    bool operator==(const AgentScreenTimeBreakReminder&) const = default;
};

struct AgentSettings {
    double move_scale = 1.0;
    QString device_name;
    QString address;            // additive: remembered Bluetooth address
    int reconnect_retries = 0;  // additive: --reconnect count
    bool clipboard_text_enabled = true;
    bool clipboard_push_on_connect = true;
    bool clipboard_image_enabled = true;
    int clipboard_image_max_kb = 2048;  // 512..4096 (protocol hard cap 4 MiB)
    QString file_save_directory;        // empty = Downloads/FennecTools

    // LAN (protocol v1.12); all keys are additive to the .NET settings.json.
    QString connection_mode = QStringLiteral("auto");  // auto | bt | lan
    bool lan_server_enabled = true;
    bool lan_discovery_enabled = true;
    int lan_port = 47821;
    QString lan_pair_code;  // empty = pairing disabled
    QString lan_pc_id;      // 32 lowercase hex; empty = not generated yet
    QVector<AgentPairedLanDevice> lan_paired_devices;  // max 8, LRU by lastSeenAt

    // Folders (protocol v1.11); additive keys. Max 8 roots, sanitized on load.
    QVector<AgentSharedFolder> shared_folders;
    bool folder_allow_open_executable = false;
    bool folder_allow_sync_executable = false;  // v2.1: allow executable/script uploads

    // Audio mirror (protocol v1.7); additive keys.
    int audio_bitrate_kbps = 128;
    QString audio_output_mode = QStringLiteral("mirror");  // mirror | driver
    QString audio_virtual_device;  // endpoint id or friendly-name substring; empty = auto

    // Microphone uplink (protocol v1.10); additive keys.
    bool mic_auto_takeover = false;
    QString mic_preferred_render;   // empty = first virtual render endpoint
    QString mic_preferred_capture;  // empty = pair by name/keyword

    // Screen time (PC-only 0.44.0); additive keys, no settings version bump.
    bool screen_time_enabled = true;
    int screen_time_idle_seconds = 300;  // 0 = no idle pause (screen-on only)
    int screen_time_daily_goal_minutes = 0;  // 0 = no goal
    int screen_time_retention_days = 90;
    bool screen_time_input_stats_enabled = true;  // aggregate key/mouse counts
    // Per-key press totals + 128x72 virtual-desktop cells for the heatmaps (local only).
    bool screen_time_input_heatmap_enabled = true;
    bool screen_time_quiet_enabled = false;
    QString screen_time_quiet_start = QStringLiteral("23:00");
    QString screen_time_quiet_end = QStringLiteral("07:00");
    QVector<AgentScreenTimeLimit> screen_time_limits;
    // Empty = continuous-use reminders are off (default). Each entry opts in one app.
    QVector<AgentScreenTimeBreakReminder> screen_time_break_reminders;

    static AgentSettings loadOrCreate(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

private:
    QJsonObject raw_;  // preserves keys owned by .NET/other components
};

}  // namespace fennec::domain