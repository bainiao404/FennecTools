// Host composition root for the Qt agent: owns long-lived settings, hotkeys,
// core executor, injection worker, clipboard port, ViGEm gamepad and the
// feature facades (connection/LAN, clipboard, settings, files, tiles, chat).
#pragma once

#include <QObject>
#include <QString>

#include <memory>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/folders/folder_session.h"
#include "fennec/domain/ports/i_taskbar_port.h"
#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::domain {
class IClipboardPort;
class IGamepad;
class IInputInjector;
}  // namespace fennec::domain

namespace fennec::platform {
class FolderWatcherManager;
}  // namespace fennec::platform

namespace fennec::host {

class AudioStreamService;
class MicStreamService;
class SqliteMessageRepository;
class ChatController;
class ClipboardController;
class ConnectionController;
class FileTransferController;
class ScreenTimeController;
class ScreenTimeService;
class SettingsController;
class SharedFilesController;
class TileController;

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

    // ---- Files (M6 / S2B facade) ----
    [[nodiscard]] FileTransferController* fileTransferController() const {
        return file_transfer_controller_.get();
    }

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
    void chatChanged(QString peer_key);
    void screenTimeNotice(fennec::domain::ScreenTimeNotice notice);

private:
    void installLogHandler();
    void removeLogHandler();

    void notifyTilesChanged();
    bool sendChatText(const QString& peer_key, const QString& text, QString* error);
    bool sendChatAttachment(const QString& peer_key, const QString& path,
                            const QString& caption, QString* error);
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void updateFolderWatchers();
    void applyClipboardSettingsToRunners();
    bool saveSettings();

    QString config_dir_;
    fennec::domain::AgentSettings settings_;
    fennec::domain::HotkeyMap hotkeys_;

    std::unique_ptr<fennec::domain::IInputInjector> injector_;
    std::unique_ptr<fennec::domain::IGamepad> gamepad_;
    std::unique_ptr<fennec::domain::CoreExecutor> core_;
    std::unique_ptr<fennec::domain::InjectWorker> injection_;
    std::unique_ptr<fennec::domain::IClipboardPort> clipboard_;
    std::unique_ptr<ClipboardController> clipboard_controller_;
    std::unique_ptr<fennec::domain::ITaskbarPort> taskbar_;
    std::unique_ptr<AudioStreamService> audio_;
    std::unique_ptr<MicStreamService> mic_;
    std::unique_ptr<SettingsController> settings_controller_;
    std::unique_ptr<SharedFilesController> shared_files_controller_;
    fennec::domain::FolderHost folder_host_;
    std::unique_ptr<TileController> tile_controller_;
    std::unique_ptr<fennec::platform::FolderWatcherManager> folder_watcher_;
    std::unique_ptr<SqliteMessageRepository> message_repository_;
    std::unique_ptr<ChatController> chat_controller_;
    std::unique_ptr<ScreenTimeService> screen_time_;
    std::unique_ptr<ScreenTimeController> screen_time_controller_;
    std::unique_ptr<ConnectionController> connection_controller_;
    std::unique_ptr<FileTransferController> file_transfer_controller_;

    bool shutdown_ = false;
};

}  // namespace fennec::host