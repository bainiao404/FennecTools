#include "fennec/domain/session.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QPointer>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <type_traits>
#include <variant>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

constexpr std::uint32_t kDefaultCaps =
    fennec::protocol::caps::TextInject | fennec::protocol::caps::Clipboard |
    fennec::protocol::caps::Macros | fennec::protocol::caps::Consumer |
    fennec::protocol::caps::CustomKeys | fennec::protocol::caps::Attachment |
    fennec::protocol::caps::Taskbar | fennec::protocol::caps::ClipboardImage |
    fennec::protocol::caps::ClipboardPaste | fennec::protocol::caps::Folder |
    fennec::protocol::caps::Lan | fennec::protocol::caps::Chat |
    fennec::protocol::caps::FolderSync | fennec::protocol::caps::Tiles |
    fennec::protocol::caps::ClipboardTables;

constexpr std::chrono::milliseconds kHandshakeTimeout{5000};
constexpr std::chrono::milliseconds kControlRetryDelay{20};

}  // namespace

Session::Session(CoreExecutor& core, IMessageSender& sender,
                 InjectWorker& injector, const HotkeyMap* hotkeys, IClipboardPort* clipboard,
                 const IGamepad* gamepad, ITaskbarPort* taskbar, IAudioStreamPort* audio,
                 IMicStreamPort* mic, FolderHost folder_host,
                 MessageRepository* message_repository, TileHost tile_host, QObject* parent)
    : QObject(parent),
      core_(core),
      sender_(sender) {
    static_cast<void>(clipboard);
    input_session_ = std::make_unique<InputSession>(injector, hotkeys, gamepad);
    audio_session_ = std::make_unique<AudioSession>(
        core_, sender_, audio, mic,
        [this](const fennec::protocol::Message& message) { sendControl(message); },
        [this]() { return attachments_ != nullptr && attachments_->isBusy(); });
    taskbar_session_ = std::make_unique<TaskbarSession>(
        core_, sender_, taskbar,
        [this](const fennec::protocol::Message& message) { sendControl(message); });
    if (message_repository != nullptr) {
        messages_ = std::make_unique<MessageService>(*message_repository);
        chat_ = std::make_unique<ChatSessionBridge>(*message_repository, *messages_);
    }
    attachments_ = std::make_unique<AttachmentTransferService>(
        core_,
        [this](const fennec::protocol::Message& message) { sendControl(message); },
        [this](const fennec::protocol::Message& message, std::function<void(bool)> completion) {
            return sendFileData(message, std::move(completion));
        },
        [this]() -> QString {
            if (!file_save_dir_.isEmpty()) return file_save_dir_;
            QString base =
                QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if (base.isEmpty()) base = QDir::homePath();
            return QDir(base).filePath(QStringLiteral("FennecTools"));
        },
        [this](const AttachmentOffer& offer) -> std::uint8_t {
            if (offer.purpose != fennec::protocol::attachment::purpose::Chat ||
                offer.message_id == 0) {
                return fennec::protocol::attachment::accept_result::Accepted;
            }
            if (chat_ == nullptr) return fennec::protocol::attachment::accept_result::Declined;
            return chat_->acceptOffer(offer);
        },
        [this](const AttachmentEvent& event) { handleAttachmentEvent(event); });
    FolderSyncHost sync_host;
    if (folder_host.roots) sync_host.roots = folder_host.roots;
    if (folder_host.allow_sync_executable) {
        sync_host.allow_sync_executable = folder_host.allow_sync_executable;
    }
    if (folder_host.suppress_watcher) sync_host.suppress_watcher = folder_host.suppress_watcher;
    folder_sync_ = std::make_unique<FolderSyncSession>(
        core_,
        [this](const fennec::protocol::Message& message) { sendControl(message); },
        [this](const fennec::protocol::Message& message, std::function<void(bool)> completion) {
            return sendFileData(message, std::move(completion));
        },
        std::move(sync_host));
    folder_session_ = std::make_unique<FolderSession>(
        core_,
        [this](const fennec::protocol::Message& message) { sendControl(message); },
        [this](const fennec::protocol::Message& message, std::function<void(bool)> completion) {
            return sendFileData(message, std::move(completion));
        },
        std::move(folder_host),
        [this](const QString& path) {
            if (attachments_ == nullptr) return false;
            AttachmentRequest request;
            request.path = path;
            request.purpose = fennec::protocol::attachment::purpose::FolderDownload;
            return attachments_->enqueue(request);
        });
    if (tile_host.valid()) {
        tile_session_ = std::make_unique<TileSession>(
            core_,
            [this](const fennec::protocol::Message& message) { sendControl(message); },
            [this](const fennec::protocol::Message& message) {
                return sender_.send(message, fennec::domain::SendLane::Interactive) ==
                       fennec::domain::SendStatus::Queued;
            },
            std::move(tile_host));
    }
    installFrameHandlers();
}

