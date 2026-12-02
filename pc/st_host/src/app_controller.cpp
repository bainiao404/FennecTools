#include "st/host/app_controller.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QTime>
#include <QTimer>

#include <utility>

#include "st/domain/config/app_paths.h"
#include "st/domain/ports/i_clipboard_port.h"
#include "st/domain/ports/i_gamepad.h"
#include "st/domain/ports/i_input_injector.h"
#include "st/host/audio_stream_service.h"
#include "st/host/chat/chat_controller.h"
#include "st/host/clipboard_controller.h"
#include "st/host/connection_controller.h"
#include "st/host/chat/sqlite_message_repository.h"
#include "st/host/mic_stream_service.h"
#include "st/host/screen_time/screen_time_service.h"
#include "st/host/screen_time_controller.h"
#include "st/host/settings_controller.h"
#include "st/host/shared_files_controller.h"
#include "st/host/tile_controller.h"
#include "st/host/lan_session_runner.h"
#include "st/platform/folder_watcher.h"
#include "st/platform/vigem_gamepad.h"
#include "st/platform/folder_shell.h"
#include "st/platform/windows_clipboard_port.h"
#include "st/platform/windows_input_injector.h"
#include "st/platform/windows_taskbar_service.h"

namespace st::host {
namespace {

AppController* g_log_target = nullptr;
QtMessageHandler g_previous_handler = nullptr;

const char* level_name(QtMsgType type) {
    switch (type) {
        case QtDebugMsg: return "DEBUG";
        case QtInfoMsg: return "INFO";
        case QtWarningMsg: return "WARN";
        case QtCriticalMsg: return "ERROR";
        case QtFatalMsg: return "FATAL";
    }
    return "LOG";
}

void message_handler(QtMsgType type, const QMessageLogContext& context,
                     const QString& message) {
    if (g_previous_handler != nullptr) g_previous_handler(type, context, message);
    AppController* target = g_log_target;
    if (target == nullptr) return;
    const QString line = QStringLiteral("%1 [%2] %3")
                             .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")),
                                  QString::fromLatin1(level_name(type)), message);
    QMetaObject::invokeMethod(
        target, [target, line]() { emit target->logLine(line); }, Qt::QueuedConnection);
}

}  // namespace

