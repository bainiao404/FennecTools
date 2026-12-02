#include "st/domain/session.h"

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

#include "st/protocol/constants.h"

namespace st::domain {
namespace {

constexpr std::uint32_t kDefaultCaps =
    st::protocol::caps::TextInject | st::protocol::caps::Clipboard |
    st::protocol::caps::Macros | st::protocol::caps::Consumer |
    st::protocol::caps::CustomKeys | st::protocol::caps::Attachment |
    st::protocol::caps::Taskbar | st::protocol::caps::ClipboardImage |
    st::protocol::caps::ClipboardPaste | st::protocol::caps::Folder |
    st::protocol::caps::Lan | st::protocol::caps::Chat |
    st::protocol::caps::FolderSync | st::protocol::caps::Tiles;

constexpr std::chrono::milliseconds kHandshakeTimeout{5000};
constexpr std::chrono::milliseconds kControlRetryDelay{20};
constexpr std::chrono::milliseconds kFastRetryDelay{10};
constexpr int kGamepadTapHoldMs = 30;

int scale_delta(std::int16_t delta, double scale) {
    const auto scaled = static_cast<int>(std::lround(static_cast<double>(delta) * scale));
    return std::clamp(scaled, -32768, 32767);
}

}  // namespace

Session::Session(CoreExecutor& core, IMessageSender& sender,
                 InjectWorker& injector, const HotkeyMap* hotkeys, IClipboardPort* clipboard,
                 const IGamepad* gamepad, ITaskbarPort* taskbar, IAudioStreamPort* audio,
                 IMicStreamPort* mic, FolderHost folder_host,
                 MessageRepository* message_repository, TileHost tile_host, QObject* parent)
    : QObject(parent),
      core_(core),
      sender_(sender),
      injector_(injector),
      hotkeys_(hotkeys),
      gamepad_(gamepad),
      taskbar_(taskbar),
      audio_(audio),
      mic_(mic) {
    clipboard_session_ = std::make_unique<ClipboardSession>(
        core_, sender_, injector_, clipboard,
        [this](const st::protocol::Message& message) { sendControl(message); });
    clipboard_session_->on_push_started = [this](QString kind, int bytes) {
        emit clipboardPushStarted(std::move(kind), bytes);
    };
    clipboard_session_->on_push_finished = [this](bool ok, QString detail) {
        emit clipboardPushFinished(ok, std::move(detail));
    };
    clipboard_session_->on_paste_applied = [this](quint32 id, quint8 kind, quint8 result) {
        emit clipboardPasteApplied(id, kind, result);
    };
    clipboard_session_->on_image_busy_changed = [this](bool) { updateAudioSuspend(); };
    if (message_repository != nullptr) {
        messages_ = std::make_unique<MessageService>(*message_repository);
        chat_ = std::make_unique<ChatSessionBridge>(*message_repository, *messages_);
    }
    attachments_ = std::make_unique<AttachmentTransferService>(
        core_,
        [this](const st::protocol::Message& message) { sendControl(message); },
        [this](const st::protocol::Message& message, std::function<void(bool)> completion) {
            return sendFileData(message, std::move(completion));
        },
        [this]() -> QString {
            if (!file_save_dir_.isEmpty()) return file_save_dir_;
            QString base =
                QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if (base.isEmpty()) base = QDir::homePath();
            return QDir(base).filePath(QStringLiteral("SimpleTouch"));
        },
        [this](const AttachmentOffer& offer) -> std::uint8_t {
            if (offer.purpose != st::protocol::attachment::purpose::Chat ||
                offer.message_id == 0) {
                return st::protocol::attachment::accept_result::Accepted;
            }
            if (chat_ == nullptr) return st::protocol::attachment::accept_result::Declined;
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
        [this](const st::protocol::Message& message) { sendControl(message); },
        [this](const st::protocol::Message& message, std::function<void(bool)> completion) {
            return sendFileData(message, std::move(completion));
        },
        std::move(sync_host));
    folder_session_ = std::make_unique<FolderSession>(
        core_,
        [this](const st::protocol::Message& message) { sendControl(message); },
        [this](const st::protocol::Message& message, std::function<void(bool)> completion) {
            return sendFileData(message, std::move(completion));
        },
        std::move(folder_host),
        [this](const QString& path) {
            if (attachments_ == nullptr) return false;
            AttachmentRequest request;
            request.path = path;
            request.purpose = st::protocol::attachment::purpose::FolderDownload;
            return attachments_->enqueue(request);
        });
    if (tile_host.valid()) {
        tile_session_ = std::make_unique<TileSession>(
            core_,
            [this](const st::protocol::Message& message) { sendControl(message); },
            [this](const st::protocol::Message& message) {
                return sender_.send(message, st::domain::SendLane::Interactive) ==
                       st::domain::SendStatus::Queued;
            },
            std::move(tile_host));
    }
    if (taskbar_ != nullptr) {
        taskbar_->setSnapshotCallback([this](std::vector<TaskbarItem> items) {
            if (core_.isCoreThread()) {
                handleTaskbarSnapshot(std::move(items));
            } else {
                core_.post([this, items = std::move(items)]() mutable {
                    handleTaskbarSnapshot(std::move(items));
                });
            }
        });
        taskbar_->setIconCallback(
            [this](std::string icon_id, std::optional<std::string> png) {
                if (core_.isCoreThread()) {
                    handleTaskbarIcon(std::move(icon_id), std::move(png));
                } else {
                    core_.post([this, icon_id = std::move(icon_id),
                                png = std::move(png)]() mutable {
                        handleTaskbarIcon(std::move(icon_id), std::move(png));
                    });
                }
            });
    }
    if (audio_ != nullptr) {
        auto* core_ptr = &core_;
        const QPointer<Session> guard(this);
        audio_->setConfigCallback([guard, core_ptr](AudioStreamInfo info) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleAudioConfig(std::move(info));
            } else {
                core_ptr->post([guard, info = std::move(info)]() mutable {
                    if (!guard) return;
                    guard->handleAudioConfig(std::move(info));
                });
            }
        });
        audio_->setFrameCallback([guard, core_ptr](std::string aac) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleAudioFrame(std::move(aac));
            } else {
                core_ptr->post([guard, aac = std::move(aac)]() mutable {
                    if (!guard) return;
                    guard->handleAudioFrame(std::move(aac));
                });
            }
        });
        audio_->setFailedCallback([guard, core_ptr](std::string error) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleAudioFailed(std::move(error));
            } else {
                core_ptr->post([guard, error = std::move(error)]() mutable {
                    if (!guard) return;
                    guard->handleAudioFailed(std::move(error));
                });
            }
        });
    }
    if (mic_ != nullptr) {
        auto* core_ptr = &core_;
        const QPointer<Session> guard(this);
        mic_->setStatCallback([guard, core_ptr](std::uint16_t buffered, std::uint16_t underruns,
                                                std::uint16_t dropped) {
            if (!guard || !guard->handshake_done_ || guard->closed_) return;
            const st::protocol::MicStat stat{buffered, underruns, dropped};
            if (core_ptr->isCoreThread()) {
                guard->sender_.send(stat, st::domain::SendLane::Interactive);
            } else {
                core_ptr->post([guard, stat]() {
                    if (!guard || guard->closed_ || !guard->handshake_done_) return;
                    guard->sender_.send(stat, st::domain::SendLane::Interactive);
                });
            }
        });
        mic_->setStopCallback([guard, core_ptr](std::uint8_t reason, std::string error) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleMicStop(reason, std::move(error));
            } else {
                core_ptr->post([guard, reason, error = std::move(error)]() mutable {
                    if (!guard) return;
                    guard->handleMicStop(reason, std::move(error));
                });
            }
        });
    }
}