Session::~Session() = default;

void Session::setMoveScale(double scale) {
    if (input_session_ != nullptr) input_session_->setMoveScale(scale);
}

double Session::moveScale() const noexcept {
    return input_session_ != nullptr ? input_session_->moveScale() : 1.0;
}

void Session::setPeerIdentity(const QString& peer_key, const QString& peer_name) {
    peer_key_ = peer_key.trimmed();
    peer_name_ = peer_name.trimmed();
    if (chat_ != nullptr) chat_->setPeer(peer_key_, peer_name_);
}

bool Session::sendFile(const QString& path) {
    if (closed_ || !handshake_done_ || attachments_ == nullptr ||
        attachments_->isBusy() || attachments_->queueSize() > 0) {
        return false;
    }
    AttachmentRequest request;
    request.path = path;
    // Generic PC→phone files are not chat messages: using CHAT with messageId=0 makes
    // stricter peers (Android 0.42+) decline the offer and would pollute the chat DB.
    // The protocol has no standalone-file purpose, so FOLDER_DOWNLOAD is the right
    // auto-accepted bucket; both purposes save to the system Downloads folder.
    request.purpose = fennec::protocol::attachment::purpose::FolderDownload;
    return attachments_->enqueue(request);
}

bool Session::sendChatAttachment(const QString& path, const QString& caption,
                                 QString* error) {
    if (closed_ || !handshake_done_ || chat_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未连接或消息功能不可用");
        return false;
    }
    const auto request = chat_->prepareOutgoingFile(path, caption, error);
    if (!request.has_value()) return false;
    if (!attachments_->enqueue(*request)) {
        chat_->markFileFailed(request->message_id, QStringLiteral("附件队列已满"));
        if (error != nullptr) *error = QStringLiteral("附件队列已满（最多 8 个）");
        return false;
    }
    emit chatChanged(peer_key_);
    return true;
}

bool Session::sendChatText(const QString& text, QString* error) {
    if (closed_ || !handshake_done_ || chat_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未连接或消息功能不可用");
        return false;
    }
    const auto outgoing = chat_->createText(text, error);
    if (!outgoing.has_value()) return false;
    for (const auto& frame : outgoing->frames) sendControl(frame);
    chat_->markTextSent(outgoing->id, true);
    emit chatChanged(peer_key_);
    return true;
}

void Session::cancelFileTransfer() {
    if (!closed_ && attachments_ != nullptr) attachments_->cancelActive();
}

void Session::handleAttachmentEvent(const AttachmentEvent& event) {
    const bool chat_event =
        event.purpose == fennec::protocol::attachment::purpose::Chat &&
        event.message_id != 0 && chat_ != nullptr;
    if (chat_event) {
        const auto update = chat_->onAttachmentEvent(event);
        if (update.ack.has_value()) {
            fennec::protocol::MsgDelivered delivered;
            delivered.ids.push_back(*update.ack);
            sendControl(delivered);
        }
        qInfo().noquote() << "[chat] attachment" << event.file_name << event.bytes_done
                          << "/" << event.total_bytes << "state="
                          << static_cast<int>(event.state) << event.error;
        if (event.total_bytes > 0) {
            emit chatAttachmentProgress(peer_key_, event.message_id, event.bytes_done,
                                        event.total_bytes);
        }
        if (update.changed || update.ack.has_value()) emit chatChanged(peer_key_);
    } else {
        emit fileTransferProgress(
            event.direction == AttachmentDirection::Send ? QStringLiteral("发送")
                                                         : QStringLiteral("接收"),
            event.file_name, event.bytes_done, event.total_bytes,
            static_cast<int>(event.state), event.error);
        qInfo().noquote() << "[attach]"
                          << (event.direction == AttachmentDirection::Send ? "SEND" : "RECV")
                          << event.file_name << event.bytes_done << "/" << event.total_bytes
                          << "state=" << static_cast<int>(event.state) << event.error;
    }
    if (event.state == AttachmentState::Completed ||
        event.state == AttachmentState::Failed ||
        event.state == AttachmentState::Cancelled ||
        event.state == AttachmentState::Sending ||
        event.state == AttachmentState::WaitAccept ||
        event.state == AttachmentState::Receiving ||
        event.state == AttachmentState::Queued) {
        // Observe on the next core turn: enqueue emits Queued before the engine marks
        // itself busy, and terminal events are emitted before send_/receive_ are cleared.
        core_.post([this]() {
            if (audio_session_ != nullptr) audio_session_->updateSuspend();
        });
    }
}

