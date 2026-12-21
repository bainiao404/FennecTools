#include "fennec/host/connection/connection_controller.h"

#include <QDebug>
#include <QDir>
#include <QRandomGenerator>
#include <QSysInfo>

#include <algorithm>
#include <span>
#include <utility>

#include "fennec/host/connection/lan_auth.h"
#include "fennec/host/connection/lan_discovery_responder.h"
#include "fennec/host/connection/lan_server.h"
#include "fennec/host/connection/lan_session_runner.h"
#include "fennec/platform/lan_crypto.h"
#include "fennec/protocol/constants.h"
#include "fennec/transport/lan/lan_addresses.h"
#include "fennec/transport/lan/lan_discovery_codec.h"
#include "fennec/transport/lan/lan_pairing_code.h"
#include "fennec/transport/lan/tcp_transport.h"

namespace fennec::host {

ConnectionController::ConnectionController(ConnectionControllerDeps deps, QObject* parent)
    : QObject(parent), settings_(deps.settings), deps_(std::move(deps)) {
    ensureLanIdentity();
    loadLanBook();

    if (deps_.make_link_runner) runner_ = deps_.make_link_runner();
    if (runner_ != nullptr) {
        runner_->setClipboardSettings(settings_.clipboard_text_enabled,
                                      settings_.clipboard_push_on_connect,
                                      settings_.clipboard_image_enabled,
                                      settings_.clipboard_image_max_kb);
        runner_->setFileSaveDirectory(settings_.file_save_directory);
        connect(runner_.get(), &LinkRunner::stateChanged, this, [this](const QString& status) {
            state_text_ = status;
            emit stateChanged(status);
        });
        connect(runner_.get(), &LinkRunner::connected, this,
                [this](const QString& peer, std::uint16_t version, std::uint32_t caps) {
                    setActiveTransport(QStringLiteral("bt"));
                    emit connected(peer, version, caps);
                });
        connect(runner_.get(), &LinkRunner::linkEnded, this, [this](const QString& reason) {
            if (active_transport_ == QStringLiteral("bt")) setActiveTransport(QString());
            emit linkEnded(reason);
        });
        connect(runner_.get(), &LinkRunner::errorOccurred, this,
                [this](const QString& message) { emit errorOccurred(message); });
        connect(runner_.get(), &LinkRunner::gaveUp, this,
                [this](const QString& reason) { emit gaveUp(reason); });
        connect(runner_.get(), &LinkRunner::fileTransferProgress, this,
                [this](QString direction, QString name, qint64 done, qint64 total,
                       int state, QString error) {
                    emit fileTransferProgress(std::move(direction), std::move(name), done,
                                              total, state, std::move(error));
                });
        connect(runner_.get(), &LinkRunner::chatAttachmentProgress, this,
                &ConnectionController::chatAttachmentProgress, Qt::QueuedConnection);
        connect(runner_.get(), &LinkRunner::clipboardPushStarted, this,
                &ConnectionController::clipboardPushStarted);
        connect(runner_.get(), &LinkRunner::clipboardPushFinished, this,
                &ConnectionController::clipboardPushFinished);
        connect(runner_.get(), &LinkRunner::clipboardPasteApplied, this,
                &ConnectionController::clipboardPasteApplied);
        connect(runner_.get(), &LinkRunner::chatChanged, this,
                &ConnectionController::chatChanged);
        connect(runner_.get(), &LinkRunner::retryScheduled, this,
                &ConnectionController::retryScheduled);
        connect(runner_.get(), &LinkRunner::retryCleared, this,
                &ConnectionController::retryCleared);
    }
    initializeLanServices();
}

ConnectionController::~ConnectionController() { shutdown(); }

ConnectionTarget ConnectionController::target() const {
    return ConnectionTarget{settings_.device_name, settings_.address,
                            settings_.reconnect_retries};
}

void ConnectionController::saveConnectionTarget(const QString& device, const QString& address,
                                                int reconnect_retries) {
    if (shutdown_) return;
    if (!device.trimmed().isEmpty()) settings_.device_name = device.trimmed();
    settings_.address = address.trimmed();
    settings_.reconnect_retries = std::clamp(reconnect_retries, 0, 1000);
    saveSettings();
}

void ConnectionController::startLink(const QString& device, const QString& address,
                                     int reconnect_retries) {
    if (shutdown_) return;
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
    if (runner_ == nullptr) return;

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

void ConnectionController::stopLink() {
    link_desired_ = false;
    if (lan_runner_ != nullptr) lan_runner_->stop();
    stopLanServices();
    if (runner_ != nullptr) runner_->stop();
    setActiveTransport(QString());
    state_text_ = QStringLiteral("已停止");
    emit stateChanged(state_text_);
    emit lanStatusChanged();
}

LinkState ConnectionController::linkState() const {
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

LinkStats ConnectionController::linkStats() const {
    return runner_ != nullptr ? runner_->stats() : LinkStats{};
}

bool ConnectionController::audioAvailable() const {
    return deps_.audio_available && deps_.audio_available();
}

bool ConnectionController::micAvailable() const {
    return deps_.mic_available && deps_.mic_available();
}

bool ConnectionController::gamepadAvailable() const {
    return deps_.gamepad_available && deps_.gamepad_available();
}

void ConnectionController::setMoveScale(double scale) {
    if (runner_ != nullptr) runner_->setMoveScale(scale);
}

void ConnectionController::pushClipboardNow() {
    if (lan_runner_ != nullptr && lan_runner_->isActive()) {
        lan_runner_->pushClipboardNow();
    } else if (runner_ != nullptr) {
        runner_->pushClipboardNow();
    }
}

void ConnectionController::setFileSaveDirectory(const QString& directory) {
    if (runner_ != nullptr) runner_->setFileSaveDirectory(directory);
    if (lan_runner_ != nullptr) lan_runner_->setFileSaveDirectory(directory);
}

void ConnectionController::sendFile(const QString& path) {
    if (lan_runner_ != nullptr && lan_runner_->isActive()) {
        lan_runner_->sendFile(path);
    } else if (runner_ != nullptr) {
        runner_->sendFile(path);
    }
}

void ConnectionController::cancelFileTransfer() {
    if (lan_runner_ != nullptr && lan_runner_->isActive()) {
        lan_runner_->cancelFileTransfer();
    } else if (runner_ != nullptr) {
        runner_->cancelFileTransfer();
    }
}

bool ConnectionController::sendChatText(const QString& peer_key, const QString& text,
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

bool ConnectionController::sendChatAttachment(const QString& peer_key, const QString& path,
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

void ConnectionController::applyClipboardSettings() {
    const auto apply = [this](auto* runner) {
        if (runner == nullptr) return;
        runner->setClipboardSettings(settings_.clipboard_text_enabled,
                                     settings_.clipboard_push_on_connect,
                                     settings_.clipboard_image_enabled,
                                     settings_.clipboard_image_max_kb);
    };
    apply(runner_.get());
    apply(lan_runner_.get());
}

void ConnectionController::notifyFolderRootsChanged() {
    notifyFolderRootsChanged(QString());
}

void ConnectionController::notifyFolderRootsChanged(const QString& changed_path) {
    if (runner_ != nullptr) runner_->notifyFolderRootsChanged(changed_path);
    if (lan_runner_ != nullptr) lan_runner_->notifyFolderRootsChanged(changed_path);
}

void ConnectionController::notifyTilesChanged() {
    if (runner_ != nullptr) runner_->notifyTilesChanged();
    if (lan_runner_ != nullptr) lan_runner_->notifyTilesChanged();
}

void ConnectionController::setActiveTransport(const QString& transport) {
    if (active_transport_ == transport) return;
    active_transport_ = transport;
    emit transportChanged(transport);
}

bool ConnectionController::saveSettings() {
    if (!deps_.save_settings) return false;
    return deps_.save_settings();
}

void ConnectionController::ensureLanIdentity() {
    bool changed = false;
    if (settings_.lan_pc_id.isEmpty()) {
        std::array<std::uint8_t, 16> bytes{};
        if (!fennec::platform::secure_random(std::span<std::uint8_t>(bytes))) {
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
        if (!fennec::platform::secure_random(std::span<std::uint8_t>(bytes))) {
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
        !fennec::transport::LanPairingCode::is_valid(settings_.lan_pair_code.toStdString())) {
        settings_.lan_pair_code = QString::fromStdString(
            fennec::transport::LanPairingCode::generate());
        changed = true;
        qInfo() << "[lan] generated pairing code";
    }
    {
        std::lock_guard lock(lan_mutex_);
        lan_pair_code_ = settings_.lan_pair_code.toStdString();
    }
    if (changed) saveSettings();
}

void ConnectionController::loadLanBook() {
    for (const auto& device : settings_.lan_paired_devices) {
        if (device.device_id.isEmpty() || device.token.size() != 32) continue;
        std::array<std::uint8_t, 32> token{};
        std::copy(device.token.begin(), device.token.end(), token.begin());
        lan_book_.add_or_update(device.device_id.toStdString(), device.name.toStdString(),
                                token, device.last_seen_at);
    }
    qInfo() << "[lan] paired devices loaded:" << lan_book_.count();
}

void ConnectionController::persistLanBook() {
    QVector<fennec::domain::AgentPairedLanDevice> devices;
    for (const auto& entry : lan_book_.snapshot()) {
        fennec::domain::AgentPairedLanDevice device;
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

void ConnectionController::initializeLanServices() {
    lan_server_ = std::make_unique<LanServer>();
    lan_discovery_ = std::make_unique<LanDiscoveryResponder>();
    lan_runner_ = nullptr;

    connect(lan_server_.get(), &LanServer::listeningChanged, this,
            [this](bool listening, quint16 port, const QString& error) {
                onLanServerListening(listening, port, error);
            });
    connect(lan_server_.get(), &LanServer::authenticated, this,
            [this](fennec::transport::TcpTransport* transport, QString device_id,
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
            [this](fennec::transport::TcpTransport* transport) {
                qInfo() << "[lan] transport closed:" << (transport != nullptr);
            });
    connect(lan_server_.get(), &LanServer::devicesChanged, this,
            [this]() { persistLanBook(); });
}

void ConnectionController::startLanServices() {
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

void ConnectionController::stopLanServices() {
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
        setActiveTransport(QString());
        emit linkEnded(QStringLiteral("local stop"));
    }
    if (lan_server_ != nullptr) lan_server_->stopServer();
    lan_services_started_ = false;
}

void ConnectionController::refreshLanInfo() {
    if (runner_ == nullptr) return;
    const bool listening = lan_server_ != nullptr && lan_server_->isListening();
    fennec::protocol::LanInfo info;
    if (listening) info.flags |= fennec::protocol::lan::FlagListening;
    if (!settings_.lan_pair_code.isEmpty()) {
        info.flags |= fennec::protocol::lan::FlagPairingEnabled;
    }
    info.port = listening ? lan_server_->port() : 0;
    info.pc_id = settings_.lan_pc_id.toStdString();
    if (listening) {
        lan_addresses_ = fennec::transport::lan_ipv4_addresses();
        for (const auto& address : lan_addresses_) {
            info.addresses.push_back(address.toStdString());
        }
    } else {
        lan_addresses_.clear();
    }
    const auto name_bytes = fennec::transport::clamp_lan_name(advertisedPcName().toStdString());
    info.name.assign(reinterpret_cast<const char*>(name_bytes.data()), name_bytes.size());
    runner_->updateLanInfo(info);
}

void ConnectionController::onLanServerListening(bool listening, quint16 port,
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

void ConnectionController::onLanAuthenticated(fennec::transport::TcpTransport* transport,
                                              QString device_id, QString device_name,
                                              bool pairing, QByteArray issued_token) {
    if (shutdown_ || transport == nullptr || !deps_.make_lan_runner) return;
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

    auto runner = deps_.make_lan_runner([this](fennec::transport::TcpTransport* transport) {
        if (lan_server_ != nullptr) lan_server_->disposeTransport(transport);
    });
    if (runner == nullptr) {
        qWarning() << "[lan] LAN runner factory returned null";
        return;
    }
    runner->setClipboardSettings(settings_.clipboard_text_enabled,
                                 settings_.clipboard_push_on_connect,
                                 settings_.clipboard_image_enabled,
                                 settings_.clipboard_image_max_kb);
    runner->setFileSaveDirectory(settings_.file_save_directory);
    LanSessionRunner* raw = runner.get();
    connect(raw, &LanSessionRunner::fileTransferProgress, this,
            [this](QString direction, QString name, qint64 done, qint64 total, int state,
                   QString error) {
                emit fileTransferProgress(std::move(direction), std::move(name), done,
                                          total, state, std::move(error));
            });
    connect(raw, &LanSessionRunner::chatAttachmentProgress, this,
            &ConnectionController::chatAttachmentProgress, Qt::QueuedConnection);
    connect(raw, &LanSessionRunner::clipboardPushStarted, this,
            &ConnectionController::clipboardPushStarted);
    connect(raw, &LanSessionRunner::clipboardPushFinished, this,
            &ConnectionController::clipboardPushFinished);
    connect(raw, &LanSessionRunner::clipboardPasteApplied, this,
            &ConnectionController::clipboardPasteApplied);
    connect(raw, &LanSessionRunner::chatChanged, this, &ConnectionController::chatChanged);
    connect(raw, &LanSessionRunner::connected, this,
            [this, raw](const QString& peer, std::uint16_t version, std::uint32_t caps) {
                if (lan_runner_.get() != raw) return;
                setActiveTransport(QStringLiteral("lan"));
                state_text_ = QStringLiteral("已连接 %1（局域网）").arg(peer);
                emit stateChanged(state_text_);
                emit connected(peer, version, caps);
                emit lanStatusChanged();
            });
    connect(raw, &LanSessionRunner::closed, this, [this, raw](const QString& reason) {
        onLanSessionClosed(raw, reason);
    });
    lan_runner_ = std::move(runner);

    state_text_ = QStringLiteral("局域网已连接：%1（握手中…）").arg(device_name);
    emit stateChanged(state_text_);
    setActiveTransport(QStringLiteral("lan"));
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
        setActiveTransport(QString());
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

void ConnectionController::onLanSessionClosed(LanSessionRunner* runner,
                                              const QString& reason) {
    if (lan_runner_.get() != runner) return;
    auto finished = lan_runner_.release();
    finished->deleteLater();
    {
        std::lock_guard lock(lan_mutex_);
        lan_active_device_.clear();
    }
    lan_active_name_.clear();
    setActiveTransport(QString());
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

bool ConnectionController::lanListening() const {
    return lan_server_ != nullptr && lan_server_->isListening();
}

quint16 ConnectionController::lanPort() const {
    return lan_server_ != nullptr ? static_cast<quint16>(lan_server_->port()) : 0;
}

bool ConnectionController::lanDiscoveryRunning() const {
    return lan_discovery_ != nullptr && lan_discovery_->isRunning();
}

QStringList ConnectionController::lanAddresses() const {
    return fennec::transport::lan_ipv4_addresses();
}

bool ConnectionController::setLanServerEnabled(bool enabled) {
    if (settings_.lan_server_enabled == enabled) return true;
    settings_.lan_server_enabled = enabled;
    saveSettings();
    applyLanRuntimeSettings();
    return true;
}

bool ConnectionController::setLanDiscoveryEnabled(bool enabled) {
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

bool ConnectionController::setLanPort(int port) {
    if (port < 1 || port > 65535) return false;
    if (settings_.lan_port == port) return true;
    settings_.lan_port = port;
    saveSettings();
    applyLanRuntimeSettings();
    return true;
}

bool ConnectionController::setConnectionMode(const QString& mode) {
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

bool ConnectionController::setLanPairCode(const QString& code, QString* error) {
    if (error != nullptr) error->clear();
    const QString trimmed = code.trimmed();
    if (!trimmed.isEmpty() &&
        !fennec::transport::LanPairingCode::is_valid(trimmed.toStdString())) {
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

QString ConnectionController::regenerateLanPairCode() {
    const QString code = QString::fromStdString(fennec::transport::LanPairingCode::generate());
    setLanPairCode(code);
    return code;
}

bool ConnectionController::removeLanPairedDevice(const QString& device_id) {
    if (!lan_book_.remove(device_id.toStdString())) return false;
    const std::string active = serverActiveLanDevice();
    if (active == device_id.toStdString() && lan_runner_ != nullptr) {
        lan_runner_->stop();
    }
    persistLanBook();
    return true;
}

bool ConnectionController::clearLanPairedDevices() {
    if (lan_book_.count() == 0) return true;
    lan_book_.clear();
    if (lan_runner_ != nullptr) lan_runner_->stop();
    persistLanBook();
    return true;
}

void ConnectionController::applyLanRuntimeSettings() {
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

std::string ConnectionController::serverPairCode() const {
    std::lock_guard lock(lan_mutex_);
    return lan_pair_code_;
}

std::string ConnectionController::serverActiveLanDevice() const {
    std::lock_guard lock(lan_mutex_);
    return lan_active_device_;
}

QString ConnectionController::advertisedPcName() const {
    QString name = QSysInfo::machineHostName();
    if (name.trimmed().isEmpty()) name = QStringLiteral("FennecTools.PC");
    return name.trimmed();
}

void ConnectionController::shutdown() {
    if (shutdown_) return;
    shutdown_ = true;
    link_desired_ = false;
    if (lan_runner_ != nullptr) lan_runner_->stop();
    stopLanServices();
    if (runner_ != nullptr) runner_->stop();
}

}  // namespace fennec::host