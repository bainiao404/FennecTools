// Host composition root for the Qt agent: owns settings, hotkeys, core executor,
// injection worker, clipboard port, ViGEm gamepad and the reconnect LinkRunner.
#pragma once

#include <QDate>
#include <QObject>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include "st/domain/attachments/attachment_transfer_service.h"
#include "st/domain/config/agent_settings.h"
#include "st/domain/config/hotkey_map.h"
#include "st/domain/core_executor.h"
#include "st/domain/inject_worker.h"
#include "st/domain/folders/folder_session.h"
#include "st/domain/ports/i_taskbar_port.h"
#include "st/domain/screen_time/screen_time_model.h"
#include "st/domain/tiles/tile_layout.h"
#include "st/domain/tiles/tile_session.h"
#include "st/host/lan_server.h"
#include "st/host/link_runner.h"
#include "st/transport/lan/lan_device_book.h"

namespace st::domain {
class IClipboardPort;
class IGamepad;
class IInputInjector;
}  // namespace st::domain

namespace st::transport {
class TcpTransport;
}

namespace st::platform {
class FolderWatcherManager;
class TileIconService;
}  // namespace st::platform

namespace st::host {

class LanDiscoveryResponder;
class LanSessionRunner;
class AudioStreamService;
class MicStreamService;
class SqliteMessageRepository;
class ChatController;
class ScreenTimeService;

struct FileHistoryEntry {
    QString time;
    QString direction;
    QString name;
    qint64 bytes = 0;
    QString result;
};

struct ClipboardRecord {
    QString time;
    QString kind;
    QString size;
    QString state;
    QString detail;
};

// UI-facing snapshots of platform enumerations: keeps st_ui free of st/platform
// includes so pages can be built/tested without Win32 headers.
struct AudioEndpointChoice {
    QString id;
    QString friendly_name;
    QString interface_name;
    QString display_name;
    bool suspected_virtual = false;
};

struct TileAppChoice {
    QString name;
    QString identity;
    QString args;
};

class AppController : public QObject {
    Q_OBJECT

public:
    explicit AppController(const QString& config_dir_arg, QObject* parent = nullptr);
    ~AppController() override;

    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;

    [[nodiscard]] const st::domain::AgentSettings& settings() const { return settings_; }
    [[nodiscard]] QString configDir() const { return config_dir_; }
    [[nodiscard]] SqliteMessageRepository* chatRepository() const {
        return message_repository_.get();
    }
    [[nodiscard]] ChatController* chatController() const {
        return chat_controller_.get();
    }
    [[nodiscard]] std::size_t hotkeyCount() const { return hotkeys_.size(); }
    [[nodiscard]] bool gamepadAvailable() const;
    [[nodiscard]] QString stateText() const { return state_text_; }
    [[nodiscard]] LinkState linkState() const;
    [[nodiscard]] LinkStats linkStats() const;
    [[nodiscard]] st::domain::InjectWorker::Stats injectStats() const;

    // Applies the settings snapshot (device/address/retries/moveScale) and saves it.
    // Starts LAN services first when the mode allows, then Bluetooth unless mode=lan.
    void startLink(const QString& device, const QString& address, int reconnect_retries);
    // Persists target device/address/retry count without starting a link.
    void saveConnectionTarget(const QString& device, const QString& address,
                              int reconnect_retries);
    void stopLink();
    void setMoveScale(double scale);

    // ---- LAN (protocol v1.12) ----
    [[nodiscard]] bool lanListening() const;
    [[nodiscard]] quint16 lanPort() const;
    [[nodiscard]] bool lanDiscoveryRunning() const;
    [[nodiscard]] QString lanLastError() const;
    [[nodiscard]] QString lanPcId() const;
    [[nodiscard]] QString lanPairCode() const;
    [[nodiscard]] QStringList lanAddresses() const;
    [[nodiscard]] QString connectionMode() const { return settings_.connection_mode; }
    [[nodiscard]] bool lanServerEnabled() const { return settings_.lan_server_enabled; }
    [[nodiscard]] bool lanDiscoveryEnabled() const { return settings_.lan_discovery_enabled; }
    [[nodiscard]] int lanConfiguredPort() const { return settings_.lan_port; }
    [[nodiscard]] QVector<st::domain::AgentPairedLanDevice> lanPairedDevices() const {
        return settings_.lan_paired_devices;
    }
    [[nodiscard]] QString lanActiveDeviceName() const { return lan_active_name_; }
    [[nodiscard]] QString activeTransport() const { return active_transport_; }

    bool setLanServerEnabled(bool enabled);
    bool setLanDiscoveryEnabled(bool enabled);
    bool setLanPort(int port);
    bool setConnectionMode(const QString& mode);
    bool setLanPairCode(const QString& code, QString* error = nullptr);
    QString regenerateLanPairCode();
    bool removeLanPairedDevice(const QString& device_id);
    bool clearLanPairedDevices();

