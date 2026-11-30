#include "st/host/app_controller.h"

#include <QDateTime>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTime>
#include <QTimer>

#include <algorithm>
#include <span>
#include <utility>

#include "st/domain/config/app_paths.h"
#include "st/domain/ports/i_clipboard_port.h"
#include "st/domain/ports/i_gamepad.h"
#include "st/domain/ports/i_input_injector.h"
#include "st/host/audio_stream_service.h"
#include "st/host/chat/chat_controller.h"
#include "st/host/chat/sqlite_message_repository.h"
#include "st/host/mic_stream_service.h"
#include "st/host/screen_time/screen_time_service.h"
#include "st/host/lan_auth.h"
#include "st/host/lan_discovery_responder.h"
#include "st/host/lan_session_runner.h"
#include "st/platform/audio_endpoints.h"
#include "st/platform/folder_watcher.h"
#include "st/platform/lan_crypto.h"
#include "st/platform/vigem_gamepad.h"
#include "st/platform/folder_shell.h"
#include "st/platform/tile_actions.h"
#include "st/platform/tile_apps.h"
#include "st/platform/tile_icons.h"
#include "st/platform/windows_clipboard_port.h"
#include "st/platform/windows_input_injector.h"
#include "st/platform/windows_taskbar_service.h"
#include "st/protocol/constants.h"
#include "st/protocol/tile_document.h"
#include "st/transport/lan/lan_addresses.h"
#include "st/transport/lan/lan_discovery_codec.h"
#include "st/transport/lan/lan_pairing_code.h"
#include "st/transport/lan/tcp_transport.h"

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
    ensureLanIdentity();
    loadLanBook();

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

    QString tile_error;
    tile_layout_ = std::make_unique<st::domain::TileLayoutStore>(
        st::domain::TileLayoutStore::loadOrCreate(
            QDir(config_dir_).filePath(QStringLiteral("tiles.json")), &tile_error));
    if (!tile_error.isEmpty()) qWarning().noquote() << "[tile]" << tile_error;
    tile_icons_ = std::make_unique<st::platform::TileIconService>(
        QDir(config_dir_).filePath(QStringLiteral("tile-icons")),
        QDir(config_dir_).filePath(QStringLiteral("tile-assets")));
    tile_icons_->start();
    {
        std::lock_guard lock(tile_mutex_);
        rebuildTileCachesLocked();
    }

    injector_ = st::platform::create_windows_input_injector();
    gamepad_ = st::platform::create_vigem_gamepad();
    core_ = std::make_unique<st::domain::CoreExecutor>();
    core_->start();
    injection_ = std::make_unique<st::domain::InjectWorker>(*injector_, gamepad_.get());
    injection_->start();

    clipboard_ = st::platform::create_windows_clipboard_port();
    clipboard_->setReadyCallback([this](bool ok, std::string error) {
        clipboard_ready_ = ok;
        emit clipboardReady(ok, QString::fromStdString(error));
        if (ok) requestClipboardSnapshot();
    });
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

    screen_time_ = std::make_unique<ScreenTimeService>(config_dir_, settings_);
    connect(screen_time_.get(), &ScreenTimeService::notice, this,
            [this](st::domain::ScreenTimeNotice notice) {
                emit screenTimeNotice(std::move(notice));
            });
    connect(screen_time_.get(), &ScreenTimeService::changed, this,
            &AppController::screenTimeChanged);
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

    runner_ = std::make_unique<LinkRunner>(*core_, *injection_, hotkeys_, clipboard_.get(),
                                           gamepad_.get(), taskbar_.get(), audio_.get(),
                                           mic_.get(), folder_host_,
                                           message_repository_.get(), makeTileHost());
    runner_->setClipboardSettings(settings_.clipboard_text_enabled,
                                  settings_.clipboard_push_on_connect,
                                  settings_.clipboard_image_enabled,
                                  settings_.clipboard_image_max_kb);
    runner_->setFileSaveDirectory(settings_.file_save_directory);
    connect(runner_.get(), &LinkRunner::fileTransferProgress, this,
            [this](QString direction, QString name, qint64 done, qint64 total, int state,
                   QString error) {
                onFileProgress(std::move(direction), std::move(name), done, total, state,
                               std::move(error));
            });
    connect(runner_.get(), &LinkRunner::clipboardPushStarted, this,
            [this](QString kind, int bytes) {
                onClipboardPushStarted(std::move(kind), bytes);
            });
    connect(runner_.get(), &LinkRunner::clipboardPushFinished, this,
            [this](bool ok, QString detail) {
                onClipboardPushFinished(ok, std::move(detail));
            });
    connect(runner_.get(), &LinkRunner::clipboardPasteApplied, this,
            [this](quint32 id, quint8 kind, quint8 result) {
                onClipboardPasteApplied(id, kind, result);
            });
    connect(runner_.get(), &LinkRunner::chatChanged, this, &AppController::chatChanged,
            Qt::QueuedConnection);
    connect(runner_.get(), &LinkRunner::chatChanged, chat_controller_.get(),
            &ChatController::onPeerActivity, Qt::QueuedConnection);
    connect(runner_.get(), &LinkRunner::stateChanged, this, [this](const QString& status) {
        state_text_ = status;
        emit stateChanged(status);
    });
    connect(runner_.get(), &LinkRunner::connected, this,
            [this](const QString& peer, std::uint16_t version, std::uint32_t caps) {
                emit connected(peer, version, caps);
            });
    connect(runner_.get(), &LinkRunner::linkEnded, this, [this](const QString& reason) {
        emit linkEnded(reason);
    });
    connect(runner_.get(), &LinkRunner::errorOccurred, this, [this](const QString& message) {
        emit errorOccurred(message);
    });
    connect(runner_.get(), &LinkRunner::retryScheduled, this,
            [this](int attempt, int delayMs, int maxRetries) {
                emit retryScheduled(attempt, delayMs, maxRetries);
            });
    connect(runner_.get(), &LinkRunner::retryCleared, this, [this]() { emit retryCleared(); });
    connect(runner_.get(), &LinkRunner::gaveUp, this, [this](const QString& reason) {
        emit gaveUp(reason);
    });

    initializeLanServices();

    qInfo().noquote() << "[host] config dir:" << config_dir_ << "hotkeys:" << hotkeys_.size()
                      << "gamepad:" << (gamepad_->available() ? "ready" : "unavailable")
                      << "lan:" << settings_.lan_pc_id << "mode:"
                      << settings_.connection_mode;
    initialized_ = true;
}

AppController::~AppController() {
    shutdown();
    screen_time_.reset();
    lan_runner_.reset();
    lan_discovery_.reset();
    lan_server_.reset();
    runner_.reset();
    clipboard_.reset();
    taskbar_.reset();
    injection_.reset();
    core_.reset();
    gamepad_.reset();
    injector_.reset();
}

LinkState AppController::linkState() const {
    // 蓝牙 runner 活动态优先（含 Connecting/Reconnecting）；蓝牙空闲/停止时看局域网会话，
    // 否则 LAN 已连接时 UI（linkState 消费方）会把链路误判为未连接。
    if (runner_ != nullptr) {
        const auto bt = runner_->state();
        if (bt == LinkState::Connecting || bt == LinkState::Connected ||
            bt == LinkState::Reconnecting) {
            return bt;
        }
    }
    if (lan_runner_ != nullptr && lan_runner_->isActive()) return LinkState::Connected;
    return LinkState::Idle;
}

bool AppController::gamepadAvailable() const {
    return gamepad_ != nullptr && gamepad_->available();
}