AppController::AppController(const QString& config_dir_arg, QObject* parent)
    : QObject(parent) {
    installLogHandler();

    file_progress_timer_.setSingleShot(true);
    file_progress_timer_.setInterval(100);
    connect(&file_progress_timer_, &QTimer::timeout, this,
            &AppController::flushFileProgress);

    QString dir_error;
    config_dir_ = st::domain::resolveConfigDir(config_dir_arg, &dir_error);
    if (!dir_error.isEmpty()) qWarning().noquote() << "[config]" << dir_error;
    st::domain::importLegacyConfigFile(config_dir_, QStringLiteral("settings.json"));
    st::domain::importLegacyConfigFile(config_dir_, QStringLiteral("hotkeys.json"));

    QString settings_error;
    settings_ = st::domain::AgentSettings::loadOrCreate(
        QDir(config_dir_).filePath(QStringLiteral("settings.json")), &settings_error);
    if (!settings_error.isEmpty()) qWarning().noquote() << "[settings]" << settings_error;

    shared_files_controller_ = std::make_unique<SharedFilesController>(
        settings_, [this]() { return saveSettings(); },
        [this]() {
            notifyFolderRootsChanged();
            updateFolderWatchers();
        },
        [this](const QString& dir) {
            if (connection_controller_ != nullptr) {
                connection_controller_->setFileSaveDirectory(dir);
            }
        },
        [](const QString& path) { st::platform::openFolderPath(path, false); });

    message_repository_ = std::make_unique<SqliteMessageRepository>(
        QDir(config_dir_).filePath(QStringLiteral("messages.db")));
    if (!message_repository_->ensureReady()) {
        qWarning().noquote() << "[chat] message database unavailable:"
                             << message_repository_->lastError();
    }
    chat_controller_ = std::make_unique<ChatController>(
        *message_repository_, QDir(config_dir_).filePath(QStringLiteral("chat-thumbnails")));
    chat_controller_->setSendHandlers(
        [this](const QString& peer, const QString& text, QString* error) {
            return sendChatText(peer, text, error);
        },
        [this](const QString& peer, const QString& path, const QString& caption,
               QString* error) { return sendChatAttachment(peer, path, caption, error); });

    QString hotkey_error;
    hotkeys_ = st::domain::HotkeyMap::loadOrCreate(
        QDir(config_dir_).filePath(QStringLiteral("hotkeys.json")), &hotkey_error);
    if (!hotkey_error.isEmpty()) qWarning().noquote() << "[hotkeys]" << hotkey_error;

    tile_controller_ = std::make_unique<TileController>(config_dir_);
    tile_controller_->setNotifyHandler([this]() { notifyTilesChanged(); });

    injector_ = st::platform::create_windows_input_injector();
    gamepad_ = st::platform::create_vigem_gamepad();
    core_ = std::make_unique<st::domain::CoreExecutor>();
    core_->start();
    injection_ = std::make_unique<st::domain::InjectWorker>(*injector_, gamepad_.get());
    injection_->start();

    clipboard_ = st::platform::create_windows_clipboard_port();
    clipboard_controller_ = std::make_unique<ClipboardController>(
        clipboard_.get(), settings_,
        [this]() { return saveSettings(); },
        [this]() { applyClipboardSettingsToRunners(); });
    clipboard_controller_->setPushNowHandler([this]() {
        if (connection_controller_ != nullptr) connection_controller_->pushClipboardNow();
    });
    connect(clipboard_controller_.get(), &ClipboardController::readyChanged, this,
            [this](bool ok, const QString& error) { emit clipboardReady(ok, error); });
    clipboard_->start();

    taskbar_ = st::platform::create_windows_taskbar_service();
    taskbar_->start();

    audio_ = std::make_unique<AudioStreamService>(
        QDir(config_dir_).filePath(QStringLiteral("audio-route-state.json")));
    audio_->setBitrate(settings_.audio_bitrate_kbps);
    audio_->setOutputMode(settings_.audio_output_mode == QStringLiteral("driver")
                              ? AudioOutputMode::Driver
                              : AudioOutputMode::Mirror);
    audio_->setPreferredVirtualEndpoint(settings_.audio_virtual_device);

    mic_ = std::make_unique<MicStreamService>(
        QDir(config_dir_).filePath(QStringLiteral("audio-route-state-mic.json")));
    mic_->setAutoTakeover(settings_.mic_auto_takeover);
    mic_->setPreferredEndpoints(settings_.mic_preferred_render,
                                settings_.mic_preferred_capture);
    audio_->setConflictProbe([mic = mic_.get()](const std::string& capture_id) {
        return mic->streaming() && mic->renderEndpointId() == capture_id;
    });
    mic_->setConflictProbe([audio = audio_.get()](const std::string& render_id) {
        return audio->streaming() && audio->captureEndpointId() == render_id;
    });

    SettingsControllerDeps settings_deps;
    settings_deps.audio = audio_.get();
    settings_deps.mic = mic_.get();
    settings_deps.save_settings = [this]() { return saveSettings(); };
    settings_deps.apply_move_scale = [this](double scale) {
        if (connection_controller_ != nullptr) connection_controller_->setMoveScale(scale);
    };
    settings_deps.config_dir = config_dir_;
    settings_deps.open_config = [this]() { openConfigFolder(); };
    settings_deps.hotkey_count = [this]() { return static_cast<int>(hotkeys_.size()); };
    settings_deps.gamepad_available = [this]() { return gamepadAvailable(); };
    settings_deps.lan.connection_mode = [this]() { return connection_controller_->connectionMode(); };
    settings_deps.lan.set_connection_mode = [this](const QString& mode) {
        return connection_controller_->setConnectionMode(mode);
    };
    settings_deps.lan.listening = [this]() { return connection_controller_->lanListening(); };
    settings_deps.lan.server_enabled = [this]() {
        return connection_controller_->lanServerEnabled();
    };
    settings_deps.lan.set_server_enabled = [this](bool enabled) {
        return connection_controller_->setLanServerEnabled(enabled);
    };
    settings_deps.lan.discovery_enabled = [this]() {
        return connection_controller_->lanDiscoveryEnabled();
    };
    settings_deps.lan.set_discovery_enabled = [this](bool enabled) {
        return connection_controller_->setLanDiscoveryEnabled(enabled);
    };
    settings_deps.lan.port = [this]() { return connection_controller_->lanConfiguredPort(); };
    settings_deps.lan.set_port = [this](int port) {
        return connection_controller_->setLanPort(port);
    };
    settings_deps.lan.pair_code = [this]() { return connection_controller_->lanPairCode(); };
    settings_deps.lan.set_pair_code = [this](const QString& code, QString* error) {
        return connection_controller_->setLanPairCode(code, error);
    };
    settings_deps.lan.regenerate_pair_code = [this]() {
        return connection_controller_->regenerateLanPairCode();
    };
    settings_deps.lan.paired_devices = [this]() {
        return connection_controller_->lanPairedDevices();
    };
    settings_deps.lan.remove_paired_device = [this](const QString& id) {
        return connection_controller_->removeLanPairedDevice(id);
    };
    settings_controller_ =
        std::make_unique<SettingsController>(settings_, std::move(settings_deps));

    screen_time_ = std::make_unique<ScreenTimeService>(config_dir_, settings_);
    connect(screen_time_.get(), &ScreenTimeService::notice, this,
            [this](st::domain::ScreenTimeNotice notice) {
                emit screenTimeNotice(std::move(notice));
            });
    screen_time_controller_ = std::make_unique<ScreenTimeController>(
        screen_time_.get(), settings_, config_dir_,
        [this]() { return saveSettings(); },
        [this]() { openConfigFolder(); });
    screen_time_->start();

    folder_host_.roots = [this]() {
        std::vector<st::domain::FolderRoot> roots;
        for (const auto& folder : settings_.shared_folders) {
            const QFileInfo info(folder.path);
            const bool ready =
                folder.sync_writable && info.isDir() && info.isWritable();
            roots.push_back(st::domain::FolderRoot{folder.id, folder.name, folder.path,
                                                   folder.sync_writable, ready});
        }
        return roots;
    };
    folder_host_.allow_executable = [this]() {
        return settings_.folder_allow_open_executable;
    };
    folder_host_.allow_sync_executable = [this]() {
        return settings_.folder_allow_sync_executable;
    };
    folder_watcher_ = std::make_unique<st::platform::FolderWatcherManager>();
    folder_host_.suppress_watcher = [this](const QString& path) {
        if (folder_watcher_ != nullptr) folder_watcher_->suppressPath(path);
    };
    updateFolderWatchers();
    folder_host_.open_path = [](const QString& path, bool reveal) {
        st::platform::openFolderPath(path, reveal);
    };
    folder_host_.thumbnail_png = [](const QString& path, int size) {
        return st::platform::folderThumbnailPng(path, size);
    };
    folder_host_.preview_jpeg = [](const QString& path, int max_dim, int quality) {
        return st::platform::folderPreviewJpeg(path, max_dim, quality);
    };

    ConnectionControllerDeps connection_deps{settings_};
    connection_deps.save_settings = [this]() { return saveSettings(); };
    connection_deps.make_link_runner = [this]() {
        return std::make_unique<LinkRunner>(*core_, *injection_, hotkeys_, clipboard_.get(),
                                            gamepad_.get(), taskbar_.get(), audio_.get(),
                                            mic_.get(), folder_host_, message_repository_.get(),
                                            tile_controller_->makeHost());
    };
    connection_deps.make_lan_runner =
        [this](std::function<void(st::transport::TcpTransport*)> dispose_transport) {
            return std::make_unique<LanSessionRunner>(
                *core_, *injection_, hotkeys_, clipboard_.get(), gamepad_.get(), taskbar_.get(),
                audio_.get(), mic_.get(), folder_host_, std::move(dispose_transport),
                message_repository_.get(), tile_controller_->makeHost());
        };
    connection_deps.audio_available = [this]() {
        return audio_ != nullptr && audio_->available();
    };
    connection_deps.mic_available = [this]() { return mic_ != nullptr && mic_->available(); };
    connection_deps.gamepad_available = [this]() { return gamepadAvailable(); };
    connection_controller_ =
        std::make_unique<ConnectionController>(std::move(connection_deps));

    connect(connection_controller_.get(), &ConnectionController::fileTransferProgress, this,
            [this](QString direction, QString name, qint64 done, qint64 total, int state,
                   QString error) {
                onFileProgress(std::move(direction), std::move(name), done, total, state,
                               std::move(error));
            });
    connect(connection_controller_.get(), &ConnectionController::clipboardPushStarted,
            clipboard_controller_.get(), &ClipboardController::pushStarted);
    connect(connection_controller_.get(), &ConnectionController::clipboardPushFinished,
            clipboard_controller_.get(), &ClipboardController::pushFinished);
    connect(connection_controller_.get(), &ConnectionController::clipboardPasteApplied,
            clipboard_controller_.get(), &ClipboardController::pasteApplied);
    connect(connection_controller_.get(), &ConnectionController::chatChanged, this,
            &AppController::chatChanged, Qt::QueuedConnection);
    connect(connection_controller_.get(), &ConnectionController::chatChanged,
            chat_controller_.get(), &ChatController::onPeerActivity, Qt::QueuedConnection);

    qInfo().noquote() << "[host] config dir:" << config_dir_ << "hotkeys:" << hotkeys_.size()
                      << "gamepad:" << (gamepad_->available() ? "ready" : "unavailable")
                      << "lan:" << settings_.lan_pc_id << "mode:"
                      << settings_.connection_mode;
}