    // ---- Audio mirror (M5) ----
    [[nodiscard]] bool audioAvailable() const;
    [[nodiscard]] int audioBitrateKbps() const { return settings_.audio_bitrate_kbps; }
    [[nodiscard]] QString audioOutputMode() const { return settings_.audio_output_mode; }
    [[nodiscard]] QString audioVirtualDevice() const { return settings_.audio_virtual_device; }
    [[nodiscard]] QString audioActiveVirtualName() const;
    [[nodiscard]] int audioFrameRate() const;
    [[nodiscard]] QVector<AudioEndpointChoice> audioRenderEndpoints() const;
    [[nodiscard]] QVector<AudioEndpointChoice> audioCaptureEndpoints() const;
    void setAudioBitrate(int kbps);
    bool setAudioOutputMode(const QString& mode);
    void setAudioVirtualDevice(const QString& id_or_name);

    // ---- Microphone uplink (M5-4) ----
    [[nodiscard]] bool micAvailable() const;
    [[nodiscard]] bool micAutoTakeover() const { return settings_.mic_auto_takeover; }
    [[nodiscard]] QString micPreferredRender() const {
        return settings_.mic_preferred_render;
    }
    [[nodiscard]] QString micPreferredCapture() const {
        return settings_.mic_preferred_capture;
    }
    [[nodiscard]] QString micActiveRenderName() const;
    [[nodiscard]] int micFrameRate() const;
    void setMicAutoTakeover(bool enabled);
    void setMicPreferredEndpoints(const QString& render, const QString& capture);

    // ---- Files (M6) ----
    [[nodiscard]] QString fileSaveDirectory() const;
    void setFileSaveDirectory(const QString& path);
    void sendFileToPhone(const QString& path, QString* error = nullptr);
    void cancelFileTransfer();
    [[nodiscard]] QVector<FileHistoryEntry> fileHistory() const { return file_history_; }
    [[nodiscard]] QString fileProgressName() const { return file_current_name_; }
    [[nodiscard]] QString fileProgressDirection() const { return file_current_direction_; }
    [[nodiscard]] QString fileProgressError() const { return file_current_error_; }
    [[nodiscard]] qint64 fileProgressDone() const { return file_current_done_; }
    [[nodiscard]] qint64 fileProgressTotal() const { return file_current_total_; }
    [[nodiscard]] int fileProgressState() const { return file_current_state_; }

    [[nodiscard]] QVector<st::domain::AgentSharedFolder> sharedFolders() const {
        return settings_.shared_folders;
    }
    bool addSharedFolder(const QString& path, const QString& name = {},
                         QString* error = nullptr);
    bool removeSharedFolder(const QString& id);
    bool renameSharedFolder(const QString& id, const QString& name);
    void openSharedFolder(const QString& id);
    bool folderAllowOpenExecutable() const { return settings_.folder_allow_open_executable; }
    void setFolderAllowOpenExecutable(bool enabled);
    bool folderAllowSyncExecutable() const { return settings_.folder_allow_sync_executable; }
    void setFolderAllowSyncExecutable(bool enabled);
    bool setSharedFolderSyncWritable(const QString& id, bool enabled);

    // ---- Tile board (0.42.0 / protocol v2.2) ----
    [[nodiscard]] st::domain::TileLayout tileLayout() const;
    [[nodiscard]] QString tilesPath() const;
    [[nodiscard]] std::uint32_t tileRevision() const;
    bool saveTileLayout(st::domain::TileLayout layout, QString* error = nullptr);
    void notifyTilesChanged();
    [[nodiscard]] bool tileIconPreviewAvailable() const;
    void requestTileIconPreview(const QString& icon_id, const QString& source,
                                st::domain::TileIconCallback callback);
    [[nodiscard]] QVector<TileAppChoice> tileApps() const;

    // ---- Clipboard page (M6) ----
    [[nodiscard]] bool clipboardPortReady() const { return clipboard_ready_; }
    [[nodiscard]] bool clipboardTextEnabled() const {
        return settings_.clipboard_text_enabled;
    }
    [[nodiscard]] bool clipboardPushOnConnect() const {
        return settings_.clipboard_push_on_connect;
    }
    [[nodiscard]] bool clipboardImageEnabled() const {
        return settings_.clipboard_image_enabled;
    }
    [[nodiscard]] int clipboardImageMaxKb() const {
        return settings_.clipboard_image_max_kb;
    }
    void setClipboardTextEnabled(bool enabled);
    void setClipboardPushOnConnect(bool enabled);
    void setClipboardImageEnabled(bool enabled);
    void setClipboardImageMaxKb(int kb);
    void pushClipboardNow();
    void requestClipboardSnapshot();
    [[nodiscard]] QString clipboardTextPreview() const { return clipboard_text_preview_; }
    [[nodiscard]] QString clipboardImagePreview() const { return clipboard_image_preview_; }
    [[nodiscard]] QVector<ClipboardRecord> clipboardRecords() const {
        return clipboard_records_;
    }
    void openConfigFolder();
    [[nodiscard]] QString diagnosticSummary() const;