void Session::setFileSaveDirectory(const QString& directory) {
    file_save_dir_ = directory.trimmed();
}

void Session::setClipboardSettings(bool text_enabled, bool push_on_connect,
                                   bool image_enabled, int image_max_kb) {
    // Clipboard settings are enforced by the host-lifetime ClipboardController; this
    // per-link Session only carries protocol frames.
    Q_UNUSED(text_enabled);
    Q_UNUSED(push_on_connect);
    Q_UNUSED(image_enabled);
    Q_UNUSED(image_max_kb);
}

void Session::pushClipboardNow() {
    // v3 captures changes from the platform clipboard callbacks.
}

void Session::notifyFolderRootsChanged() {
    if (!closed_ && folder_session_ != nullptr) folder_session_->notifyRootsChanged();
    if (!closed_ && folder_sync_ != nullptr) folder_sync_->notifyRootsChanged();
}

void Session::notifyFolderRootsChanged(const QString& changed_path) {
    // Watcher events only concern the sync service; FOLDER_ROOTS is republished on
    // configuration changes via the parameterless overload.
    if (!closed_ && folder_sync_ != nullptr) folder_sync_->notifyRootsChanged(changed_path);
}

void Session::notifyTilesChanged() {
    if (!closed_ && tile_session_ != nullptr) tile_session_->notify_layout_changed();
}

void Session::start(const QString& local_name, std::uint32_t caps) {
    if (!closed_) return;
    closed_ = false;
    started_ = true;
    handshake_done_ = false;
    if (input_session_ != nullptr) input_session_->reset();
    peer_caps_ = 0;
    if (taskbar_session_ != nullptr) taskbar_session_->reset();
    if (folder_session_ != nullptr) folder_session_->setSessionActive(false);
    if (folder_sync_ != nullptr) folder_sync_->setSessionActive(false);
    if (tile_session_ != nullptr) tile_session_->reset();
    if (audio_session_ != nullptr) audio_session_->reset();

    auto effective_caps = caps == 0 ? kDefaultCaps : caps;
    if (audio_session_ != nullptr && audio_session_->audioAvailable()) {
        effective_caps |= fennec::protocol::caps::Audio;
    }
    if (audio_session_ != nullptr && audio_session_->micAvailable()) {
        effective_caps |= fennec::protocol::caps::Mic;
    }
    if (input_session_ != nullptr && input_session_->gamepadAvailable()) {
        effective_caps |= fennec::protocol::caps::Gamepad | fennec::protocol::caps::GamepadBtn |
                          fennec::protocol::caps::GamepadAxis;
    }
    sendControl(fennec::protocol::Hello{fennec::protocol::kProtocolVersion, effective_caps,
                                    local_name.toStdString()});
    qInfo().noquote() << "[session] HELLO sent:" << local_name << "caps=0x"
                      << QString::number(effective_caps, 16);

    if (handshake_timer_ != 0) core_.cancel(handshake_timer_);
    handshake_timer_ = core_.postAfter(kHandshakeTimeout, [this]() {
        handshake_timer_ = 0;
        if (closed_ || handshake_done_) return;
        qWarning() << "[session] handshake timeout (5s without peer HELLO)";
        finish(QStringLiteral("handshake timeout"));
    });
    last_inbound_ = std::chrono::steady_clock::now();
    armHeartbeat();
}

void Session::stop(std::uint8_t bye_reason) {
    if (closed_) return;
    sendControl(fennec::protocol::Bye{bye_reason});
    finish(bye_reason == fennec::protocol::bye_reason::TransportSwitch
               ? QStringLiteral("transport switch")
               : QStringLiteral("local stop"));
}

void Session::setHeartbeat(bool enabled, std::chrono::milliseconds interval,
                           std::chrono::milliseconds timeout) {
    heartbeat_enabled_ = enabled;
    heartbeat_interval_ = interval;
    heartbeat_timeout_ = timeout;
}