AppController::~AppController() {
    shutdown();
    connection_controller_.reset();
    shared_files_controller_.reset();
    settings_controller_.reset();
    screen_time_controller_.reset();
    screen_time_.reset();
    tile_controller_.reset();
    clipboard_controller_.reset();
    clipboard_.reset();
    taskbar_.reset();
    injection_.reset();
    core_.reset();
    gamepad_.reset();
    injector_.reset();
}

bool AppController::gamepadAvailable() const {
    return gamepad_ != nullptr && gamepad_->available();
}

void AppController::sendFileToPhone(const QString& path, QString* error) {
    const bool link_active =
        connection_controller_ != nullptr &&
        connection_controller_->linkState() == LinkState::Connected;
    if (!link_active) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return;
    }
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable()) {
        if (error != nullptr) *error = QStringLiteral("文件不存在或不可读");
        return;
    }
    if (file_current_state_ == static_cast<int>(st::domain::AttachmentState::Sending) ||
        file_current_state_ == static_cast<int>(st::domain::AttachmentState::WaitAccept) ||
        file_current_state_ == static_cast<int>(st::domain::AttachmentState::Receiving)) {
        if (error != nullptr) *error = QStringLiteral("已有传输进行中");
        return;
    }
    connection_controller_->sendFile(path);
}