    // ---- Screen time (PC-only 0.44.0) ----
    [[nodiscard]] ScreenTimeService* screenTimeService() const {
        return screen_time_.get();
    }
    [[nodiscard]] bool screenTimeEnabled() const {
        return settings_.screen_time_enabled;
    }
    void setScreenTimeEnabled(bool enabled);
    [[nodiscard]] int screenTimeIdleSeconds() const {
        return settings_.screen_time_idle_seconds;
    }
    void setScreenTimeIdleSeconds(int seconds);
    [[nodiscard]] int screenTimeDailyGoalMinutes() const {
        return settings_.screen_time_daily_goal_minutes;
    }
    void setScreenTimeDailyGoalMinutes(int minutes);
    [[nodiscard]] int screenTimeRetentionDays() const {
        return settings_.screen_time_retention_days;
    }
    void setScreenTimeRetentionDays(int days);
    [[nodiscard]] bool screenTimeQuietEnabled() const {
        return settings_.screen_time_quiet_enabled;
    }
    void setScreenTimeQuietEnabled(bool enabled);
    [[nodiscard]] QString screenTimeQuietStart() const {
        return settings_.screen_time_quiet_start;
    }
    [[nodiscard]] QString screenTimeQuietEnd() const {
        return settings_.screen_time_quiet_end;
    }
    void setScreenTimeQuietWindow(const QString& start, const QString& end);
    [[nodiscard]] st::domain::ScreenTimeToday screenTimeToday() const;
    [[nodiscard]] QVector<st::domain::ScreenTimeDaySummary> screenTimeDays(
        int count) const;
    [[nodiscard]] QVector<st::domain::ScreenTimeAppUsage> screenTimeAppUsage(
        const QDate& start, const QDate& end) const;
    [[nodiscard]] QVector<st::domain::ScreenTimeInputDay> screenTimeInputDays(
        int count) const;
    [[nodiscard]] bool screenTimeInputStatsEnabled() const {
        return settings_.screen_time_input_stats_enabled;
    }
    void setScreenTimeInputStatsEnabled(bool enabled);
    [[nodiscard]] bool screenTimeInputHeatmapEnabled() const {
        return settings_.screen_time_input_heatmap_enabled;
    }
    void setScreenTimeInputHeatmapEnabled(bool enabled);
    [[nodiscard]] st::domain::ScreenTimeInputHeat screenTimeInputHeat(int days) const;
    [[nodiscard]] double screenTimePointerAspect() const;
    [[nodiscard]] QVector<st::domain::ScreenTimeLimit> screenTimeLimits() const;
    bool setScreenTimeLimit(const QString& app_key, const QString& display_name,
                            int daily_minutes, bool enabled,
                            QString* error = nullptr);
    bool removeScreenTimeLimit(const QString& app_key);
    [[nodiscard]] QVector<st::domain::AgentScreenTimeBreakReminder>
    screenTimeBreakReminders() const {
        return settings_.screen_time_break_reminders;
    }
    bool setScreenTimeBreakReminder(const QString& app_key,
                                    const QString& display_name, int minutes,
                                    QString* error = nullptr);
    bool removeScreenTimeBreakReminder(const QString& app_key);
    void clearScreenTimeUsage();
    [[nodiscard]] QString screenTimeDatabasePath() const;
    [[nodiscard]] QString screenTimeLastError() const;

    // Stops the link and every host service. Idempotent; called from aboutToQuit.
    void shutdown();

signals:
    void stateChanged(QString status);
    void connected(QString peer, std::uint16_t version, std::uint32_t caps);
    void linkEnded(QString reason);
    void errorOccurred(QString message);
    void gaveUp(QString reason);
    void logLine(QString line);
    void clipboardReady(bool ok, QString error);
    void lanStatusChanged();
    void lanDevicesChanged();
    void transportChanged(QString transport);
    void fileProgressChanged();
    void fileHistoryChanged();
    void chatChanged(QString peer_key);
    void sharedFoldersChanged();
    void tilesChanged();
    void clipboardRecordsChanged();
    void clipboardSnapshotChanged(QString textPreview, QString imagePreview);
    void screenTimeChanged();
    void screenTimeNotice(st::domain::ScreenTimeNotice notice);
    /// 蓝牙链路已排定退避重连（attempt/delay/maxRetries 供 UI 显示剩余秒数）
    void retryScheduled(int attempt, int delayMs, int maxRetries);
    void retryCleared();

private:
    void installLogHandler();
    void removeLogHandler();