void Session::armHeartbeat() {
    if (!heartbeat_enabled_ || closed_) return;
    if (heartbeat_timer_ != 0) core_.cancel(heartbeat_timer_);
    heartbeat_timer_ = core_.postAfter(heartbeat_interval_, [this]() {
        heartbeat_timer_ = 0;
        if (closed_ || !heartbeat_enabled_) return;
        const auto now = std::chrono::steady_clock::now();
        if (now - last_inbound_ > heartbeat_timeout_) {
            qWarning() << "[session] LAN heartbeat timeout";
            finish(QStringLiteral("heartbeat timeout"));
            return;
        }
        sendControl(fennec::protocol::Ping{
            QDateTime::currentMSecsSinceEpoch()});
        armHeartbeat();
    });
}

void Session::handleDisconnected(const QString& reason) {
    finish(QStringLiteral("disconnected: %1").arg(reason));
}

void Session::updateLanInfo(std::optional<fennec::protocol::LanInfo> info) {
    lan_info_ = std::move(info);
    if (closed_ || !handshake_done_) return;
    if ((peer_caps_ & fennec::protocol::caps::Lan) == 0) return;
    sendLanInfo();
}

void Session::sendLanInfo() {
    if (!lan_info_.has_value()) return;
    if (!handshake_done_ || closed_) return;
    if (sender_.send(*lan_info_, fennec::domain::SendLane::Control) !=
        fennec::domain::SendStatus::Queued) {
        qWarning() << "[session] LAN_INFO enqueue failed";
        return;
    }
    qInfo() << "[session] LAN_INFO sent flags=" << lan_info_->flags
            << "port=" << lan_info_->port << "addresses=" << lan_info_->addresses.size();
}

void Session::handleFrame(fennec::protocol::ParsedFrame frame) {
    if (closed_) return;
    last_inbound_ = std::chrono::steady_clock::now();
    auto& message = frame.message;
    frame_router_.dispatch(message);
}

void Session::installFrameHandlers() {
    registerSystemHandlers();
    registerInputHandlers();
    registerChatHandlers();
    registerFolderHandlers();
    registerAudioHandlers();
    registerClipboardHandlers();
    registerTaskbarTileHandlers();

}
void Session::finish(const QString& reason) {
    if (closed_) return;
    closed_ = true;
    if (audio_session_ != nullptr) audio_session_->close();
    if (attachments_ != nullptr) attachments_->abort(reason);
    if (chat_ != nullptr) chat_->reset();
    if (handshake_timer_ != 0) {
        core_.cancel(handshake_timer_);
        handshake_timer_ = 0;
    }
    if (heartbeat_timer_ != 0) {
        core_.cancel(heartbeat_timer_);
        heartbeat_timer_ = 0;
    }
    if (clipboard_table_link_ != nullptr) clipboard_table_link_->clipboardTableDetached();
    peer_caps_ = 0;
    if (taskbar_session_ != nullptr) taskbar_session_->close();
    if (folder_session_ != nullptr) folder_session_->setSessionActive(false);
    if (folder_sync_ != nullptr) folder_sync_->setSessionActive(false);
    if (tile_session_ != nullptr) tile_session_->reset();
    if (input_session_ != nullptr) input_session_->releaseAll();
    qInfo().noquote() << "[session] closed:" << reason;
    emit closed(reason);
}


bool Session::sendFileData(const fennec::protocol::Message& message,
                           std::function<void(bool)> completion) {
    const auto status = sender_.send(
        message, fennec::domain::SendLane::Interactive,
        [this, completion = std::move(completion)](fennec::domain::WriteStatus written) {
            core_.post([completion = std::move(completion), written]() {
                if (completion) {
                    completion(written == fennec::domain::WriteStatus::Ok);
                }
            });
        });
    return status == fennec::domain::SendStatus::Queued;
}

void Session::sendControl(const fennec::protocol::Message& message, int attempt) {
    const auto status = sender_.send(message, fennec::domain::SendLane::Control);
    if (status == fennec::domain::SendStatus::Queued) return;
    if (status == fennec::domain::SendStatus::Backpressured && !closed_ && attempt < 5) {
        core_.postAfter(kControlRetryDelay, [this, message, attempt]() {
            if (!closed_) sendControl(message, attempt + 1);
        });
        return;
    }
    qWarning() << "[session] control send failed:" << static_cast<int>(status);
}

}  // namespace fennec::domain