LinkStats AppController::linkStats() const {
    return runner_ != nullptr ? runner_->stats() : LinkStats{};
}

st::domain::InjectWorker::Stats AppController::injectStats() const {
    return injection_ != nullptr ? injection_->stats() : st::domain::InjectWorker::Stats{};
}

void AppController::saveConnectionTarget(const QString& device, const QString& address,
                                            int reconnect_retries) {
    if (!initialized_ || shutdown_) return;
    if (!device.trimmed().isEmpty()) settings_.device_name = device.trimmed();
    settings_.address = address.trimmed();
    settings_.reconnect_retries = std::clamp(reconnect_retries, 0, 1000);
    saveSettings();
}

void AppController::startLink(const QString& device, const QString& address,
                              int reconnect_retries) {
    if (!initialized_ || shutdown_ || runner_ == nullptr) return;
    const bool lan_only = settings_.connection_mode == QStringLiteral("lan");
    if (!lan_only && device.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("目标设备名为空"));
        return;
    }
    if (!device.trimmed().isEmpty()) settings_.device_name = device.trimmed();
    settings_.address = address.trimmed();
    settings_.reconnect_retries = std::clamp(reconnect_retries, 0, 1000);
    saveSettings();

    link_desired_ = true;
    bt_paused_for_lan_ = false;

    if (settings_.connection_mode != QStringLiteral("bt")) {
        startLanServices();
    } else {
        stopLanServices();
    }
    refreshLanInfo();

    if (lan_only) {
        state_text_ = lan_server_ != nullptr && lan_server_->isListening()
                          ? QStringLiteral("仅局域网模式，监听中…")
                          : QStringLiteral("仅局域网模式，等待局域网服务…");
        emit stateChanged(state_text_);
        emit lanStatusChanged();
        qInfo().noquote() << "[host] start LAN-only mode";
        return;
    }

    LinkConfig config;
    config.device_name = settings_.device_name;
    config.address = settings_.address;
    config.max_retries = settings_.reconnect_retries;
    config.move_scale = settings_.move_scale;
    runner_->setConfig(config);
    qInfo().noquote() << "[host] start link:" << settings_.device_name
                      << "reconnect=" << settings_.reconnect_retries
                      << "mode=" << settings_.connection_mode;
    runner_->start();
}

void AppController::stopLink() {
    link_desired_ = false;
    if (lan_runner_ != nullptr) lan_runner_->stop();
    stopLanServices();
    if (runner_ != nullptr) runner_->stop();
    active_transport_.clear();
    emit transportChanged(QString());
    state_text_ = QStringLiteral("已停止");
    emit stateChanged(state_text_);
    emit lanStatusChanged();
}

void AppController::setMoveScale(double scale) {
    settings_.move_scale = std::clamp(scale, 0.1, 3.0);
    if (runner_ != nullptr) runner_->setMoveScale(settings_.move_scale);
    saveSettings();
}

bool AppController::audioAvailable() const {
    return audio_ != nullptr && audio_->available();
}

QString AppController::audioActiveVirtualName() const {
    return audio_ != nullptr ? audio_->activeVirtualName() : QString();
}

int AppController::audioFrameRate() const { return audio_ != nullptr ? audio_->lastFrameRate() : 0; }

QVector<AudioEndpointChoice> AppController::audioRenderEndpoints() const {
    QVector<AudioEndpointChoice> out;
    const auto endpoints = st::platform::listRenderEndpoints();
    out.reserve(endpoints.size());
    for (const auto& endpoint : endpoints) {
        out.push_back(AudioEndpointChoice{endpoint.id, endpoint.friendly_name,
                                          endpoint.interface_name, endpoint.displayName(),
                                          endpoint.suspected_virtual});
    }
    return out;
}

QVector<AudioEndpointChoice> AppController::audioCaptureEndpoints() const {
    QVector<AudioEndpointChoice> out;
    const auto endpoints = st::platform::listCaptureEndpoints();
    out.reserve(endpoints.size());
    for (const auto& endpoint : endpoints) {
        out.push_back(AudioEndpointChoice{endpoint.id, endpoint.friendly_name,
                                          endpoint.interface_name, endpoint.displayName(),
                                          endpoint.suspected_virtual});
    }
    return out;
}

void AppController::setAudioBitrate(int kbps) {
    settings_.audio_bitrate_kbps = std::clamp(kbps, 96, 256);
    if (audio_ != nullptr) audio_->setBitrate(settings_.audio_bitrate_kbps);
    saveSettings();
}

bool AppController::setAudioOutputMode(const QString& mode) {
    if (mode != QStringLiteral("mirror") && mode != QStringLiteral("driver")) return false;
    settings_.audio_output_mode = mode;
    if (audio_ != nullptr) {
        audio_->setOutputMode(mode == QStringLiteral("driver") ? AudioOutputMode::Driver
                                                              : AudioOutputMode::Mirror);
    }
    saveSettings();
    qInfo().noquote() << "[audio] output mode =" << mode;
    return true;
}

void AppController::setAudioVirtualDevice(const QString& id_or_name) {
    settings_.audio_virtual_device = id_or_name;
    if (audio_ != nullptr) audio_->setPreferredVirtualEndpoint(id_or_name);
    saveSettings();
}

bool AppController::micAvailable() const { return mic_ != nullptr && mic_->available(); }

QString AppController::micActiveRenderName() const {
    return mic_ != nullptr ? mic_->activeRenderName() : QString();
}

int AppController::micFrameRate() const { return mic_ != nullptr ? mic_->lastFrameRate() : 0; }

void AppController::setMicAutoTakeover(bool enabled) {
    settings_.mic_auto_takeover = enabled;
    if (mic_ != nullptr) mic_->setAutoTakeover(enabled);
    saveSettings();
}

void AppController::setMicPreferredEndpoints(const QString& render, const QString& capture) {
    settings_.mic_preferred_render = render;
    settings_.mic_preferred_capture = capture;
    if (mic_ != nullptr) mic_->setPreferredEndpoints(render, capture);
    saveSettings();
}

QString AppController::fileSaveDirectory() const {
    if (!settings_.file_save_directory.trimmed().isEmpty()) {
        return QDir::cleanPath(settings_.file_save_directory);
    }
    QString base = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (base.isEmpty()) base = QDir::homePath();
    return QDir(base).filePath(QStringLiteral("SimpleTouch"));
}

void AppController::setFileSaveDirectory(const QString& path) {
    settings_.file_save_directory = QDir::cleanPath(path.trimmed());
    if (runner_ != nullptr) runner_->setFileSaveDirectory(settings_.file_save_directory);
    if (lan_runner_ != nullptr) {
        lan_runner_->setFileSaveDirectory(settings_.file_save_directory);
    }
    saveSettings();
}