void AppController::cancelFileTransfer() {
    if (connection_controller_ != nullptr) connection_controller_->cancelFileTransfer();
}

bool AppController::sendChatText(const QString& peer_key, const QString& text,
                                 QString* error) {
    if (connection_controller_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("该会话当前未连接");
        return false;
    }
    return connection_controller_->sendChatText(peer_key, text, error);
}

bool AppController::sendChatAttachment(const QString& peer_key, const QString& path,
                                       const QString& caption, QString* error) {
    if (connection_controller_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("该会话当前未连接");
        return false;
    }
    return connection_controller_->sendChatAttachment(peer_key, path, caption, error);
}

void AppController::applyClipboardSettingsToRunners() {
    if (connection_controller_ != nullptr) connection_controller_->applyClipboardSettings();
}

void AppController::openConfigFolder() {
    st::platform::openFolderPath(config_dir_, false);
}

QString AppController::diagnosticSummary() const {
    const auto stats = connection_controller_ != nullptr ? connection_controller_->linkStats()
                                                         : LinkStats{};
    const QString state_text = connection_controller_ != nullptr
                                   ? connection_controller_->stateText()
                                   : QStringLiteral("未连接");
    const QString active_transport = connection_controller_ != nullptr
                                         ? connection_controller_->activeTransport()
                                         : QString();
    QString text;
    text += QStringLiteral("SimpleTouch Qt Agent\n");
    text += QStringLiteral("config: %1\n").arg(QDir::toNativeSeparators(config_dir_));
    text += QStringLiteral("link: %1 (%2)\n").arg(state_text, active_transport.isEmpty()
                                                              ? QStringLiteral("none")
                                                              : active_transport);
    text += QStringLiteral("attempts=%1 reconnects=%2 lastDelay=%3ms\n")
                .arg(stats.attempts)
                .arg(stats.reconnects)
                .arg(stats.last_delay_ms);
    text += QStringLiteral("mode=%1 lanListen=%2 port=%3 discovery=%4\n")
                .arg(settings_.connection_mode)
                .arg(connection_controller_ != nullptr && connection_controller_->lanListening()
                         ? QStringLiteral("yes")
                         : QStringLiteral("no"))
                .arg(connection_controller_ != nullptr ? connection_controller_->lanPort() : 0)
                .arg(connection_controller_ != nullptr &&
                             connection_controller_->lanDiscoveryRunning()
                         ? QStringLiteral("on")
                         : QStringLiteral("off"));
    if (connection_controller_ != nullptr &&
        !connection_controller_->lanLastError().isEmpty()) {
        text += QStringLiteral("lanError: %1\n").arg(connection_controller_->lanLastError());
    }
    text += QStringLiteral("pairedLAN=%1 sharedFolders=%2 hotkeys=%3\n")
                .arg(settings_.lan_paired_devices.size())
                .arg(settings_.shared_folders.size())
                .arg(hotkeys_.size());
    text += QStringLiteral("gamepad=%1 audioEncoder=%2 micPipeline=%3\n")
                .arg(gamepadAvailable() ? QStringLiteral("yes") : QStringLiteral("no"))
                .arg(connection_controller_ != nullptr &&
                             connection_controller_->audioAvailable()
                         ? QStringLiteral("yes")
                         : QStringLiteral("no"))
                .arg(connection_controller_ != nullptr &&
                             connection_controller_->micAvailable()
                         ? QStringLiteral("yes")
                         : QStringLiteral("no"));
    text += QStringLiteral("audioMode=%1 driverRoute=%2 micRoute=%3\n")
                .arg(settings_.audio_output_mode)
                .arg(audio_ != nullptr && audio_->routeApplied() ? QStringLiteral("applied")
                                                                 : QStringLiteral("-"))
                .arg(mic_ != nullptr && mic_->routeApplied() ? QStringLiteral("applied")
                                                             : QStringLiteral("-"));
    text += QStringLiteral("clipboard=%1 text=%2 image=%3 pushOnConnect=%4\n")
                .arg(clipboard_controller_ != nullptr && clipboard_controller_->portReady()
                     ? QStringLiteral("ready")
                     : QStringLiteral("down"))
                .arg(settings_.clipboard_text_enabled ? QStringLiteral("on")
                                                      : QStringLiteral("off"))
                .arg(settings_.clipboard_image_enabled ? QStringLiteral("on")
                                                       : QStringLiteral("off"))
                .arg(settings_.clipboard_push_on_connect ? QStringLiteral("on")
                                                         : QStringLiteral("off"));
    return text;
}

