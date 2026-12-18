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
    st::protocol::caps::FolderSync | st::protocol::caps::Tiles |
    st::protocol::caps::ClipboardTables;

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
        [this](const st::protocol::Message& message) { sendControl(message); },
        [this]() { return attachments_ != nullptr && attachments_->isBusy(); });
    taskbar_session_ = std::make_unique<TaskbarSession>(
        core_, sender_, taskbar,
        [this](const st::protocol::Message& message) { sendControl(message); });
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
    request.purpose = st::protocol::attachment::purpose::FolderDownload;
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
        effective_caps |= st::protocol::caps::Audio;
    }
    if (audio_session_ != nullptr && audio_session_->micAvailable()) {
        effective_caps |= st::protocol::caps::Mic;
    }
    if (input_session_ != nullptr && input_session_->gamepadAvailable()) {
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
    frame_router_.dispatch(message);
}

void Session::installFrameHandlers() {
    frame_router_.on<st::protocol::Hello>([this](const st::protocol::Hello& hello) {
        if (hello.version != st::protocol::kProtocolVersion) {
            qWarning().noquote() << "[session] protocol version mismatch:" << hello.version;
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
        peer_caps_ = hello.caps;
        qInfo().noquote() << "[session] peer HELLO:" << QString::fromStdString(hello.name)
                          << "ver=" << hello.version << "caps=0x"
                          << QString::number(hello.caps, 16);
        emit handshakeCompleted(QString::fromStdString(hello.name), hello.version, hello.caps);
        if (clipboard_table_link_ != nullptr) {
            if ((hello.caps & st::protocol::caps::ClipboardTables) != 0) {
                clipboard_table_link_->clipboardTableAttached(
                    [this](const st::protocol::Message& message) {
                        const bool bulk =
                            std::holds_alternative<st::protocol::ClipboardTableItem>(message);
                        const auto status = sender_.send(
                            message, bulk ? SendLane::Bulk : SendLane::Control);
                        return status == SendStatus::Queued;
                    },
                    hello.caps);
            } else {
                clipboard_table_link_->clipboardTableDetached();
            }
        }
        if (audio_session_ != nullptr) {
            audio_session_->setPeerCaps(hello.caps);
            audio_session_->setHandshakeDone(true);
        }
        if ((hello.caps & st::protocol::caps::Lan) != 0) sendLanInfo();
        // Taskbar is PC→phone static capability; Android 0.38 does not advertise the bit
        // yet still consumes TASKBAR_SYNC, so do not gate the push on peer caps.
        if (taskbar_session_ != nullptr) {
            taskbar_session_->setHandshakeDone(true);
            taskbar_session_->setSessionActive(true);
        }
        if (folder_session_ != nullptr &&
            (hello.caps & st::protocol::caps::Folder) != 0) {
            folder_session_->setSessionActive(true);
        }
        if (folder_sync_ != nullptr &&
            (hello.caps & st::protocol::caps::FolderSync) != 0) {
            folder_sync_->setSessionActive(true);
        }
        if (tile_session_ != nullptr && (hello.caps & st::protocol::caps::Tiles) != 0) {
            tile_session_->set_session_active(true);
        }
        if (chat_ != nullptr) {
            if (peer_key_.isEmpty()) {
                peer_key_ = QStringLiteral("peer:") + QString::fromStdString(hello.name);
                qWarning().noquote() << "[chat] peer identity missing; fallback key"
                                     << peer_key_;
            }
            peer_name_ = QString::fromStdString(hello.name);
            chat_->setPeer(peer_key_, peer_name_);
        }
    });

    frame_router_.onRaw<st::protocol::LanInfoRequest>(
        [this](const st::protocol::Message&) { sendLanInfo(); });

    frame_router_.on<st::protocol::MsgText>([this](const st::protocol::MsgText& text) {
        if (chat_ == nullptr) return;
        QString error;
        const auto incoming = chat_->onText(text, &error);
        if (incoming.has_value()) {
            st::protocol::MsgDelivered ack;
            ack.ids.push_back(incoming->id);
            sendControl(ack);
            emit chatChanged(peer_key_);
        } else if (!error.isEmpty()) {
            qWarning().noquote() << "[chat] MSG_TEXT rejected:" << error;
        }
    });
    frame_router_.on<st::protocol::MsgDelivered>(
        [this](const st::protocol::MsgDelivered& delivered) {
            if (chat_ == nullptr) return;
            chat_->onDelivered(delivered);
            emit chatChanged(peer_key_);
        });
    // MsgTyping is intentionally ignored.

    const FrameRouter::Handler attachment_handler = [this](const st::protocol::Message& message) {
        if (attachments_ != nullptr) attachments_->handleFrame(message);
    };
    frame_router_.onRaw<st::protocol::MsgFileOffer>(attachment_handler);
    frame_router_.onRaw<st::protocol::MsgFileAccept>(attachment_handler);
    frame_router_.onRaw<st::protocol::MsgFileData>(attachment_handler);
    frame_router_.onRaw<st::protocol::MsgFileCancel>(attachment_handler);
    frame_router_.onRaw<st::protocol::MsgFileResult>(attachment_handler);

    const FrameRouter::Handler folder_handler = [this](const st::protocol::Message& message) {
        qInfo() << "[session] FOLDER frame received, active=" << (folder_session_ != nullptr);
        if (folder_session_ != nullptr) folder_session_->handleFrame(message);
    };
    frame_router_.onRaw<st::protocol::FolderListRequest>(folder_handler);
    frame_router_.onRaw<st::protocol::FolderAction>(folder_handler);
    frame_router_.onRaw<st::protocol::FolderThumbRequest>(folder_handler);
    frame_router_.onRaw<st::protocol::FolderPreviewRequest>(folder_handler);

    const FrameRouter::Handler sync_handler = [this](const st::protocol::Message& message) {
        if (folder_sync_ != nullptr) folder_sync_->handleFrame(message);
    };
    frame_router_.onRaw<st::protocol::SyncBegin>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncHashReq>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncMkdir>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncDelete>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncPullReq>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncPushBegin>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncFileData>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncFileResult>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncEnd>(sync_handler);
    frame_router_.onRaw<st::protocol::SyncCancel>(sync_handler);

    frame_router_.on<st::protocol::AudioReq>([this](const st::protocol::AudioReq& req) {
        if (audio_session_ != nullptr) audio_session_->handleRequest(req.on);
    });
    frame_router_.on<st::protocol::AudioStat>([this](const st::protocol::AudioStat& stat) {
        qInfo() << "[session] AUDIO_STAT bufferedMs=" << stat.buffered_ms
                << "underruns=" << stat.underrun_count
                << "dropped=" << stat.dropped_frames;
    });
    frame_router_.on<st::protocol::AudioStop>([](const st::protocol::AudioStop&) {
        qInfo() << "[session] AUDIO_STOP ← phone (ignored for mirror)";
    });
    frame_router_.on<st::protocol::MicReq>([this](const st::protocol::MicReq& req) {
        if (audio_session_ != nullptr) audio_session_->handleMicRequest(req.on);
    });
    frame_router_.on<st::protocol::MicCfg>([this](const st::protocol::MicCfg& cfg) {
        if (audio_session_ != nullptr) audio_session_->handleMicConfig(cfg);
    });
    frame_router_.on<st::protocol::MicData>([this](const st::protocol::MicData& data) {
        if (audio_session_ != nullptr) audio_session_->handleMicData(data);
    });
    frame_router_.on<st::protocol::MicStat>([](const st::protocol::MicStat& stat) {
        qInfo() << "[session] MIC_STAT ← phone bufferedMs=" << stat.buffered_ms;
    });
    frame_router_.on<st::protocol::MicStop>(
        [](const st::protocol::MicStop&) { qInfo() << "[session] MIC_STOP ← phone"; });

    frame_router_.on<st::protocol::Ping>([this](const st::protocol::Ping& ping) {
        sendControl(st::protocol::Pong{ping.timestamp});
    });

    frame_router_.on<st::protocol::MouseMove>([this](const st::protocol::MouseMove& move) {
        if (input_session_ != nullptr) input_session_->handleMouseMove(move);
    });
    frame_router_.on<st::protocol::MouseButton>([this](const st::protocol::MouseButton& button) {
        if (input_session_ != nullptr) input_session_->handleMouseButton(button);
    });
    frame_router_.on<st::protocol::MouseScroll>([this](const st::protocol::MouseScroll& scroll) {
        if (input_session_ != nullptr) input_session_->handleMouseScroll(scroll);
    });
    frame_router_.on<st::protocol::Key>([this](const st::protocol::Key& key) {
        if (input_session_ != nullptr) input_session_->handleKey(key);
    });
    frame_router_.on<st::protocol::Text>([this](const st::protocol::Text& text) {
        if (input_session_ != nullptr) input_session_->handleText(text);
    });
    frame_router_.on<st::protocol::Hotkey>([this](const st::protocol::Hotkey& hotkey) {
        if (input_session_ != nullptr) input_session_->handleHotkey(hotkey);
    });
    frame_router_.on<st::protocol::HotkeyKeys>([this](const st::protocol::HotkeyKeys& keys) {
        if (input_session_ != nullptr) input_session_->handleHotkeyKeys(keys);
    });
    frame_router_.on<st::protocol::GamepadTap>([this](const st::protocol::GamepadTap& tap) {
        if (input_session_ != nullptr) input_session_->handleGamepadTap(tap);
    });
    frame_router_.on<st::protocol::GamepadBtn>([this](const st::protocol::GamepadBtn& button) {
        if (input_session_ != nullptr) input_session_->handleGamepadButton(button);
    });
    frame_router_.on<st::protocol::GamepadAxis>([this](const st::protocol::GamepadAxis& axis) {
        if (input_session_ != nullptr) input_session_->handleGamepadAxis(axis);
    });

    auto forward_clipboard_table = [this](const auto& message) {
        if (clipboard_table_link_ != nullptr) {
            clipboard_table_link_->clipboardTableMessage(st::protocol::Message{message});
        }
    };
    frame_router_.on<st::protocol::ClipboardTableSnapshot>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableDelta>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableItemRequest>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableItem>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableItemAck>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableOp>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableResult>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardPasteByEntry>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardPasteResult>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardApplyEntry>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardApplyResult>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardApplyContent>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardContentResult>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableImport>(forward_clipboard_table);
    frame_router_.on<st::protocol::ClipboardTableImportResult>(forward_clipboard_table);

    frame_router_.on<st::protocol::TaskbarAction>(
        [this](const st::protocol::TaskbarAction& action) {
            if (taskbar_session_ != nullptr) taskbar_session_->handleAction(action);
        });
    frame_router_.on<st::protocol::TaskbarIconRequest>(
        [this](const st::protocol::TaskbarIconRequest& request) {
            if (taskbar_session_ != nullptr) taskbar_session_->handleIconRequest(request);
        });
    frame_router_.on<st::protocol::TileAction>([this](const st::protocol::TileAction& action) {
        if (tile_session_ != nullptr) tile_session_->handle_action(action);
    });
    frame_router_.on<st::protocol::TileIconRequest>(
        [this](const st::protocol::TileIconRequest& request) {
            if (tile_session_ != nullptr) tile_session_->handle_icon_request(request);
        });

    frame_router_.on<st::protocol::Bye>([this](const st::protocol::Bye& bye) {
        qInfo() << "[session] BYE reason=" << bye.reason;
        finish(QStringLiteral("peer BYE"));
    });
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