void AppController::sendFileToPhone(const QString& path, QString* error) {
    const bool lan_active = lan_runner_ != nullptr && lan_runner_->isActive();
    const bool bt_active = runner_ != nullptr && runner_->state() == LinkState::Connected;
    if (!lan_active && !bt_active) {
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
    if (lan_active) {
        lan_runner_->sendFile(path);
    } else {
        runner_->sendFile(path);
    }
}

void AppController::cancelFileTransfer() {
    if (lan_runner_ != nullptr && lan_runner_->isActive()) {
        lan_runner_->cancelFileTransfer();
    } else if (runner_ != nullptr) {
        runner_->cancelFileTransfer();
    }
}

bool AppController::sendChatText(const QString& peer_key, const QString& text,
                                 QString* error) {
    if (error != nullptr) error->clear();
    if (lan_runner_ != nullptr && lan_runner_->isActive() &&
        lan_runner_->peerKey() == peer_key) {
        return lan_runner_->sendChatText(text, error);
    }
    if (runner_ != nullptr && runner_->state() == LinkState::Connected &&
        runner_->peerKey() == peer_key) {
        return runner_->sendChatText(text, error);
    }
    if (error != nullptr) *error = QStringLiteral("该会话当前未连接");
    return false;
}

bool AppController::sendChatAttachment(const QString& peer_key, const QString& path,
                                       const QString& caption, QString* error) {
    if (error != nullptr) error->clear();
    if (lan_runner_ != nullptr && lan_runner_->isActive() &&
        lan_runner_->peerKey() == peer_key) {
        return lan_runner_->sendChatAttachment(path, caption, error);
    }
    if (runner_ != nullptr && runner_->state() == LinkState::Connected &&
        runner_->peerKey() == peer_key) {
        return runner_->sendChatAttachment(path, caption, error);
    }
    if (error != nullptr) *error = QStringLiteral("该会话当前未连接");
    return false;
}

bool AppController::addSharedFolder(const QString& path, const QString& name,
                                    QString* error) {
    if (settings_.shared_folders.size() >= 8) {
        if (error != nullptr) *error = QStringLiteral("最多 8 个共享文件夹");
        return false;
    }
    const QFileInfo info(path);
    if (!info.isDir() || !QDir::isAbsolutePath(path)) {
        if (error != nullptr) *error = QStringLiteral("目录不存在或不是绝对路径");
        return false;
    }
    const QString clean_path = QDir::cleanPath(info.absoluteFilePath());
    const QString normalized = clean_path.toLower();
    const QByteArray hash = QCryptographicHash::hash(normalized.toUtf8(),
                                                     QCryptographicHash::Md5);
    const QString id = QString::fromLatin1(hash.left(16).toHex());
    for (const auto& folder : settings_.shared_folders) {
        if (folder.id == id) {
            if (error != nullptr) *error = QStringLiteral("该目录已添加");
            return false;
        }
    }
    st::domain::AgentSharedFolder folder;
    folder.id = id;
    folder.path = clean_path;
    folder.name = name.trimmed();
    if (folder.name.isEmpty()) folder.name = QFileInfo(clean_path).fileName();
    if (folder.name.isEmpty()) folder.name = QStringLiteral("文件夹");
    folder.name = folder.name.left(64);
    settings_.shared_folders.push_back(folder);
    saveSettings();
    notifyFolderRootsChanged();
    updateFolderWatchers();
    emit sharedFoldersChanged();
    return true;
}

bool AppController::removeSharedFolder(const QString& id) {
    const auto before = settings_.shared_folders.size();
    settings_.shared_folders.erase(
        std::remove_if(settings_.shared_folders.begin(), settings_.shared_folders.end(),
                       [&id](const st::domain::AgentSharedFolder& folder) {
                           return folder.id == id;
                       }),
        settings_.shared_folders.end());
    if (settings_.shared_folders.size() == before) return false;
    saveSettings();
    notifyFolderRootsChanged();
    updateFolderWatchers();
    emit sharedFoldersChanged();
    return true;
}

bool AppController::renameSharedFolder(const QString& id, const QString& name) {
    for (auto& folder : settings_.shared_folders) {
        if (folder.id != id) continue;
        QString clean = name.trimmed();
        if (clean.isEmpty()) clean = QFileInfo(folder.path).fileName();
        if (clean.isEmpty()) clean = QStringLiteral("文件夹");
        folder.name = clean.left(64);
        saveSettings();
        notifyFolderRootsChanged();
        emit sharedFoldersChanged();
        return true;
    }
    return false;
}

void AppController::openSharedFolder(const QString& id) {
    for (const auto& folder : settings_.shared_folders) {
        if (folder.id != id) continue;
        st::platform::openFolderPath(folder.path, false);
        return;
    }
}

void AppController::setFolderAllowOpenExecutable(bool enabled) {
    settings_.folder_allow_open_executable = enabled;
    saveSettings();
}

void AppController::setFolderAllowSyncExecutable(bool enabled) {
    settings_.folder_allow_sync_executable = enabled;
    saveSettings();
}

bool AppController::setSharedFolderSyncWritable(const QString& id, bool enabled) {
    for (auto& folder : settings_.shared_folders) {
        if (folder.id != id) continue;
        if (folder.sync_writable == enabled) return true;
        folder.sync_writable = enabled;
        saveSettings();
        notifyFolderRootsChanged();
        updateFolderWatchers();
        emit sharedFoldersChanged();
        return true;
    }
    return false;
}

void AppController::setClipboardTextEnabled(bool enabled) {
    settings_.clipboard_text_enabled = enabled;
    saveSettings();
    applyClipboardSettingsToRunners();
}

void AppController::setClipboardPushOnConnect(bool enabled) {
    settings_.clipboard_push_on_connect = enabled;
    saveSettings();
    applyClipboardSettingsToRunners();
}

void AppController::setClipboardImageEnabled(bool enabled) {
    settings_.clipboard_image_enabled = enabled;
    saveSettings();
    applyClipboardSettingsToRunners();
}

void AppController::setClipboardImageMaxKb(int kb) {
    settings_.clipboard_image_max_kb = std::clamp(kb, 512, 4096);
    saveSettings();
    applyClipboardSettingsToRunners();
}

void AppController::applyClipboardSettingsToRunners() {
    if (runner_ != nullptr) {
        runner_->setClipboardSettings(settings_.clipboard_text_enabled,
                                      settings_.clipboard_push_on_connect,
                                      settings_.clipboard_image_enabled,
                                      settings_.clipboard_image_max_kb);
    }
    if (lan_runner_ != nullptr) {
        lan_runner_->setClipboardSettings(settings_.clipboard_text_enabled,
                                          settings_.clipboard_push_on_connect,
                                          settings_.clipboard_image_enabled,
                                          settings_.clipboard_image_max_kb);
    }
}

void AppController::pushClipboardNow() {
    if (lan_runner_ != nullptr && lan_runner_->isActive()) {
        lan_runner_->pushClipboardNow();
    } else if (runner_ != nullptr) {
        runner_->pushClipboardNow();
    }
    requestClipboardSnapshot();
}

void AppController::requestClipboardSnapshot() {
    if (clipboard_ == nullptr) return;
    QPointer<AppController> guard(this);
    clipboard_->readText([guard](std::optional<std::string> text) {
        if (!guard) return;
        if (text.has_value() && !text->empty()) {
            const QString value = QString::fromUtf8(text->data(),
                                                    static_cast<qsizetype>(text->size()));
            guard->clipboard_text_preview_ =
                value.size() > 160 ? value.left(160) + QStringLiteral("…") : value;
            guard->clipboard_image_preview_.clear();
            emit guard->clipboardSnapshotChanged(guard->clipboard_text_preview_, {});
            return;
        }
        guard->clipboard_text_preview_.clear();
        guard->clipboard_->readImage([guard](std::optional<std::string> png) {
            if (!guard) return;
            if (png.has_value() && !png->empty()) {
                guard->clipboard_image_preview_ =
                    QStringLiteral("图片 %1 KB").arg(png->size() / 1024);
            } else {
                guard->clipboard_image_preview_.clear();
            }
            emit guard->clipboardSnapshotChanged({}, guard->clipboard_image_preview_);
        });
    });
}

void AppController::openConfigFolder() {
    st::platform::openFolderPath(config_dir_, false);
}

QString AppController::diagnosticSummary() const {
    const auto stats = linkStats();
    QString text;
    text += QStringLiteral("SimpleTouch Qt Agent\n");
    text += QStringLiteral("config: %1\n").arg(QDir::toNativeSeparators(config_dir_));
    text += QStringLiteral("link: %1 (%2)\n").arg(state_text_, active_transport_.isEmpty()
                                                              ? QStringLiteral("none")
                                                              : active_transport_);
    text += QStringLiteral("attempts=%1 reconnects=%2 lastDelay=%3ms\n")
                .arg(stats.attempts)
                .arg(stats.reconnects)
                .arg(stats.last_delay_ms);
    text += QStringLiteral("mode=%1 lanListen=%2 port=%3 discovery=%4\n")
                .arg(settings_.connection_mode)
                .arg(lanListening() ? QStringLiteral("yes") : QStringLiteral("no"))
                .arg(lanPort())
                .arg(lanDiscoveryRunning() ? QStringLiteral("on") : QStringLiteral("off"));
    if (!lanLastError().isEmpty()) {
        text += QStringLiteral("lanError: %1\n").arg(lanLastError());
    }
    text += QStringLiteral("pairedLAN=%1 sharedFolders=%2 hotkeys=%3\n")
                .arg(settings_.lan_paired_devices.size())
                .arg(settings_.shared_folders.size())
                .arg(hotkeys_.size());
    text += QStringLiteral("gamepad=%1 audioEncoder=%2 micPipeline=%3\n")
                .arg(gamepadAvailable() ? QStringLiteral("yes") : QStringLiteral("no"))
                .arg(audioAvailable() ? QStringLiteral("yes") : QStringLiteral("no"))
                .arg(micAvailable() ? QStringLiteral("yes") : QStringLiteral("no"));
    text += QStringLiteral("audioMode=%1 driverRoute=%2 micRoute=%3\n")
                .arg(settings_.audio_output_mode)
                .arg(audio_ != nullptr && audio_->routeApplied() ? QStringLiteral("applied")
                                                                 : QStringLiteral("-"))
                .arg(mic_ != nullptr && mic_->routeApplied() ? QStringLiteral("applied")
                                                             : QStringLiteral("-"));
    text += QStringLiteral("clipboard=%1 text=%2 image=%3 pushOnConnect=%4\n")
                .arg(clipboardPortReady() ? QStringLiteral("ready") : QStringLiteral("down"))
                .arg(settings_.clipboard_text_enabled ? QStringLiteral("on")
                                                      : QStringLiteral("off"))
                .arg(settings_.clipboard_image_enabled ? QStringLiteral("on")
                                                       : QStringLiteral("off"))
                .arg(settings_.clipboard_push_on_connect ? QStringLiteral("on")
                                                         : QStringLiteral("off"));
    return text;
}

void AppController::setScreenTimeEnabled(bool enabled) {
    if (settings_.screen_time_enabled == enabled) return;
    settings_.screen_time_enabled = enabled;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
    emit screenTimeChanged();
}

void AppController::setScreenTimeIdleSeconds(int seconds) {
    seconds = std::clamp(seconds, 0, 3600);
    if (settings_.screen_time_idle_seconds == seconds) return;
    settings_.screen_time_idle_seconds = seconds;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

void AppController::setScreenTimeDailyGoalMinutes(int minutes) {
    minutes = std::clamp(minutes, 0, 1440);
    if (settings_.screen_time_daily_goal_minutes == minutes) return;
    settings_.screen_time_daily_goal_minutes = minutes;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

void AppController::setScreenTimeRetentionDays(int days) {
    days = std::clamp(days, 30, 365);
    if (settings_.screen_time_retention_days == days) return;
    settings_.screen_time_retention_days = days;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

void AppController::setScreenTimeQuietEnabled(bool enabled) {
    if (settings_.screen_time_quiet_enabled == enabled) return;
    settings_.screen_time_quiet_enabled = enabled;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

void AppController::setScreenTimeQuietWindow(const QString& start, const QString& end) {
    const QTime start_time = QTime::fromString(start, QStringLiteral("HH:mm"));
    const QTime end_time = QTime::fromString(end, QStringLiteral("HH:mm"));
    if (!start_time.isValid() || !end_time.isValid()) return;
    const QString normalized_start = start_time.toString(QStringLiteral("HH:mm"));
    const QString normalized_end = end_time.toString(QStringLiteral("HH:mm"));
    if (settings_.screen_time_quiet_start == normalized_start &&
        settings_.screen_time_quiet_end == normalized_end) {
        return;
    }
    settings_.screen_time_quiet_start = normalized_start;
    settings_.screen_time_quiet_end = normalized_end;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

st::domain::ScreenTimeToday AppController::screenTimeToday() const {
    if (screen_time_ != nullptr) return screen_time_->today();
    st::domain::ScreenTimeToday empty;
    empty.summary.day = QDate::currentDate().toString(Qt::ISODate);
    empty.state = st::domain::ScreenTimeState::Disabled;
    return empty;
}

QVector<st::domain::ScreenTimeDaySummary> AppController::screenTimeDays(
    int count) const {
    return screen_time_ != nullptr ? screen_time_->days(count)
                                   : QVector<st::domain::ScreenTimeDaySummary>{};
}

QVector<st::domain::ScreenTimeAppUsage> AppController::screenTimeAppUsage(
    const QDate& start, const QDate& end) const {
    return screen_time_ != nullptr ? screen_time_->appUsage(start, end)
                                   : QVector<st::domain::ScreenTimeAppUsage>{};
}

QVector<st::domain::ScreenTimeInputDay> AppController::screenTimeInputDays(
    int count) const {
    return screen_time_ != nullptr ? screen_time_->inputDays(count)
                                   : QVector<st::domain::ScreenTimeInputDay>{};
}

void AppController::setScreenTimeInputStatsEnabled(bool enabled) {
    if (settings_.screen_time_input_stats_enabled == enabled) return;
    settings_.screen_time_input_stats_enabled = enabled;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

void AppController::setScreenTimeInputHeatmapEnabled(bool enabled) {
    if (settings_.screen_time_input_heatmap_enabled == enabled) return;
    settings_.screen_time_input_heatmap_enabled = enabled;
    saveSettings();
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
}

st::domain::ScreenTimeInputHeat AppController::screenTimeInputHeat(int days) const {
    return screen_time_ != nullptr ? screen_time_->inputHeat(days)
                                   : st::domain::ScreenTimeInputHeat{};
}

double AppController::screenTimePointerAspect() const {
    return screen_time_ != nullptr ? screen_time_->pointerAspect() : 16.0 / 9.0;
}

QVector<st::domain::ScreenTimeLimit> AppController::screenTimeLimits() const {
    return screen_time_ != nullptr ? screen_time_->limits()
                                   : QVector<st::domain::ScreenTimeLimit>{};
}

bool AppController::setScreenTimeLimit(const QString& app_key,
                                       const QString& display_name, int daily_minutes,
                                       bool enabled, QString* error) {
    const QString key = st::domain::normalize_screen_time_app_key(app_key);
    if (key.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("应用标识为空");
        return false;
    }
    st::domain::AgentScreenTimeLimit* existing = nullptr;
    for (auto& limit : settings_.screen_time_limits) {
        if (limit.app_key == key) {
            existing = &limit;
            break;
        }
    }
    if (existing == nullptr &&
        settings_.screen_time_limits.size() >= st::domain::kScreenTimeMaxLimits) {
        if (error != nullptr) *error = QStringLiteral("最多只能配置 64 个限额");
        return false;
    }
    st::domain::AgentScreenTimeLimit limit;
    limit.app_key = key;
    limit.display_name = display_name.trimmed();
    if (limit.display_name.isEmpty()) limit.display_name = key;
    limit.daily_minutes = std::clamp(daily_minutes, 1, 1440);
    limit.enabled = enabled;
    if (existing != nullptr) {
        *existing = limit;
    } else {
        settings_.screen_time_limits.push_back(limit);
    }
    if (!saveSettings()) {
        if (error != nullptr) *error = QStringLiteral("保存设置失败");
        return false;
    }
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
    return true;
}

bool AppController::removeScreenTimeLimit(const QString& app_key) {
    const QString key = st::domain::normalize_screen_time_app_key(app_key);
    for (auto it = settings_.screen_time_limits.begin();
         it != settings_.screen_time_limits.end(); ++it) {
        if (it->app_key != key) continue;
        settings_.screen_time_limits.erase(it);
        saveSettings();
        if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
        return true;
    }
    return false;
}

bool AppController::setScreenTimeBreakReminder(const QString& app_key,
                                               const QString& display_name,
                                               int minutes, QString* error) {
    const QString key = st::domain::normalize_screen_time_app_key(app_key);
    if (key.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("应用标识为空");
        return false;
    }
    st::domain::AgentScreenTimeBreakReminder* existing = nullptr;
    for (auto& reminder : settings_.screen_time_break_reminders) {
        if (reminder.app_key == key) {
            existing = &reminder;
            break;
        }
    }
    if (existing == nullptr &&
        settings_.screen_time_break_reminders.size() >=
            st::domain::kScreenTimeMaxLimits) {
        if (error != nullptr) *error = QStringLiteral("最多只能配置 64 个连续提醒");
        return false;
    }
    st::domain::AgentScreenTimeBreakReminder reminder;
    reminder.app_key = key;
    reminder.display_name = display_name.trimmed();
    if (reminder.display_name.isEmpty()) reminder.display_name = key;
    reminder.minutes = std::clamp(minutes, 5, 480);
    if (existing != nullptr) {
        *existing = reminder;
    } else {
        settings_.screen_time_break_reminders.push_back(reminder);
    }
    if (!saveSettings()) {
        if (error != nullptr) *error = QStringLiteral("保存设置失败");
        return false;
    }
    if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
    return true;
}

bool AppController::removeScreenTimeBreakReminder(const QString& app_key) {
    const QString key = st::domain::normalize_screen_time_app_key(app_key);
    for (auto it = settings_.screen_time_break_reminders.begin();
         it != settings_.screen_time_break_reminders.end(); ++it) {
        if (it->app_key != key) continue;
        settings_.screen_time_break_reminders.erase(it);
        saveSettings();
        if (screen_time_ != nullptr) screen_time_->setSettings(settings_);
        return true;
    }
    return false;
}

void AppController::clearScreenTimeUsage() {
    if (screen_time_ != nullptr) {
        screen_time_->clearUsage();
    } else {
        emit screenTimeChanged();
    }
}

QString AppController::screenTimeDatabasePath() const {
    return screen_time_ != nullptr
               ? screen_time_->databasePath()
               : QDir(config_dir_).filePath(QStringLiteral("screen_time.db"));
}

QString AppController::screenTimeLastError() const {
    return screen_time_ != nullptr ? screen_time_->lastError() : QString();
}

void AppController::notifyFolderRootsChanged() {
    notifyFolderRootsChanged(QString());
}

void AppController::notifyFolderRootsChanged(const QString& changed_path) {
    if (runner_ != nullptr) runner_->notifyFolderRootsChanged(changed_path);
    if (lan_runner_ != nullptr) lan_runner_->notifyFolderRootsChanged(changed_path);
}

st::domain::TileLayout AppController::tileLayout() const {
    std::lock_guard lock(tile_mutex_);
    return tile_layout_ != nullptr ? tile_layout_->layout() : st::domain::TileLayout{};
}

QString AppController::tilesPath() const {
    return tile_layout_ != nullptr ? tile_layout_->path() : QString();
}

std::uint32_t AppController::tileRevision() const {
    std::lock_guard lock(tile_mutex_);
    return tile_layout_ != nullptr ? tile_layout_->revision() : 0;
}

bool AppController::saveTileLayout(st::domain::TileLayout layout, QString* error) {
    if (tile_layout_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("tiles.json 未加载");
        return false;
    }
    {
        std::lock_guard lock(tile_mutex_);
        tile_layout_->set_layout(std::move(layout));
        if (!tile_layout_->save(error)) return false;
        rebuildTileCachesLocked();
    }
    emit tilesChanged();
    notifyTilesChanged();
    qInfo() << "[tile] layout saved revision=" << tileRevision();
    return true;
}

void AppController::notifyTilesChanged() {
    if (runner_ != nullptr) runner_->notifyTilesChanged();
    if (lan_runner_ != nullptr) lan_runner_->notifyTilesChanged();
}

st::domain::TileHost AppController::makeTileHost() {
    st::domain::TileHost host;
    host.document = [this]() { return tileSnapshot(); };
    host.request_icon = [this](std::string icon_id, st::domain::TileIconCallback callback) {
        requestTileIcon(std::move(icon_id), std::move(callback));
    };
    host.perform_action = [this](std::string board_id, std::uint16_t tile_id) {
        return performTileAction(std::move(board_id), tile_id);
    };
    return host;
}

st::domain::TileDocumentSnapshot AppController::tileSnapshot() const {
    std::lock_guard lock(tile_mutex_);
    return st::domain::TileDocumentSnapshot{tile_doc_revision_, tile_doc_payload_};
}

void AppController::requestTileIcon(std::string icon_id, st::domain::TileIconCallback callback) {
    QMetaObject::invokeMethod(
        this,
        [this, icon_id = std::move(icon_id), callback = std::move(callback)]() {
            QString source;
            {
                std::lock_guard lock(tile_mutex_);
                source = tile_icon_sources_.value(QString::fromStdString(icon_id));
            }
            if (source.isEmpty() || tile_icons_ == nullptr) {
                callback(std::nullopt, true);
                return;
            }
            tile_icons_->request(QString::fromStdString(icon_id), source, callback);
        },
        Qt::QueuedConnection);
}

bool AppController::tileIconPreviewAvailable() const { return tile_icons_ != nullptr; }

void AppController::requestTileIconPreview(const QString& icon_id, const QString& source,
                                           st::domain::TileIconCallback callback) {
    if (tile_icons_ == nullptr) {
        callback(std::nullopt, true);
        return;
    }
    tile_icons_->request(icon_id, source, std::move(callback));
}

QVector<TileAppChoice> AppController::tileApps() const {
    QVector<TileAppChoice> out;
    const auto apps = st::platform::scan_tile_apps();
    out.reserve(apps.size());
    for (const auto& app : apps) {
        out.push_back(TileAppChoice{app.name, app.identity, app.args});
    }
    return out;
}

std::uint8_t AppController::performTileAction(std::string board_id, std::uint16_t tile_id) {
    st::domain::TileAction action;
    bool found = false;
    {
        std::lock_guard lock(tile_mutex_);
        if (tile_layout_ != nullptr) {
            const auto wanted_board = QString::fromStdString(board_id);
            for (const auto& board : tile_layout_->layout().boards) {
                if (board.id != wanted_board) continue;
                for (const auto& tile : board.tiles) {
                    if (tile.id != tile_id) continue;
                    action = tile.action;
                    found = true;
                    break;
                }
                break;
            }
        }
    }
    if (!found) return st::protocol::tile::result::NotFound;
    return st::platform::perform_tile_action(action);
}

void AppController::rebuildTileCachesLocked() {
    tile_doc_payload_.clear();
    tile_doc_revision_ = 0;
    tile_icon_sources_.clear();
    if (tile_layout_ == nullptr) return;
    const auto encoded = st::protocol::encode_tile_document(tile_layout_->document());
    if (!encoded.ok()) {
        qWarning().noquote() << "[tile] document encode failed:" << encoded.error();
        return;
    }
    tile_doc_payload_ = encoded.value();
    tile_doc_revision_ = tile_layout_->revision();
    for (const auto& board : tile_layout_->layout().boards) {
        for (const auto& tile : board.tiles) {
            tile_icon_sources_.insert(st::domain::tile_icon_id(tile),
                                      st::domain::tile_icon_source(tile));
        }
    }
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
        requestClipboardSnapshot();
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

void AppController::onClipboardPushStarted(QString kind, int bytes) {
    ClipboardRecord record;
    record.time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    record.kind = std::move(kind);
    record.size = format_bytes(bytes);
    record.state = QStringLiteral("发送中");
    clipboard_records_.prepend(record);
    if (clipboard_records_.size() > 50) clipboard_records_.resize(50);
    emit clipboardRecordsChanged();
}

void AppController::onClipboardPushFinished(bool ok, QString detail) {
    for (auto& record : clipboard_records_) {
        if (record.state != QStringLiteral("发送中") &&
            record.state != QStringLiteral("等待 ACK")) {
            continue;
        }
        record.state = ok ? QStringLiteral("成功") : QStringLiteral("失败");
        record.detail = std::move(detail);
        break;
    }
    emit clipboardRecordsChanged();
}

void AppController::onClipboardPasteApplied(quint32 id, quint8 kind, quint8 result) {
    ClipboardRecord record;
    record.time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    record.kind = kind == 2 ? QStringLiteral("图片") : QStringLiteral("文本");
    record.size = QStringLiteral("#%1").arg(id);
    record.state = result == 0 ? QStringLiteral("已粘贴") : QStringLiteral("失败");
    record.detail = result == 0 ? QStringLiteral("手机 → PC → Ctrl+V")
                                : QStringLiteral("result=%1").arg(result);
    clipboard_records_.prepend(record);
    if (clipboard_records_.size() > 50) clipboard_records_.resize(50);
    emit clipboardRecordsChanged();
    requestClipboardSnapshot();
}

bool AppController::saveSettings() {
    QString error;
    const bool ok =
        settings_.save(QDir(config_dir_).filePath(QStringLiteral("settings.json")), &error);
    if (!ok) qWarning().noquote() << "[settings]" << error;
    return ok;
}

void AppController::ensureLanIdentity() {
    bool changed = false;
    if (settings_.lan_pc_id.isEmpty()) {
        std::array<std::uint8_t, 16> bytes{};
        if (!st::platform::secure_random(std::span<std::uint8_t>(bytes))) {
            for (auto& byte : bytes) {
                byte = static_cast<std::uint8_t>(QRandomGenerator::system()->generate() & 0xFF);
            }
        }
        settings_.lan_pc_id =
            QString::fromStdString(to_hex_lower(bytes.data(), bytes.size()));
        changed = true;
        qInfo().noquote() << "[lan] generated pcId" << settings_.lan_pc_id;
    }
    if (!parse_hex16(settings_.lan_pc_id.toStdString(), &lan_pc_id_)) {
        qWarning() << "[lan] invalid lanPcId; regenerating";
        std::array<std::uint8_t, 16> bytes{};
        if (!st::platform::secure_random(std::span<std::uint8_t>(bytes))) {
            for (auto& byte : bytes) {
                byte = static_cast<std::uint8_t>(QRandomGenerator::system()->generate() & 0xFF);
            }
        }
        settings_.lan_pc_id =
            QString::fromStdString(to_hex_lower(bytes.data(), bytes.size()));
        parse_hex16(settings_.lan_pc_id.toStdString(), &lan_pc_id_);
        changed = true;
    }
    if (settings_.lan_pair_code.isEmpty() ||
        !st::transport::LanPairingCode::is_valid(
            settings_.lan_pair_code.toStdString())) {
        settings_.lan_pair_code = QString::fromStdString(
            st::transport::LanPairingCode::generate());
        changed = true;
        qInfo() << "[lan] generated pairing code";
    }
    {
        std::lock_guard lock(lan_mutex_);
        lan_pair_code_ = settings_.lan_pair_code.toStdString();
    }
    if (changed) saveSettings();
}

void AppController::loadLanBook() {
    for (const auto& device : settings_.lan_paired_devices) {
        if (device.device_id.isEmpty() || device.token.size() != 32) continue;
        std::array<std::uint8_t, 32> token{};
        std::copy(device.token.begin(), device.token.end(), token.begin());
        lan_book_.add_or_update(device.device_id.toStdString(), device.name.toStdString(),
                                token, device.last_seen_at);
    }
    qInfo() << "[lan] paired devices loaded:" << lan_book_.count();
}

void AppController::persistLanBook() {
    QVector<st::domain::AgentPairedLanDevice> devices;
    for (const auto& entry : lan_book_.snapshot()) {
        st::domain::AgentPairedLanDevice device;
        device.device_id = QString::fromStdString(entry.device_id);
        device.name = QString::fromStdString(entry.name);
        device.token = QByteArray(reinterpret_cast<const char*>(entry.token.data()),
                                  static_cast<qsizetype>(entry.token.size()));
        device.paired_at = entry.paired_at;
        device.last_seen_at = entry.last_seen_at;
        devices.push_back(device);
    }
    settings_.lan_paired_devices = devices;
    saveSettings();
    emit lanDevicesChanged();
}

void AppController::initializeLanServices() {
    lan_server_ = std::make_unique<LanServer>();
    lan_discovery_ = std::make_unique<LanDiscoveryResponder>();
    lan_runner_ = nullptr;

    connect(lan_server_.get(), &LanServer::listeningChanged, this,
            [this](bool listening, quint16 port, const QString& error) {
                onLanServerListening(listening, port, error);
            });
    connect(lan_server_.get(), &LanServer::authenticated, this,
            [this](st::transport::TcpTransport* transport, QString device_id,
                   QString device_name, bool pairing, QByteArray token) {
                onLanAuthenticated(transport, std::move(device_id), std::move(device_name),
                                   pairing, std::move(token));
            });
    connect(lan_server_.get(), &LanServer::authRejected, this,
            [this](const QString& remote, int code, const QString& reason) {
                qWarning().noquote() << "[lan] auth rejected from" << remote
                                     << "code=" << code << reason;
                emit errorOccurred(
                    QStringLiteral("局域网认证失败（%1，code=%2）").arg(remote).arg(code));
            });
    connect(lan_server_.get(), &LanServer::transportClosed, this,
            [this](st::transport::TcpTransport* transport) {
                qInfo() << "[lan] transport closed:" << (transport != nullptr);
            });
    connect(lan_server_.get(), &LanServer::devicesChanged, this,
            [this]() { persistLanBook(); });
}

void AppController::startLanServices() {
    if (lan_server_ == nullptr) return;
    if (settings_.connection_mode == QStringLiteral("bt") ||
        !settings_.lan_server_enabled || shutdown_) {
        stopLanServices();
        return;
    }
    if (lan_services_started_) {
        refreshLanInfo();
        return;
    }

    LanServerConfig config;
    config.port = static_cast<std::uint16_t>(settings_.lan_port);
    config.pc_id = lan_pc_id_;
    config.pc_name = advertisedPcName();
    config.pairing_code = [this]() { return serverPairCode(); };
    config.devices = &lan_book_;
    config.active_device_id = [this]() { return serverActiveLanDevice(); };
    lan_server_->configure(config);
    lan_services_started_ = true;
    lan_server_->startServer();
    qInfo().noquote() << "[lan] server starting on port" << settings_.lan_port;
}

void AppController::stopLanServices() {
    if (lan_discovery_ != nullptr) lan_discovery_->stop();
    const bool had_lan_session = lan_runner_ != nullptr;
    if (lan_runner_ != nullptr) {
        auto old = std::move(lan_runner_);
        old->stop();
        old->deleteLater();
    }
    {
        std::lock_guard lock(lan_mutex_);
        lan_active_device_.clear();
    }
    lan_active_name_.clear();
    if (had_lan_session) {
        active_transport_.clear();
        emit transportChanged(QString());
        emit linkEnded(QStringLiteral("local stop"));
    }
    if (lan_server_ != nullptr) lan_server_->stopServer();
    lan_services_started_ = false;
}

void AppController::refreshLanInfo() {
    if (runner_ == nullptr) return;
    const bool listening = lan_server_ != nullptr && lan_server_->isListening();
    st::protocol::LanInfo info;
    if (listening) info.flags |= st::protocol::lan::FlagListening;
    if (!settings_.lan_pair_code.isEmpty()) {
        info.flags |= st::protocol::lan::FlagPairingEnabled;
    }
    info.port = listening ? lan_server_->port() : 0;
    info.pc_id = settings_.lan_pc_id.toStdString();
    if (listening) {
        lan_addresses_ = st::transport::lan_ipv4_addresses();
        for (const auto& address : lan_addresses_) {
            info.addresses.push_back(address.toStdString());
        }
    } else {
        lan_addresses_.clear();
    }
    const auto name_bytes = st::transport::clamp_lan_name(advertisedPcName().toStdString());
    info.name.assign(reinterpret_cast<const char*>(name_bytes.data()), name_bytes.size());
    runner_->updateLanInfo(info);
}

void AppController::onLanServerListening(bool listening, quint16 port,
                                        const QString& error) {
    lan_last_error_ = error;
    if (listening) {
        qInfo().noquote() << "[lan] listening on 0.0.0.0:" << port;
        if (settings_.lan_discovery_enabled &&
            settings_.connection_mode != QStringLiteral("bt")) {
            LanDiscoveryConfig config;
            config.bind_port = 47820;
            config.pc_name = advertisedPcName();
            config.pc_id_hex = [this]() { return settings_.lan_pc_id.toStdString(); };
            config.tcp_port = [this]() {
                return static_cast<std::uint16_t>(lan_server_ ? lan_server_->port() : 0);
            };
            config.listening = [this]() {
                return lan_server_ != nullptr && lan_server_->isListening();
            };
            config.pairing_enabled = [this]() { return !serverPairCode().empty(); };
            config.client_known = [this](const std::string& device_id) {
                return lan_book_.find(device_id).has_value();
            };
            QString discovery_error;
            if (!lan_discovery_->isRunning() &&
                !lan_discovery_->start(config, &discovery_error)) {
                qWarning().noquote() << "[lan] discovery bind failed:" << discovery_error;
            }
        }
    } else {
        if (!error.isEmpty()) qWarning().noquote() << "[lan] listen failed:" << error;
        if (lan_discovery_ != nullptr) lan_discovery_->stop();
    }
    refreshLanInfo();
    emit lanStatusChanged();
}

void AppController::onLanAuthenticated(st::transport::TcpTransport* transport,
                                       QString device_id, QString device_name,
                                       bool pairing, QByteArray issued_token) {
    if (shutdown_ || transport == nullptr) return;
    qInfo().noquote() << "[lan] authenticated device:" << device_name << device_id
                      << (pairing ? "(pairing)" : "(token)")
                      << (issued_token.isEmpty() ? "" : "(token issued)");

    auto previous = std::move(lan_runner_);
    if (previous != nullptr) {
        previous->stop();
        previous->deleteLater();
    }
    {
        std::lock_guard lock(lan_mutex_);
        lan_active_device_ = device_id.toStdString();
    }
    lan_active_name_ = device_name;

    if (settings_.connection_mode == QStringLiteral("auto") && link_desired_ &&
        runner_ != nullptr && runner_->state() != LinkState::Stopped &&
        runner_->state() != LinkState::Idle) {
        bt_paused_for_lan_ = true;
        runner_->stopForTransportSwitch();
        qInfo() << "[host] LAN preempted Bluetooth; BT paused";
    }

    auto runner = std::make_unique<LanSessionRunner>(
        *core_, *injection_, hotkeys_, clipboard_.get(), gamepad_.get(), taskbar_.get(),
        audio_.get(), mic_.get(), folder_host_,
        [this](st::transport::TcpTransport* transport) {
            if (lan_server_ != nullptr) lan_server_->disposeTransport(transport);
},
        message_repository_.get(), makeTileHost());
    runner->setClipboardSettings(settings_.clipboard_text_enabled,
                                 settings_.clipboard_push_on_connect,
                                 settings_.clipboard_image_enabled,
                                 settings_.clipboard_image_max_kb);
    runner->setFileSaveDirectory(settings_.file_save_directory);
    LanSessionRunner* raw = runner.get();
    connect(raw, &LanSessionRunner::fileTransferProgress, this,
            [this](QString direction, QString name, qint64 done, qint64 total, int state,
                   QString error) {
                onFileProgress(std::move(direction), std::move(name), done, total, state,
                               std::move(error));
            });
    connect(raw, &LanSessionRunner::clipboardPushStarted, this,
            [this](QString kind, int bytes) {
                onClipboardPushStarted(std::move(kind), bytes);
            });
    connect(raw, &LanSessionRunner::clipboardPushFinished, this,
            [this](bool ok, QString detail) {
                onClipboardPushFinished(ok, std::move(detail));
            });
    connect(raw, &LanSessionRunner::clipboardPasteApplied, this,
            [this](quint32 id, quint8 kind, quint8 result) {
                onClipboardPasteApplied(id, kind, result);
            });
    connect(raw, &LanSessionRunner::chatChanged, this, &AppController::chatChanged,
            Qt::QueuedConnection);
    connect(raw, &LanSessionRunner::chatChanged, chat_controller_.get(),
            &ChatController::onPeerActivity, Qt::QueuedConnection);
    connect(raw, &LanSessionRunner::connected, this,
            [this, raw](const QString& peer, std::uint16_t version, std::uint32_t caps) {
                if (lan_runner_.get() != raw) return;
                active_transport_ = QStringLiteral("lan");
                state_text_ = QStringLiteral("已连接 %1（局域网）").arg(peer);
                emit stateChanged(state_text_);
                emit connected(peer, version, caps);
                emit transportChanged(active_transport_);
                emit lanStatusChanged();
            });
    connect(raw, &LanSessionRunner::closed, this, [this, raw](const QString& reason) {
        onLanSessionClosed(raw, reason);
    });
    lan_runner_ = std::move(runner);

    state_text_ = QStringLiteral("局域网已连接：%1（握手中…）").arg(device_name);
    emit stateChanged(state_text_);
    emit transportChanged(QStringLiteral("lan"));
    emit lanStatusChanged();

    if (!lan_runner_->start(transport, device_id, device_name, settings_.move_scale)) {
        qWarning() << "[lan] session runner failed to start (auth-only or link closed)";
        if (lan_runner_ != nullptr) {
            auto failed = std::move(lan_runner_);
            failed->deleteLater();
        }
        {
            std::lock_guard lock(lan_mutex_);
            lan_active_device_.clear();
        }
        active_transport_.clear();
        emit transportChanged(QString());
        // Android's pairing flow authenticates and immediately closes the socket
        // without a session; that is success, not an error.
        if (!issued_token.isEmpty()) {
            state_text_ = QStringLiteral("已配对 %1，等待手机连接…").arg(device_name);
            emit stateChanged(state_text_);
        } else {
            state_text_ = QStringLiteral("局域网连接失败");
            emit stateChanged(state_text_);
            emit errorOccurred(state_text_);
        }
        if (bt_paused_for_lan_) {
            bt_paused_for_lan_ = false;
            if (link_desired_ && runner_ != nullptr) runner_->start();
        }
        emit lanStatusChanged();
    }
}

void AppController::onLanSessionClosed(LanSessionRunner* runner, const QString& reason) {
    if (lan_runner_.get() != runner) return;
    auto finished = lan_runner_.release();
    finished->deleteLater();
    {
        std::lock_guard lock(lan_mutex_);
        lan_active_device_.clear();
    }
    lan_active_name_.clear();
    active_transport_.clear();
    emit transportChanged(QString());
    emit linkEnded(reason);

    if (!shutdown_ && bt_paused_for_lan_ &&
        settings_.connection_mode == QStringLiteral("auto") && link_desired_) {
        bt_paused_for_lan_ = false;
        state_text_ = QStringLiteral("局域网断开，正在恢复蓝牙…");
        emit stateChanged(state_text_);
        if (runner_ != nullptr) runner_->start();
    } else if (settings_.connection_mode == QStringLiteral("lan") && link_desired_) {
        state_text_ = QStringLiteral("仅局域网模式，监听中…");
        emit stateChanged(state_text_);
    } else {
        state_text_ = QStringLiteral("已断开");
        emit stateChanged(state_text_);
    }
    emit lanStatusChanged();
}

bool AppController::lanListening() const {
    return lan_server_ != nullptr && lan_server_->isListening();
}

quint16 AppController::lanPort() const {
    return lan_server_ != nullptr ? static_cast<quint16>(lan_server_->port()) : 0;
}

bool AppController::lanDiscoveryRunning() const {
    return lan_discovery_ != nullptr && lan_discovery_->isRunning();
}

QString AppController::lanLastError() const { return lan_last_error_; }

QString AppController::lanPcId() const { return settings_.lan_pc_id; }

QString AppController::lanPairCode() const { return settings_.lan_pair_code; }

QStringList AppController::lanAddresses() const {
    return st::transport::lan_ipv4_addresses();
}

bool AppController::setLanServerEnabled(bool enabled) {
    if (settings_.lan_server_enabled == enabled) return true;
    settings_.lan_server_enabled = enabled;
    saveSettings();
    applyLanRuntimeSettings();
    return true;
}

bool AppController::setLanDiscoveryEnabled(bool enabled) {
    if (settings_.lan_discovery_enabled == enabled) return true;
    settings_.lan_discovery_enabled = enabled;
    saveSettings();
    if (!enabled && lan_discovery_ != nullptr) lan_discovery_->stop();
    if (enabled && lanListening() && lan_discovery_ != nullptr &&
        !lan_discovery_->isRunning()) {
        onLanServerListening(true, lanPort(), QString());
    }
    emit lanStatusChanged();
    return true;
}

bool AppController::setLanPort(int port) {
    if (port < 1 || port > 65535) return false;
    if (settings_.lan_port == port) return true;
    settings_.lan_port = port;
    saveSettings();
    applyLanRuntimeSettings();
    return true;
}

bool AppController::setConnectionMode(const QString& mode) {
    if (mode != QStringLiteral("auto") && mode != QStringLiteral("bt") &&
        mode != QStringLiteral("lan")) {
        return false;
    }
    if (settings_.connection_mode == mode) return true;
    settings_.connection_mode = mode;
    saveSettings();
    emit lanStatusChanged();
    return true;
}

bool AppController::setLanPairCode(const QString& code, QString* error) {
    const QString trimmed = code.trimmed();
    if (!trimmed.isEmpty() &&
        !st::transport::LanPairingCode::is_valid(trimmed.toStdString())) {
        if (error != nullptr) {
            *error = QStringLiteral("配对码需为 6–32 位字母或数字");
        }
        return false;
    }
    settings_.lan_pair_code = trimmed;
    {
        std::lock_guard lock(lan_mutex_);
        lan_pair_code_ = trimmed.toStdString();
    }
    saveSettings();
    refreshLanInfo();
    emit lanStatusChanged();
    return true;
}

QString AppController::regenerateLanPairCode() {
    const QString code = QString::fromStdString(st::transport::LanPairingCode::generate());
    setLanPairCode(code);
    return code;
}

bool AppController::removeLanPairedDevice(const QString& device_id) {
    if (!lan_book_.remove(device_id.toStdString())) return false;
    const std::string active = serverActiveLanDevice();
    if (active == device_id.toStdString() && lan_runner_ != nullptr) {
        lan_runner_->stop();
    }
    persistLanBook();
    return true;
}

bool AppController::clearLanPairedDevices() {
    if (lan_book_.count() == 0) return true;
    lan_book_.clear();
    if (lan_runner_ != nullptr) lan_runner_->stop();
    persistLanBook();
    return true;
}

void AppController::applyLanRuntimeSettings() {
    if (!lan_services_started_) {
        if (link_desired_ && settings_.connection_mode != QStringLiteral("bt")) {
            startLanServices();
        }
        refreshLanInfo();
        emit lanStatusChanged();
        return;
    }
    stopLanServices();
    if (bt_paused_for_lan_ && settings_.connection_mode == QStringLiteral("auto") &&
        link_desired_ && runner_ != nullptr) {
        bt_paused_for_lan_ = false;
        runner_->start();
    }
    if (link_desired_ && settings_.connection_mode != QStringLiteral("bt") &&
        settings_.lan_server_enabled) {
        startLanServices();
    }
    refreshLanInfo();
    emit lanStatusChanged();
}

std::string AppController::serverPairCode() const {
    std::lock_guard lock(lan_mutex_);
    return lan_pair_code_;
}

std::string AppController::serverActiveLanDevice() const {
    std::lock_guard lock(lan_mutex_);
    return lan_active_device_;
}

QString AppController::advertisedPcName() const {
    QString name = QSysInfo::machineHostName();
    if (name.trimmed().isEmpty()) name = QStringLiteral("SimpleTouch.PC");
    return name.trimmed();
}

void AppController::shutdown() {
    if (shutdown_) return;
    shutdown_ = true;
    link_desired_ = false;
    if (screen_time_ != nullptr) screen_time_->stop();
    if (lan_runner_ != nullptr) lan_runner_->stop();
    stopLanServices();
    if (runner_ != nullptr) runner_->stop();
    if (mic_ != nullptr) mic_->stop();
    if (audio_ != nullptr) audio_->stop();
    if (taskbar_ != nullptr) taskbar_->stop();
    if (core_ != nullptr) core_->stop();
    if (injection_ != nullptr) injection_->stop();
    if (clipboard_ != nullptr) clipboard_->stop();
    if (tile_icons_ != nullptr) tile_icons_->stop();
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