void AppController::notifyFolderRootsChanged() {
    notifyFolderRootsChanged(QString());
}

void AppController::notifyFolderRootsChanged(const QString& changed_path) {
    if (connection_controller_ != nullptr) {
        connection_controller_->notifyFolderRootsChanged(changed_path);
    }
}

void AppController::notifyTilesChanged() {
    if (connection_controller_ != nullptr) connection_controller_->notifyTilesChanged();
}

void AppController::updateFolderWatchers() {
    if (folder_watcher_ == nullptr) return;
    std::vector<QString> roots;
    for (const auto& folder : settings_.shared_folders) {
        if (!folder.sync_writable) continue;
        if (!QFileInfo(folder.path).isDir() || !QFileInfo(folder.path).isWritable()) continue;
        roots.push_back(folder.path);
    }
    folder_watcher_->setRoots(roots, [this](const QString& root) {
        qInfo().noquote() << "[folder-watcher] changed" << root;
        QTimer::singleShot(2000, this, [this, root]() { notifyFolderRootsChanged(root); });
    });
}

void AppController::onFileProgress(QString direction, QString name, qint64 bytes_done,
                                   qint64 total_bytes, int state, QString error) {
    file_current_direction_ = std::move(direction);
    file_current_name_ = std::move(name);
    file_current_done_ = bytes_done;
    file_current_total_ = total_bytes;
    file_current_state_ = state;
    file_current_error_ = std::move(error);
    const auto transfer_state = static_cast<st::domain::AttachmentState>(state);
    if (transfer_state == st::domain::AttachmentState::Completed ||
        transfer_state == st::domain::AttachmentState::Failed ||
        transfer_state == st::domain::AttachmentState::Cancelled) {
        FileHistoryEntry entry;
        entry.time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
        entry.direction = file_current_direction_;
        entry.name = file_current_name_;
        entry.bytes = file_current_total_;
        if (transfer_state == st::domain::AttachmentState::Completed) {
            entry.result = QStringLiteral("成功");
        } else if (transfer_state == st::domain::AttachmentState::Cancelled) {
            entry.result = QStringLiteral("已取消");
        } else {
            entry.result = file_current_error_.isEmpty() ? QStringLiteral("失败")
                                                         : file_current_error_;
        }
        file_history_.prepend(entry);
        if (file_history_.size() > 100) file_history_.resize(100);
        emit fileHistoryChanged();
        if (clipboard_controller_ != nullptr) clipboard_controller_->requestSnapshot();
        file_progress_dirty_ = false;
        file_progress_timer_.stop();
        emit fileProgressChanged();
        return;
    }

    file_progress_dirty_ = true;
    if (!file_progress_timer_.isActive()) {
        // First event of a throttle window goes out immediately so the UI reacts at
        // once; subsequent 32 KiB steps are coalesced into the single-shot timer.
        file_progress_dirty_ = false;
        emit fileProgressChanged();
        file_progress_timer_.start();
    }
}