    // LAN runtime (all host-thread except the server-thread callbacks they install).
    void ensureLanIdentity();
    void loadLanBook();
    void persistLanBook();
    void initializeLanServices();
    void startLanServices();
    void stopLanServices();
    void refreshLanInfo();
    void onLanAuthenticated(st::transport::TcpTransport* transport, QString device_id,
                            QString device_name, bool pairing, QByteArray issued_token);
    void onLanSessionClosed(LanSessionRunner* runner, const QString& reason);
    void onLanServerListening(bool listening, quint16 port, const QString& error);
    void applyLanRuntimeSettings();
    bool saveSettings();
    st::domain::TileHost makeTileHost();
    [[nodiscard]] st::domain::TileDocumentSnapshot tileSnapshot() const;
    void requestTileIcon(std::string icon_id, st::domain::TileIconCallback callback);
    std::uint8_t performTileAction(std::string board_id, std::uint16_t tile_id);
    void rebuildTileCachesLocked();
    void onFileProgress(QString direction, QString name, qint64 bytes_done,
                        qint64 total_bytes, int state, QString error);
    // Coalesces 32 KiB progress events to ~10 Hz for the UI; terminal states flush
    // immediately so completion/failure is never delayed by the throttle window.
    void flushFileProgress();
    bool sendChatText(const QString& peer_key, const QString& text, QString* error);
    bool sendChatAttachment(const QString& peer_key, const QString& path,
                            const QString& caption, QString* error);
    void onClipboardPushStarted(QString kind, int bytes);
    void onClipboardPushFinished(bool ok, QString detail);
    void onClipboardPasteApplied(quint32 id, quint8 kind, quint8 result);
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void updateFolderWatchers();
    void applyClipboardSettingsToRunners();
    [[nodiscard]] std::string serverPairCode() const;
    [[nodiscard]] std::string serverActiveLanDevice() const;
    [[nodiscard]] QString advertisedPcName() const;

    QString config_dir_;
    st::domain::AgentSettings settings_;
    st::domain::HotkeyMap hotkeys_;

    std::unique_ptr<st::domain::IInputInjector> injector_;
    std::unique_ptr<st::domain::IGamepad> gamepad_;
    std::unique_ptr<st::domain::CoreExecutor> core_;
    std::unique_ptr<st::domain::InjectWorker> injection_;
    std::unique_ptr<st::domain::IClipboardPort> clipboard_;
    std::unique_ptr<st::domain::ITaskbarPort> taskbar_;
    std::unique_ptr<AudioStreamService> audio_;
    std::unique_ptr<MicStreamService> mic_;
    st::domain::FolderHost folder_host_;
    std::unique_ptr<st::platform::TileIconService> tile_icons_;
    std::unique_ptr<st::domain::TileLayoutStore> tile_layout_;
    mutable std::mutex tile_mutex_;
    std::vector<std::uint8_t> tile_doc_payload_;
    std::uint32_t tile_doc_revision_ = 0;
    QHash<QString, QString> tile_icon_sources_;
    std::unique_ptr<st::platform::FolderWatcherManager> folder_watcher_;
    std::unique_ptr<SqliteMessageRepository> message_repository_;
    std::unique_ptr<ChatController> chat_controller_;
    std::unique_ptr<ScreenTimeService> screen_time_;
    std::unique_ptr<LinkRunner> runner_;

    std::unique_ptr<LanServer> lan_server_;
    std::unique_ptr<LanDiscoveryResponder> lan_discovery_;
    std::unique_ptr<LanSessionRunner> lan_runner_;
    st::transport::LanDeviceBook lan_book_;
    std::array<std::uint8_t, 16> lan_pc_id_{};

    mutable std::mutex lan_mutex_;  // server-thread reads of pair code / active device
    std::string lan_pair_code_;
    std::string lan_active_device_;
    QString lan_active_name_;
    QString lan_last_error_;
    QStringList lan_addresses_;
    QString active_transport_;
    bool lan_services_started_ = false;
    bool bt_paused_for_lan_ = false;
    bool link_desired_ = false;

    bool clipboard_ready_ = false;
    QString clipboard_text_preview_;
    QString clipboard_image_preview_;
    QVector<FileHistoryEntry> file_history_;
    QVector<ClipboardRecord> clipboard_records_;
    QString file_current_name_;
    QString file_current_direction_;
    QString file_current_error_;
    qint64 file_current_done_ = 0;
    qint64 file_current_total_ = 0;
    int file_current_state_ = -1;
    QTimer file_progress_timer_;
    bool file_progress_dirty_ = false;

    QString state_text_ = QStringLiteral("未连接");
    bool initialized_ = false;
    bool shutdown_ = false;
};

}  // namespace st::host