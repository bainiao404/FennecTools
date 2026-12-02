// Host composition root for the Qt agent: owns long-lived settings, hotkeys,
// core executor, injection worker, clipboard port, ViGEm gamepad and the
// feature facades (connection/LAN, clipboard, settings, files, tiles, chat).
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

#include <cstdint>
#include <memory>

#include "st/domain/attachments/attachment_transfer_service.h"
#include "st/domain/config/agent_settings.h"
#include "st/domain/config/hotkey_map.h"
#include "st/domain/core_executor.h"
#include "st/domain/inject_worker.h"
#include "st/domain/folders/folder_session.h"
#include "st/domain/ports/i_taskbar_port.h"
#include "st/domain/screen_time/screen_time_model.h"

namespace st::domain {
class IClipboardPort;
class IGamepad;
class IInputInjector;
}  // namespace st::domain

namespace st::platform {
class FolderWatcherManager;
}  // namespace st::platform

namespace st::host {

class AudioStreamService;
class MicStreamService;
class SqliteMessageRepository;
class ChatController;
class ClipboardController;
class ConnectionController;
class ScreenTimeController;
class ScreenTimeService;
class SettingsController;
class SharedFilesController;
class TileController;

struct FileHistoryEntry {
    QString time;
    QString direction;
    QString name;
    qint64 bytes = 0;
    QString result;
};

class AppController : public QObject {
    Q_OBJECT

public:
    explicit AppController(const QString& config_dir_arg, QObject* parent = nullptr);
    ~AppController() override;

    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;

    [[nodiscard]] QString configDir() const { return config_dir_; }
    [[nodiscard]] ChatController* chatController() const {
        return chat_controller_.get();
    }
    [[nodiscard]] bool gamepadAvailable() const;

    // ---- Connection/LAN state machine (S2B facade) ----
    [[nodiscard]] ConnectionController* connectionController() const {
        return connection_controller_.get();
    }

    // ---- Settings page (S2B facade) ----
    [[nodiscard]] SettingsController* settingsController() const {
        return settings_controller_.get();
    }

    // ---- Files (M6) ----
    void sendFileToPhone(const QString& path, QString* error = nullptr);
    void cancelFileTransfer();
    [[nodiscard]] QVector<FileHistoryEntry> fileHistory() const { return file_history_; }
    [[nodiscard]] QString fileProgressName() const { return file_current_name_; }
    [[nodiscard]] QString fileProgressDirection() const { return file_current_direction_; }
    [[nodiscard]] QString fileProgressError() const { return file_current_error_; }
    [[nodiscard]] qint64 fileProgressDone() const { return file_current_done_; }
    [[nodiscard]] qint64 fileProgressTotal() const { return file_current_total_; }
    [[nodiscard]] int fileProgressState() const { return file_current_state_; }

    // ---- Shared files page (S2B facade) ----
    [[nodiscard]] SharedFilesController* sharedFilesController() const {
        return shared_files_controller_.get();
    }

    // ---- Tile board (0.42.0 / S2B facade) ----
    [[nodiscard]] TileController* tileController() const {
        return tile_controller_.get();
    }

    // ---- Clipboard page (M6 / S2B facade) ----
    [[nodiscard]] ClipboardController* clipboardController() const {
        return clipboard_controller_.get();
    }
    void openConfigFolder();
    [[nodiscard]] QString diagnosticSummary() const;

    // ---- Screen time (PC-only 0.44.0 / S2B facade) ----
    [[nodiscard]] ScreenTimeController* screenTimeController() const {
        return screen_time_controller_.get();
    }

    // Stops the link and every host service. Idempotent; called from aboutToQuit.
    void shutdown();

signals:
    void logLine(QString line);
    void clipboardReady(bool ok, QString error);
    void fileProgressChanged();
    void fileHistoryChanged();
    void chatChanged(QString peer_key);
    void screenTimeNotice(st::domain::ScreenTimeNotice notice);

private:
    void installLogHandler();
    void removeLogHandler();

    void notifyTilesChanged();
    void onFileProgress(QString direction, QString name, qint64 bytes_done,
                        qint64 total_bytes, int state, QString error);
    // Coalesces 32 KiB progress events to ~10 Hz for the UI; terminal states flush
    // immediately so completion/failure is never delayed by the throttle window.
    void flushFileProgress();
    bool sendChatText(const QString& peer_key, const QString& text, QString* error);
    bool sendChatAttachment(const QString& peer_key, const QString& path,
                            const QString& caption, QString* error);
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void updateFolderWatchers();
    void applyClipboardSettingsToRunners();
    bool saveSettings();

    QString config_dir_;
    st::domain::AgentSettings settings_;
    st::domain::HotkeyMap hotkeys_;

    std::unique_ptr<st::domain::IInputInjector> injector_;
    std::unique_ptr<st::domain::IGamepad> gamepad_;
    std::unique_ptr<st::domain::CoreExecutor> core_;
    std::unique_ptr<st::domain::InjectWorker> injection_;
    std::unique_ptr<st::domain::IClipboardPort> clipboard_;
    std::unique_ptr<ClipboardController> clipboard_controller_;
    std::unique_ptr<st::domain::ITaskbarPort> taskbar_;
    std::unique_ptr<AudioStreamService> audio_;
    std::unique_ptr<MicStreamService> mic_;
    std::unique_ptr<SettingsController> settings_controller_;
    std::unique_ptr<SharedFilesController> shared_files_controller_;
    st::domain::FolderHost folder_host_;
    std::unique_ptr<TileController> tile_controller_;
    std::unique_ptr<st::platform::FolderWatcherManager> folder_watcher_;
    std::unique_ptr<SqliteMessageRepository> message_repository_;
    std::unique_ptr<ChatController> chat_controller_;
    std::unique_ptr<ScreenTimeService> screen_time_;
    std::unique_ptr<ScreenTimeController> screen_time_controller_;
    std::unique_ptr<ConnectionController> connection_controller_;

    QVector<FileHistoryEntry> file_history_;
    QString file_current_name_;
    QString file_current_direction_;
    QString file_current_error_;
    qint64 file_current_done_ = 0;
    qint64 file_current_total_ = 0;
    int file_current_state_ = -1;
    QTimer file_progress_timer_;
    bool file_progress_dirty_ = false;

    bool shutdown_ = false;
};

}  // namespace st::host