Session::~Session() {
    if (taskbar_ != nullptr) {
        taskbar_->setSessionActive(false);
        taskbar_->setSnapshotCallback({});
        taskbar_->setIconCallback({});
    }
    if (audio_ != nullptr) {
        audio_->setConfigCallback({});
        audio_->setFrameCallback({});
        audio_->setFailedCallback({});
        audio_->stop();
    }
    if (mic_ != nullptr) {
        mic_->setStatCallback({});
        mic_->setStopCallback({});
        mic_->stop();
    }
}

void Session::setMoveScale(double scale) { move_scale_ = std::clamp(scale, 0.1, 3.0); }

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
    request.purpose = st::protocol::attachment::purpose::Chat;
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
        event.purpose == st::protocol::attachment::purpose::Chat &&
        event.message_id != 0 && chat_ != nullptr;
    if (chat_event) {
        const auto update = chat_->onAttachmentEvent(event);
        if (update.ack.has_value()) {
            st::protocol::MsgDelivered delivered;
            delivered.ids.push_back(*update.ack);
            sendControl(delivered);
        }
        qInfo().noquote() << "[chat] attachment" << event.file_name << event.bytes_done
                          << "/" << event.total_bytes << "state="
                          << static_cast<int>(event.state) << event.error;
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
        core_.post([this]() { updateAudioSuspend(); });
    }
}

void Session::setFileSaveDirectory(const QString& directory) {
    file_save_dir_ = directory.trimmed();
}

void Session::setClipboardSettings(bool text_enabled, bool push_on_connect,
                                   bool image_enabled, int image_max_kb) {
    if (clipboard_session_ != nullptr) {
        clipboard_session_->setSettings(text_enabled, push_on_connect, image_enabled,
                                       image_max_kb);
    }
}