void AppController::flushFileProgress() {
    if (!file_progress_dirty_) return;
    file_progress_dirty_ = false;
    emit fileProgressChanged();
}

namespace {
QString format_bytes(qint64 bytes) {
    if (bytes >= 1024LL * 1024LL) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0),
                                           0, 'f', 1);
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}
}  // namespace

bool AppController::saveSettings() {
    QString error;
    const bool ok =
        settings_.save(QDir(config_dir_).filePath(QStringLiteral("settings.json")), &error);
    if (!ok) qWarning().noquote() << "[settings]" << error;
    return ok;
}


void AppController::shutdown() {
    if (shutdown_) return;
    shutdown_ = true;
    if (screen_time_ != nullptr) screen_time_->stop();
    if (connection_controller_ != nullptr) connection_controller_->shutdown();
    if (mic_ != nullptr) mic_->stop();
    if (audio_ != nullptr) audio_->stop();
    if (taskbar_ != nullptr) taskbar_->stop();
    if (core_ != nullptr) core_->stop();
    if (injection_ != nullptr) injection_->stop();
    if (clipboard_ != nullptr) clipboard_->stop();
    removeLogHandler();
}

void AppController::installLogHandler() {
    g_log_target = this;
    g_previous_handler = qInstallMessageHandler(message_handler);
}

void AppController::removeLogHandler() {
    if (g_log_target == this) {
        qInstallMessageHandler(g_previous_handler);
        g_log_target = nullptr;
        g_previous_handler = nullptr;
    }
}


}  // namespace st::host