void Session::pushClipboardNow() {
    if (closed_ || !handshake_done_ || clipboard_session_ == nullptr) return;
    clipboard_session_->pushNow();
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
    pending_text_.clear();
    if (clipboard_session_ != nullptr) clipboard_session_->reset();
    peer_caps_ = 0;
    if (taskbar_ != nullptr) taskbar_->setSessionActive(false);
    if (folder_session_ != nullptr) folder_session_->setSessionActive(false);
    if (folder_sync_ != nullptr) folder_sync_->setSessionActive(false);
    if (tile_session_ != nullptr) tile_session_->reset();
    moves_ = buttons_ = keys_ = 0;
    resetAudioState();
    resetMicState();

    auto effective_caps = caps == 0 ? kDefaultCaps : caps;
    if (audio_ != nullptr && audio_->available()) {
        effective_caps |= st::protocol::caps::Audio;
    }
    if (mic_ != nullptr && mic_->available()) {
        effective_caps |= st::protocol::caps::Mic;
    }
    if (gamepad_ != nullptr && gamepad_->available()) {
        effective_caps |= st::protocol::caps::Gamepad | st::protocol::caps::GamepadBtn |
                          st::protocol::caps::GamepadAxis;
    }
    sendControl(st::protocol::Hello{st::protocol::kProtocolVersion, effective_caps,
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
    sendControl(st::protocol::Bye{bye_reason});
    finish(bye_reason == st::protocol::bye_reason::TransportSwitch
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
        sendControl(st::protocol::Ping{
            QDateTime::currentMSecsSinceEpoch()});
        armHeartbeat();
    });
}

void Session::handleDisconnected(const QString& reason) {
    finish(QStringLiteral("disconnected: %1").arg(reason));
}

void Session::updateLanInfo(std::optional<st::protocol::LanInfo> info) {
    lan_info_ = std::move(info);
    if (closed_ || !handshake_done_) return;
    if ((peer_caps_ & st::protocol::caps::Lan) == 0) return;
    sendLanInfo();
}

void Session::sendLanInfo() {
    if (!lan_info_.has_value()) return;
    if (!handshake_done_ || closed_) return;
    if (sender_.send(*lan_info_, st::domain::SendLane::Control) !=
        st::domain::SendStatus::Queued) {
        qWarning() << "[session] LAN_INFO enqueue failed";
        return;
    }
    qInfo() << "[session] LAN_INFO sent flags=" << lan_info_->flags
            << "port=" << lan_info_->port << "addresses=" << lan_info_->addresses.size();
}

void Session::handleFrame(st::protocol::ParsedFrame frame) {
    if (closed_) return;
    last_inbound_ = std::chrono::steady_clock::now();
    auto& message = frame.message;

    if (const auto* hello = std::get_if<st::protocol::Hello>(&message)) {
        if (hello->version != st::protocol::kProtocolVersion) {
            qWarning().noquote() << "[session] protocol version mismatch:" << hello->version;
            sendControl(st::protocol::Bye{st::protocol::bye_reason::VersionMismatch});
            finish(QStringLiteral("version mismatch"));
            return;
        }
        if (handshake_timer_ != 0) {
            core_.cancel(handshake_timer_);
            handshake_timer_ = 0;
        }
        sendControl(st::protocol::Ready{});
        handshake_done_ = true;
        peer_caps_ = hello->caps;
        qInfo().noquote() << "[session] peer HELLO:" << QString::fromStdString(hello->name)
                          << "ver=" << hello->version << "caps=0x"
                          << QString::number(hello->caps, 16);
        emit handshakeCompleted(QString::fromStdString(hello->name), hello->version,
                                hello->caps);
        // Text sync follows .NET 0.29+ semantics: gated by the PC-side toggle only, not by the
// peer caps bit (old APKs simply ignore CLIPBOARD_SET; images are the caps-gated path).
        if (clipboard_session_ != nullptr) {
            clipboard_session_->setPeerCaps(hello->caps);
            clipboard_session_->onConnected();
        }
        if ((hello->caps & st::protocol::caps::Lan) != 0) sendLanInfo();
        // Taskbar is PC→phone static capability; Android 0.38 does not advertise the bit
// yet still consumes TASKBAR_SYNC, so do not gate the push on peer caps.
        if (taskbar_ != nullptr) {
            taskbar_->setSessionActive(true);
        }
        if (folder_session_ != nullptr &&
            (hello->caps & st::protocol::caps::Folder) != 0) {
            folder_session_->setSessionActive(true);
        }
        if (folder_sync_ != nullptr &&
            (hello->caps & st::protocol::caps::FolderSync) != 0) {
            folder_sync_->setSessionActive(true);
        }
        if (tile_session_ != nullptr && (hello->caps & st::protocol::caps::Tiles) != 0) {
            tile_session_->set_session_active(true);
        }
        if (chat_ != nullptr) {
            if (peer_key_.isEmpty()) {
                peer_key_ = QStringLiteral("peer:") +
                            QString::fromStdString(hello->name);
                qWarning().noquote() << "[chat] peer identity missing; fallback key"
                                     << peer_key_;
            }
            peer_name_ = QString::fromStdString(hello->name);
            chat_->setPeer(peer_key_, peer_name_);
        }
        return;
    }
    if (std::get_if<st::protocol::LanInfoRequest>(&message) != nullptr) {
        sendLanInfo();
        return;
    }
    if (const auto* text = std::get_if<st::protocol::MsgText>(&message)) {
        if (chat_ == nullptr) return;
        QString error;
        const auto incoming = chat_->onText(*text, &error);
        if (incoming.has_value()) {
            st::protocol::MsgDelivered ack;
            ack.ids.push_back(incoming->id);
            sendControl(ack);
            emit chatChanged(peer_key_);
        } else if (!error.isEmpty()) {
            qWarning().noquote() << "[chat] MSG_TEXT rejected:" << error;
        }
        return;
    }
    if (const auto* delivered = std::get_if<st::protocol::MsgDelivered>(&message)) {
        if (chat_ != nullptr) {
            chat_->onDelivered(*delivered);
            emit chatChanged(peer_key_);
        }
        return;
    }
    if (std::get_if<st::protocol::MsgTyping>(&message) != nullptr) return;
    if (std::get_if<st::protocol::MsgFileOffer>(&message) != nullptr ||
        std::get_if<st::protocol::MsgFileAccept>(&message) != nullptr ||
        std::get_if<st::protocol::MsgFileData>(&message) != nullptr ||
        std::get_if<st::protocol::MsgFileCancel>(&message) != nullptr ||
        std::get_if<st::protocol::MsgFileResult>(&message) != nullptr) {
        if (attachments_ != nullptr) attachments_->handleFrame(message);
        return;
    }
    if (std::get_if<st::protocol::FolderListRequest>(&message) != nullptr ||
        std::get_if<st::protocol::FolderAction>(&message) != nullptr ||
        std::get_if<st::protocol::FolderThumbRequest>(&message) != nullptr ||
        std::get_if<st::protocol::FolderPreviewRequest>(&message) != nullptr) {
        qInfo() << "[session] FOLDER frame received, active=" << (folder_session_ != nullptr);
        if (folder_session_ != nullptr) folder_session_->handleFrame(message);
        return;
    }
    if (folder_sync_ != nullptr) {
        bool sync_frame = false;
        std::visit(
            [&](auto&& value) {
                using T = std::decay_t<decltype(value)>;
                sync_frame =
                    std::is_same_v<T, st::protocol::SyncBegin> ||
                    std::is_same_v<T, st::protocol::SyncHashReq> ||
                    std::is_same_v<T, st::protocol::SyncMkdir> ||
                    std::is_same_v<T, st::protocol::SyncDelete> ||
                    std::is_same_v<T, st::protocol::SyncPullReq> ||
                    std::is_same_v<T, st::protocol::SyncPushBegin> ||
                    std::is_same_v<T, st::protocol::SyncFileData> ||
                    std::is_same_v<T, st::protocol::SyncFileResult> ||
                    std::is_same_v<T, st::protocol::SyncEnd> ||
                    std::is_same_v<T, st::protocol::SyncCancel>;
            },
            message);
        if (sync_frame) {
            folder_sync_->handleFrame(message);
            return;
        }
    }
    if (const auto* req = std::get_if<st::protocol::AudioReq>(&message)) {
        handleAudioRequest(req->on);
        return;
    }
    if (const auto* stat = std::get_if<st::protocol::AudioStat>(&message)) {
        qInfo() << "[session] AUDIO_STAT bufferedMs=" << stat->buffered_ms
                << "underruns=" << stat->underrun_count
                << "dropped=" << stat->dropped_frames;
        return;
    }
    if (std::get_if<st::protocol::AudioStop>(&message) != nullptr) {
        qInfo() << "[session] AUDIO_STOP ← phone (ignored for mirror)";
        return;
    }
    if (const auto* req = std::get_if<st::protocol::MicReq>(&message)) {
        handleMicRequest(req->on);
        return;
    }
    if (const auto* cfg = std::get_if<st::protocol::MicCfg>(&message)) {
        handleMicConfig(*cfg);
        return;
    }
    if (const auto* data = std::get_if<st::protocol::MicData>(&message)) {
        handleMicData(*data);
        return;
    }
    if (const auto* stat = std::get_if<st::protocol::MicStat>(&message)) {
        qInfo() << "[session] MIC_STAT ← phone bufferedMs=" << stat->buffered_ms;
        return;
    }
    if (std::get_if<st::protocol::MicStop>(&message) != nullptr) {
        qInfo() << "[session] MIC_STOP ← phone";
        return;
    }
    if (const auto* ping = std::get_if<st::protocol::Ping>(&message)) {
        sendControl(st::protocol::Pong{ping->timestamp});
        return;
    }
    if (const auto* move = std::get_if<st::protocol::MouseMove>(&message)) {
        injector_.mouseMove(scale_delta(move->dx, move_scale_),
                            scale_delta(move->dy, move_scale_));
        ++moves_;
        if (moves_ == 1 || moves_ % 100 == 0) {
            qInfo() << "[session] MOUSE_MOVE count=" << moves_ << "last=" << move->dx
                    << move->dy;
        }
        return;
    }
    if (const auto* button = std::get_if<st::protocol::MouseButton>(&message)) {
        injector_.mouseButton(button->button,
                              button->action == st::protocol::press_action::Down);
        ++buttons_;
        qInfo() << "[session] MOUSE_BUTTON" << button->button << "action=" << button->action;
        return;
    }
    if (const auto* scroll = std::get_if<st::protocol::MouseScroll>(&message)) {
        injector_.mouseScroll(scroll->dx, scroll->dy);
        return;
    }
    if (const auto* key = std::get_if<st::protocol::Key>(&message)) {
        injector_.keyPress(key->code, key->action == st::protocol::press_action::Down,
                           key->mods);
        ++keys_;
        if (keys_ <= 10) qInfo() << "[session] KEY code=0x" << Qt::hex << key->code;
        return;
    }
    if (const auto* text = std::get_if<st::protocol::Text>(&message)) {
        pending_text_.insert(pending_text_.end(), text->data.begin(), text->data.end());
        if (pending_text_.size() > 1024 * 1024) {
            qWarning() << "[session] TEXT accumulation exceeded 1MiB; dropping";
            pending_text_.clear();
            return;
        }
        if (text->fin) {
            const auto qtext = QString::fromUtf8(
                reinterpret_cast<const char*>(pending_text_.data()),
                static_cast<qsizetype>(pending_text_.size()));
            pending_text_.clear();
            std::u16string units(reinterpret_cast<const char16_t*>(qtext.utf16()),
                                 static_cast<std::size_t>(qtext.size()));
            injector_.text(std::move(units));
            qInfo().noquote() << "[session] TEXT injected:" << qtext.size() << "chars";
        }
        return;
    }
    if (const auto* clipboard = std::get_if<st::protocol::ClipboardSet>(&message)) {
        if (clipboard_session_ != nullptr) {
            clipboard_session_->handleIncomingBytes(clipboard->data, clipboard->fin);
        }
        return;
    }
    if (const auto* ack = std::get_if<st::protocol::ClipboardImageAck>(&message)) {
        if (clipboard_session_ != nullptr) {
            clipboard_session_->handleImageAck(ack->id, ack->result);
        }
        return;
    }
    if (const auto* paste = std::get_if<st::protocol::ClipboardPaste>(&message)) {
        if (clipboard_session_ != nullptr) clipboard_session_->handlePaste(*paste);
        return;
    }
    if (const auto* action = std::get_if<st::protocol::TaskbarAction>(&message)) {
        if (taskbar_ == nullptr) return;
        if (!st::protocol::taskbar::action::is_valid(action->action)) {
            qWarning() << "[session] TASKBAR_ACTION invalid action=" << action->action;
            return;
        }
        qInfo() << "[session] TASKBAR_ACTION id=0x" << Qt::hex << action->id
                << "action=" << Qt::dec << action->action;
        taskbar_->performAction(action->id, action->action);
        return;
    }
    if (const auto* request = std::get_if<st::protocol::TaskbarIconRequest>(&message)) {
        if (taskbar_ != nullptr) taskbar_->requestIcon(request->icon_id);
        return;
    }
    if (const auto* action = std::get_if<st::protocol::TileAction>(&message)) {
        if (tile_session_ != nullptr) tile_session_->handle_action(*action);
        return;
    }
    if (const auto* request = std::get_if<st::protocol::TileIconRequest>(&message)) {
        if (tile_session_ != nullptr) tile_session_->handle_icon_request(*request);
        return;
    }
    if (const auto* hotkey = std::get_if<st::protocol::Hotkey>(&message)) {
        const HotkeyPreset* preset =
            hotkeys_ == nullptr ? nullptr : hotkeys_->find(hotkey->preset_id);
        if (preset == nullptr) {
            qWarning() << "[session] HOTKEY unknown presetId=" << hotkey->preset_id
                       << "(compat: ignored)";
            return;
        }
        qInfo().noquote() << "[session] HOTKEY presetId=" << hotkey->preset_id
                          << "→" << QString::fromStdString(preset->name) << "vk=0x"
                          << QString::number(preset->vk, 16) << "mods=0x"
                          << QString::number(preset->mods, 16);
        injector_.tapKey(preset->vk, preset->mods, preset->hold_ms);
        return;
    }
    if (const auto* keys = std::get_if<st::protocol::HotkeyKeys>(&message)) {
        std::vector<InjectWorker::HotkeyStep> steps;
        steps.reserve(keys->steps.size());
        QStringList description;
        for (const auto& step : keys->steps) {
            steps.push_back(InjectWorker::HotkeyStep{step.mods, step.vk});
            description << QStringLiteral("mods=0x%1 vk=0x%2")
                               .arg(step.mods, 2, 16, QLatin1Char('0'))
                               .arg(step.vk, 4, 16, QLatin1Char('0'));
        }
        qInfo().noquote() << "[session] HOTKEY_KEYS count=" << steps.size() << "["
                          << description.join(QStringLiteral(" → ")) << "]";
        injector_.hotkeySequence(std::move(steps), kHotkeyKeysHoldMs,
                                 kHotkeyKeysStepGapMs);
        return;
    }
    if (const auto* tap = std::get_if<st::protocol::GamepadTap>(&message)) {
        qInfo() << "[session] GAMEPAD_TAP button=0x" << Qt::hex << tap->button;
        injector_.gamepadTap(tap->button, kGamepadTapHoldMs);
        return;
    }
    if (const auto* button = std::get_if<st::protocol::GamepadBtn>(&message)) {
        qInfo() << "[session] GAMEPAD_BTN button=0x" << Qt::hex << button->button
                << (button->down ? "down" : "up");
        injector_.gamepadButton(button->button, button->down);
        return;
    }
    if (const auto* axis = std::get_if<st::protocol::GamepadAxis>(&message)) {
        injector_.gamepadAxis(axis->x, axis->y);
        ++gamepad_axes_;
        if (gamepad_axes_ == 1 || gamepad_axes_ % 100 == 0) {
            qInfo() << "[session] GAMEPAD_AXIS count=" << gamepad_axes_ << "x=" << axis->x
                    << "y=" << axis->y;
        }
        return;
    }
    if (const auto* bye = std::get_if<st::protocol::Bye>(&message)) {
        qInfo() << "[session] BYE reason=" << bye->reason;
        finish(QStringLiteral("peer BYE"));
        return;
    }
}

void Session::finish(const QString& reason) {
    if (closed_) return;
    closed_ = true;
    resetAudioState();
    resetMicState();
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
    if (clipboard_session_ != nullptr) clipboard_session_->close();
    peer_caps_ = 0;
    if (taskbar_ != nullptr) taskbar_->setSessionActive(false);
    if (folder_session_ != nullptr) folder_session_->setSessionActive(false);
    if (folder_sync_ != nullptr) folder_sync_->setSessionActive(false);
    if (tile_session_ != nullptr) tile_session_->reset();
    const bool released = injector_.releaseAllAsync();
    qInfo() << "[session] totals: moves=" << moves_ << "buttons=" << buttons_
            << "keys=" << keys_ << "releaseAll=" << (released ? "queued" : "rejected");
    qInfo().noquote() << "[session] closed:" << reason;
    emit closed(reason);
}


void Session::handleTaskbarSnapshot(std::vector<TaskbarItem> items) {
    if (closed_ || !handshake_done_ || taskbar_ == nullptr) return;
    st::protocol::TaskbarSync sync;
    sync.items.reserve(items.size());
    for (const auto& item : items) {
        st::protocol::TaskbarItemInfo info;
        info.id = item.id;
        info.state = item.state;
        info.icon_id = item.icon_id;
        info.title = item.title;
        sync.items.push_back(std::move(info));
    }
    qInfo() << "[session] TASKBAR_SYNC items=" << sync.items.size();
    sendControl(sync);
}

void Session::handleTaskbarIcon(std::string icon_id, std::optional<std::string> png) {
    if (closed_ || !handshake_done_ || taskbar_ == nullptr) return;
    if (!png.has_value() || png->empty()) return;
    const std::string& data = *png;
    std::size_t offset = 0;
    int frames = 0;
    while (offset < data.size()) {
        const std::size_t chunk =
            std::min(data.size() - offset, st::protocol::taskbar::MaxChunkDataBytes);
        const bool fin = offset + chunk >= data.size();
        st::protocol::TaskbarIcon icon;
        icon.icon_id = icon_id;
        icon.fin = fin;
        icon.data.assign(reinterpret_cast<const std::uint8_t*>(data.data() + offset),
                         reinterpret_cast<const std::uint8_t*>(data.data() + offset + chunk));
        const auto status = sender_.send(icon, st::domain::SendLane::Interactive);
        if (status != st::domain::SendStatus::Queued) {
            qWarning() << "[session] TASKBAR_ICON enqueue failed:"
                       << static_cast<int>(status);
            return;
        }
        offset += chunk;
        ++frames;
    }
    qInfo() << "[session] TASKBAR_ICON id="
            << QString::fromStdString(icon_id.substr(0, 8)) << "bytes=" << data.size()
            << "frames=" << frames;
}

void Session::handleAudioRequest(bool on) {
    if (closed_ || !handshake_done_) return;
    if (!on) {
        if (!audio_requested_ && !audio_running_ && !audio_starting_) return;
        audio_requested_ = false;
        audio_suspended_ = false;
        audio_running_ = false;
        audio_starting_ = false;
        audio_cfg_sent_ = false;
        if (audio_ != nullptr) audio_->stop();
        qInfo() << "[session] AUDIO_REQ on=0 → audio stream stopped";
        return;
    }
    if (audio_ == nullptr || !audio_->available()) {
        qWarning() << "[session] AUDIO_REQ on=1 but no AAC encoder available";
        sendAudioStop(st::protocol::audio::stop_reason::Failed);
        return;
    }
    if (audio_requested_ &&
        (audio_running_ || audio_starting_ || audio_suspended_)) {
        return;
    }
    audio_requested_ = true;
    const bool bulk_busy = (attachments_ != nullptr && attachments_->isBusy()) ||
                           (clipboard_session_ != nullptr && clipboard_session_->imageBusy());
    if (bulk_busy) {
        audio_suspended_ = true;
        qInfo() << "[session] AUDIO_REQ on=1 while bulk transfer busy; suspend";
        sendAudioStop(st::protocol::audio::stop_reason::Suspended);
        return;
    }
    audio_starting_ = true;
    audio_cfg_sent_ = false;
    audio_->start();
    qInfo() << "[session] AUDIO_REQ on=1 → starting mirror stream";
}

void Session::handleAudioConfig(AudioStreamInfo info) {
    if (closed_ || !audio_requested_ || audio_suspended_) return;
    if (info.sample_rate <= 0 || info.channels < 1 || info.channels > 2 ||
        info.asc.empty()) {
        handleAudioFailed("invalid audio configuration");
        return;
    }
    audio_starting_ = false;
    audio_running_ = true;
    audio_cfg_sent_ = false;
    qInfo() << "[session] AUDIO_CFG" << info.sample_rate << "Hz" << info.channels << "ch"
            << info.bitrate_kbps << "kbps asc=" << info.asc.size() << "B";
    sendAudioConfig(std::move(info));
}

void Session::sendAudioConfig(AudioStreamInfo info, int attempt) {
    if (closed_ || !audio_requested_ || audio_suspended_) return;
    st::protocol::AudioCfg cfg;
    cfg.codec = st::protocol::audio::CodecAacLc;
    cfg.sample_rate = static_cast<std::uint32_t>(info.sample_rate);
    cfg.channels = static_cast<std::uint8_t>(info.channels);
    cfg.bitrate_kbps = static_cast<std::uint16_t>(info.bitrate_kbps);
    cfg.asc.assign(info.asc.begin(), info.asc.end());
    const auto status = sender_.send(cfg, st::domain::SendLane::Control);
    if (status == st::domain::SendStatus::Queued) {
        audio_cfg_sent_ = true;
        return;
    }
    if ((status == st::domain::SendStatus::Busy ||
         status == st::domain::SendStatus::Backpressured) &&
        attempt < 5) {
        core_.postAfter(kFastRetryDelay, [this, info = std::move(info), attempt]() mutable {
            sendAudioConfig(std::move(info), attempt + 1);
        });
        return;
    }
    qWarning() << "[session] AUDIO_CFG enqueue failed:" << static_cast<int>(status);
    handleAudioFailed("AUDIO_CFG enqueue failed");
}

void Session::handleAudioFrame(std::string aac) {
    if (closed_ || !audio_requested_ || !audio_running_ || audio_suspended_ ||
        !audio_cfg_sent_) {
        return;
    }
    if (aac.empty()) return;
    if (aac.size() > st::protocol::audio::MaxDataBytes) {
        ++audio_dropped_;
        return;
    }
    st::protocol::AudioData message;
    message.data.assign(reinterpret_cast<const std::uint8_t*>(aac.data()),
                        reinterpret_cast<const std::uint8_t*>(aac.data() + aac.size()));
    const auto status = sender_.send(message, st::domain::SendLane::Interactive);
    if (status == st::domain::SendStatus::Queued) {
        ++audio_frames_;
        if (audio_frames_ == 1 || audio_frames_ % 500 == 0) {
            qInfo() << "[session] AUDIO_DATA frames=" << audio_frames_
                    << "dropped=" << audio_dropped_ << "bytes=" << aac.size();
        }
        return;
    }
    ++audio_dropped_;
    if (audio_dropped_ == 1 || audio_dropped_ % 100 == 0) {
        qWarning() << "[session] AUDIO_DATA dropped:" << audio_dropped_
                   << "status=" << static_cast<int>(status);
    }
}

void Session::handleAudioFailed(std::string error) {
    if (!audio_requested_ && !audio_starting_) return;
    qWarning().noquote() << "[session] audio stream failed:"
                         << QString::fromStdString(error);
    sendAudioStop(st::protocol::audio::stop_reason::Failed);
    audio_requested_ = false;
    audio_suspended_ = false;
    audio_running_ = false;
    audio_starting_ = false;
    audio_cfg_sent_ = false;
    if (audio_ != nullptr) audio_->stop();
}

void Session::sendAudioStop(std::uint8_t reason) {
    if (closed_ || !handshake_done_) return;
    sendControl(st::protocol::AudioStop{reason});
    qInfo() << "[session] AUDIO_STOP reason=" << reason;
}

void Session::updateAudioSuspend() {
    if (closed_ || audio_ == nullptr) return;
    const bool bulk_busy = (attachments_ != nullptr && attachments_->isBusy()) ||
                           (clipboard_session_ != nullptr && clipboard_session_->imageBusy());
    if (bulk_busy) {
        if (!audio_requested_ || audio_suspended_ ||
            (!audio_running_ && !audio_starting_)) {
            return;
        }
        audio_cfg_sent_ = false;
        audio_suspended_ = true;
        audio_->stop(false);
        qInfo() << "[session] bulk transfer started → audio suspended";
        sendAudioStop(st::protocol::audio::stop_reason::Suspended);
        return;
    }
    if (audio_suspended_ && audio_requested_) {
        audio_suspended_ = false;
        audio_running_ = false;
        audio_starting_ = true;
        audio_cfg_sent_ = false;
        audio_->start();
        qInfo() << "[session] bulk transfer ended → resuming audio";
    }
}

void Session::resetAudioState() {
    if (audio_frames_ > 0 || audio_dropped_ > 0) {
        qInfo() << "[session] audio totals: frames=" << audio_frames_
                << "dropped=" << audio_dropped_;
    }
    const bool active = audio_requested_ || audio_running_ || audio_starting_ ||
                        audio_suspended_;
    if (audio_ != nullptr && active) audio_->stop();
    audio_requested_ = false;
    audio_running_ = false;
    audio_starting_ = false;
    audio_suspended_ = false;
    audio_cfg_sent_ = false;
    audio_frames_ = 0;
    audio_dropped_ = 0;
}

void Session::handleMicRequest(bool on) {
    if (closed_ || !handshake_done_) return;
    if (!on) {
        mic_requested_ = false;
        if (mic_ != nullptr) mic_->stop();
        qInfo() << "[session] MIC_REQ on=0 → microphone stopped";
        return;
    }
    if (mic_ == nullptr || !mic_->available()) {
        qWarning() << "[session] MIC_REQ on=1 but mic pipeline is unavailable";
        sendControl(st::protocol::MicStop{st::protocol::mic::stop_reason::Failed});
        return;
    }
    if ((peer_caps_ & st::protocol::caps::Mic) == 0) {
        qWarning() << "[session] MIC_REQ on=1 but peer lacks caps.Mic";
        sendControl(st::protocol::MicStop{st::protocol::mic::stop_reason::Failed});
        return;
    }
    if (mic_requested_) return;
    mic_requested_ = true;
    mic_->request(true);
    if (mic_requested_) qInfo() << "[session] MIC_REQ on=1 → microphone ready";
}

void Session::handleMicConfig(const st::protocol::MicCfg& config) {
    if (closed_ || !mic_requested_ || mic_ == nullptr) return;
    st::domain::MicStreamConfig cfg;
    cfg.codec = config.codec;
    cfg.sample_rate = config.sample_rate;
    cfg.channels = config.channels;
    cfg.bitrate_kbps = config.bitrate_kbps;
    cfg.asc = config.asc;
    mic_->configure(cfg);
    qInfo() << "[session] MIC_CFG ← phone" << config.sample_rate << "Hz" << config.channels
            << "ch asc=" << config.asc.size();
}

void Session::handleMicData(const st::protocol::MicData& data) {
    if (closed_ || !mic_requested_ || mic_ == nullptr) return;
    mic_->data(data.data);
}

void Session::handleMicStop(std::uint8_t reason, std::string error) {
    if (!mic_requested_) return;
    mic_requested_ = false;
    if (!error.empty()) {
        qWarning().noquote() << "[session] microphone stopped:"
                             << QString::fromStdString(error);
    }
    if (!closed_ && handshake_done_) {
        sendControl(st::protocol::MicStop{reason});
    }
    qInfo() << "[session] MIC_STOP reason=" << reason;
}

void Session::resetMicState() {
    if (mic_requested_ && mic_ != nullptr) mic_->stop();
    mic_requested_ = false;
}

bool Session::sendFileData(const st::protocol::Message& message,
                           std::function<void(bool)> completion) {
    const auto status = sender_.send(
        message, st::domain::SendLane::Interactive,
        [this, completion = std::move(completion)](st::domain::WriteStatus written) {
            core_.post([completion = std::move(completion), written]() {
                if (completion) {
                    completion(written == st::domain::WriteStatus::Ok);
                }
            });
        });
    return status == st::domain::SendStatus::Queued;
}

void Session::sendControl(const st::protocol::Message& message, int attempt) {
    const auto status = sender_.send(message, st::domain::SendLane::Control);
    if (status == st::domain::SendStatus::Queued) return;
    if (status == st::domain::SendStatus::Backpressured && !closed_ && attempt < 5) {
        core_.postAfter(kControlRetryDelay, [this, message, attempt]() {
            if (!closed_) sendControl(message, attempt + 1);
        });
        return;
    }
    qWarning() << "[session] control send failed:" << static_cast<int>(status);
}

}  // namespace st::domain