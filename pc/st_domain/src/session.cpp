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
#include "st/protocol/text_splitter.h"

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
constexpr std::chrono::milliseconds kClipboardRetryDelay{10};
constexpr std::size_t kMaxClipboardTextBytes = 512 * 1024;
constexpr std::size_t kClipboardPayload = 4096;
constexpr int kGamepadTapHoldMs = 30;

int scale_delta(std::int16_t delta, double scale) {
    const auto scaled = static_cast<int>(std::lround(static_cast<double>(delta) * scale));
    return std::clamp(scaled, -32768, 32767);
}

std::string image_fingerprint(const std::string& png) {
    if (png.empty()) return {};
    const auto head = png.substr(0, std::min<std::size_t>(32, png.size()));
    const auto tail = png.substr(png.size() > 32 ? png.size() - 32 : 0);
    auto hex = [](const std::string& bytes) {
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string out;
        out.reserve(bytes.size() * 2);
        for (const unsigned char c : bytes) {
            out.push_back(kDigits[c >> 4]);
            out.push_back(kDigits[c & 0x0F]);
        }
        return out;
    };
    return "I:" + std::to_string(png.size()) + ":" + hex(head) + ":" + hex(tail);
}

}  // namespace

Session::Session(CoreExecutor& core, st::transport::FrameWriter& writer,
                 InjectWorker& injector, const HotkeyMap* hotkeys, IClipboardPort* clipboard,
                 const IGamepad* gamepad, ITaskbarPort* taskbar, IAudioStreamPort* audio,
                 IMicStreamPort* mic, FolderHost folder_host,
                 MessageRepository* message_repository, TileHost tile_host, QObject* parent)
    : QObject(parent),
      core_(core),
      writer_(writer),
      injector_(injector),
      hotkeys_(hotkeys),
      clipboard_(clipboard),
      gamepad_(gamepad),
      taskbar_(taskbar),
      audio_(audio),
      mic_(mic) {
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
                return writer_.send(message, st::transport::Lane::Interactive) ==
                       st::transport::SendStatus::Queued;
            },
            std::move(tile_host));
    }
    if (clipboard_ != nullptr) {
        clipboard_->setTextChangedCallback([this](std::string text) {
            if (core_.isCoreThread()) {
                handleLocalClipboardText(std::move(text));
            } else {
                core_.post([this, text = std::move(text)]() mutable {
                    handleLocalClipboardText(std::move(text));
                });
            }
        });
        clipboard_->setImageChangedCallback([this](std::string png) {
            if (core_.isCoreThread()) {
                handleLocalClipboardImage(std::move(png));
            } else {
                core_.post([this, png = std::move(png)]() mutable {
                    handleLocalClipboardImage(std::move(png));
                });
            }
        });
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
                guard->writer_.send(stat, st::transport::Lane::Interactive);
            } else {
                core_ptr->post([guard, stat]() {
                    if (!guard || guard->closed_ || !guard->handshake_done_) return;
                    guard->writer_.send(stat, st::transport::Lane::Interactive);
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
    // The clipboard port is host-lifetime and stores this callback; clear it before the
    // session disappears so a reconnect gap cannot call into a destroyed session.
    if (clipboard_ != nullptr) {
        clipboard_->setTextChangedCallback({});
        clipboard_->setImageChangedCallback({});
    }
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
    clipboard_text_enabled_ = text_enabled;
    clipboard_push_on_connect_ = push_on_connect;
    clipboard_image_enabled_ = image_enabled;
    clipboard_image_max_bytes_ =
        static_cast<std::size_t>(std::clamp(image_max_kb, 512, 4096)) * 1024;
}

void Session::pushClipboardNow() {
    if (closed_ || !handshake_done_ || clipboard_ == nullptr) return;
    const QPointer<Session> guard(this);
    clipboard_->readText([this, guard](std::optional<std::string> text) {
        if (!guard) return;
        if (text.has_value() && !text->empty()) {
            if (core_.isCoreThread()) {
                last_sent_text_.clear();
                handleLocalClipboardText(std::move(*text));
            } else {
                core_.post([this, guard, text = std::move(*text)]() mutable {
                    if (!guard) return;
                    last_sent_text_.clear();
                    handleLocalClipboardText(std::move(text));
                });
            }
            return;
        }
        guard->clipboard_->readImage([this, guard](std::optional<std::string> png) {
            if (!guard) return;
            if (!png.has_value() || png->empty()) {
                emit guard->clipboardPushFinished(false, QStringLiteral("当前剪贴板为空"));
                return;
            }
            if (core_.isCoreThread()) {
                last_sent_image_fingerprint_.clear();
                handleLocalClipboardImage(std::move(*png));
            } else {
                core_.post([this, guard, png = std::move(*png)]() mutable {
                    if (!guard) return;
                    last_sent_image_fingerprint_.clear();
                    handleLocalClipboardImage(std::move(png));
                });
            }
        });
    });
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
    pending_clipboard_.clear();
    pending_push_.reset();
    push_frames_.clear();
    push_index_ = 0;
    ++push_generation_;
    pushing_ = false;
    push_on_connect_done_ = false;
    pending_image_.reset();
    image_png_.clear();
    image_offset_ = 0;
    inflight_image_id_ = 0;
    ++image_generation_;
    image_pushing_ = false;
    clipboard_image_busy_ = false;
    peer_caps_ = 0;
    if (taskbar_ != nullptr) taskbar_->setSessionActive(false);
    if (folder_session_ != nullptr) folder_session_->setSessionActive(false);
    if (folder_sync_ != nullptr) folder_sync_->setSessionActive(false);
    if (tile_session_ != nullptr) tile_session_->reset();
    paste_id_ = 0;
    paste_rejected_id_ = 0;
    paste_buffer_.clear();
    paste_queue_.clear();
    paste_busy_ = false;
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
    if (writer_.send(*lan_info_, st::transport::Lane::Control) !=
        st::transport::SendStatus::Queued) {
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
        if (clipboard_ != nullptr && clipboard_push_on_connect_ && !push_on_connect_done_) {
            push_on_connect_done_ = true;
            qInfo() << "[session] clipboard: push current PC clipboard after connect";
            const QPointer<Session> guard(this);
            clipboard_->readText([this, guard](std::optional<std::string> text) {
                if (!guard) return;
                if (text.has_value()) {
                    if (core_.isCoreThread()) {
                        handleLocalClipboardText(std::move(*text));
                    } else {
                        core_.post([this, guard, text = std::move(*text)]() mutable {
                            if (!guard) return;
                            handleLocalClipboardText(std::move(text));
                        });
                    }
                    return;
                }
                // Text-first (same as .NET): fall back to an image when no text is present.
                guard->clipboard_->readImage([this, guard](std::optional<std::string> png) {
                    if (!guard || !png.has_value()) return;
                    if (core_.isCoreThread()) {
                        handleLocalClipboardImage(std::move(*png));
                    } else {
                        core_.post([this, guard, png = std::move(*png)]() mutable {
                            if (!guard) return;
                            handleLocalClipboardImage(std::move(png));
                        });
                    }
                });
            });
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
        onPhoneClipboardBytes(clipboard->data, clipboard->fin);
        return;
    }
    if (const auto* ack = std::get_if<st::protocol::ClipboardImageAck>(&message)) {
        onClipboardImageAck(ack->id, ack->result);
        return;
    }
    if (const auto* paste = std::get_if<st::protocol::ClipboardPaste>(&message)) {
        onPhoneClipboardPaste(*paste);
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
    ++push_generation_;
    pushing_ = false;
    pending_push_.reset();
    push_frames_.clear();
    pending_clipboard_.clear();
    ++image_generation_;
    image_pushing_ = false;
    clipboard_image_busy_ = false;
    pending_image_.reset();
    image_png_.clear();
    image_offset_ = 0;
    inflight_image_id_ = 0;
    peer_caps_ = 0;
    if (taskbar_ != nullptr) taskbar_->setSessionActive(false);
    if (folder_session_ != nullptr) folder_session_->setSessionActive(false);
    if (folder_sync_ != nullptr) folder_sync_->setSessionActive(false);
    if (tile_session_ != nullptr) tile_session_->reset();
    paste_id_ = 0;
    paste_rejected_id_ = 0;
    paste_buffer_.clear();
    paste_queue_.clear();
    paste_busy_ = false;
    const bool released = injector_.releaseAllAsync();
    qInfo() << "[session] totals: moves=" << moves_ << "buttons=" << buttons_
            << "keys=" << keys_ << "releaseAll=" << (released ? "queued" : "rejected");
    qInfo().noquote() << "[session] closed:" << reason;
    emit closed(reason);
}

void Session::onPhoneClipboardBytes(const std::vector<std::uint8_t>& data, bool fin) {
    pending_clipboard_.insert(pending_clipboard_.end(), data.begin(), data.end());
    if (pending_clipboard_.size() > kMaxClipboardTextBytes) {
        qWarning() << "[session] CLIPBOARD_SET exceeded 512KiB; dropping";
        pending_clipboard_.clear();
        return;
    }
    if (!fin) return;

    std::string text(reinterpret_cast<const char*>(pending_clipboard_.data()),
                     pending_clipboard_.size());
    pending_clipboard_.clear();
    last_from_phone_text_ = text;
    if (clipboard_ != nullptr) clipboard_->writeText(std::move(text));
    qInfo().noquote() << "[session] CLIPBOARD_SET ← phone ("
                      << QString::fromUtf8(last_from_phone_text_.data(),
                                           static_cast<qsizetype>(
                                               last_from_phone_text_.size()))
                             .size()
                      << "chars) → PC clipboard";
}

void Session::handleLocalClipboardText(std::string utf8) {
    if (closed_ || clipboard_ == nullptr) return;
    if (!clipboard_text_enabled_) {
        qInfo() << "[session] clipboard text disabled; skip push";
        return;
    }
    if (utf8.empty()) return;
    if (utf8.size() > kMaxClipboardTextBytes) {
        qWarning() << "[session] local clipboard text exceeds 512KiB; not pushed";
        return;
    }
    if (!last_from_phone_text_.empty() && utf8 == last_from_phone_text_) {
        qInfo() << "[session] clipboard change equals phone push; skip echo";
        return;
    }
    if (utf8 == last_sent_text_) return;

    pending_push_ = std::move(utf8);
    if (!pushing_) startClipboardPush();
}

void Session::startClipboardPush() {
    if (!pending_push_.has_value() || closed_) {
        pushing_ = false;
        return;
    }
    pushing_ = true;
    ++push_generation_;
    std::string text = std::move(*pending_push_);
    pending_push_.reset();
    last_sent_text_ = text;
    emit clipboardPushStarted(QStringLiteral("文本"),
                              static_cast<int>(text.size()));
    push_frames_ = st::protocol::split_text(text, kClipboardPayload);
    push_index_ = 0;
    qInfo().noquote() << "[session] PC clipboard → CLIPBOARD_SET ("
                      << QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()))
                             .size()
                      << "chars," << push_frames_.size() << "frames)";
    sendClipboardFrame(push_generation_);
}

void Session::sendClipboardFrame(std::uint64_t generation) {
    if (closed_ || generation != push_generation_ || !pushing_) return;
    if (push_index_ >= push_frames_.size()) {
        pushing_ = false;
        emit clipboardPushFinished(true, QStringLiteral("已发送 %1 帧")
                                             .arg(push_frames_.size()));
        if (pending_push_.has_value()) startClipboardPush();
        return;
    }

    const bool fin = push_index_ + 1 == push_frames_.size();
    st::protocol::ClipboardSet message{fin, push_frames_[push_index_]};
    const auto status = writer_.send(
        message, st::transport::Lane::Interactive,
        [this, generation](st::transport::WriteStatus written) {
            core_.post([this, generation, written]() {
                if (closed_ || generation != push_generation_) return;
                if (written == st::transport::WriteStatus::Ok) {
                    ++push_index_;
                    sendClipboardFrame(generation);
                    return;
                }
                qWarning() << "[session] clipboard push aborted:"
                           << static_cast<int>(written);
                emit clipboardPushFinished(false, QStringLiteral("链路写入失败"));
                ++push_generation_;
                pushing_ = false;
                push_frames_.clear();
                pending_push_.reset();
            });
        });

    if (status == st::transport::SendStatus::Queued) return;
    if (status == st::transport::SendStatus::Busy ||
        status == st::transport::SendStatus::Backpressured) {
        core_.postAfter(kClipboardRetryDelay,
                        [this, generation]() { sendClipboardFrame(generation); });
        return;
    }
    qWarning() << "[session] clipboard push failed: status=" << static_cast<int>(status);
    emit clipboardPushFinished(false, QStringLiteral("发送队列已满"));
    ++push_generation_;
    pushing_ = false;
    push_frames_.clear();
    pending_push_.reset();
}

void Session::handleLocalClipboardImage(std::string png) {
    if (closed_ || clipboard_ == nullptr || png.empty()) return;
    if (!clipboard_image_enabled_) {
        qInfo() << "[session] clipboard images disabled; skip push";
        return;
    }
    if (!(peer_caps_ & st::protocol::caps::ClipboardImage)) {
        qInfo() << "[session] peer lacks CLIPBOARD_IMAGE caps; skip push";
        return;
    }
    if (png.size() > clipboard_image_max_bytes_) {
        qWarning() << "[session] clipboard image" << png.size() << "B exceeds local limit"
                   << clipboard_image_max_bytes_ << "B; skip push";
        return;
    }
    if (png.size() > st::protocol::clipboard_image::MaxTotalBytes) {
        qWarning() << "[session] clipboard image exceeds protocol 4MiB; skip push";
        return;
    }
    const std::string fingerprint = image_fingerprint(png);
    if (!last_from_phone_image_fingerprint_.empty() &&
        fingerprint == last_from_phone_image_fingerprint_) {
        qInfo() << "[session] clipboard image equals phone push; skip echo";
        return;
    }
    if (fingerprint == last_sent_image_fingerprint_) return;

    pending_image_ = std::move(png);
    if (!image_pushing_) startClipboardImagePush();
}

void Session::startClipboardImagePush() {
    if (!pending_image_.has_value() || closed_) {
        image_pushing_ = false;
        setClipboardImageBusy(false);
        return;
    }
    image_png_ = std::move(*pending_image_);
    pending_image_.reset();
    if (!(peer_caps_ & st::protocol::caps::ClipboardImage) ||
        image_png_.size() > clipboard_image_max_bytes_ ||
        image_png_.size() > st::protocol::clipboard_image::MaxTotalBytes) {
        image_png_.clear();
        image_pushing_ = false;
        setClipboardImageBusy(false);
        return;
    }
    if (++image_id_ == 0) image_id_ = 1;
    inflight_image_id_ = image_id_;
    last_sent_image_fingerprint_ = image_fingerprint(image_png_);
    image_offset_ = 0;
    image_pushing_ = true;
    setClipboardImageBusy(true);
    ++image_generation_;
    qInfo() << "[session] PC clipboard image → CLIPBOARD_IMAGE id=" << image_id_
            << "bytes=" << image_png_.size();
    emit clipboardPushStarted(QStringLiteral("图片"), static_cast<int>(image_png_.size()));
    sendClipboardImageFrame(image_generation_);
}

void Session::sendClipboardImageFrame(std::uint64_t generation) {
    if (closed_ || generation != image_generation_ || !image_pushing_) return;
    if (image_offset_ >= image_png_.size()) {
        image_pushing_ = false;
        image_png_.clear();
        if (pending_image_.has_value()) {
            startClipboardImagePush();
        } else {
            setClipboardImageBusy(false);
        }
        return;
    }

    const std::size_t remaining = image_png_.size() - image_offset_;
    const std::size_t chunk = std::min(
        remaining, st::protocol::clipboard_image::MaxChunkDataBytes);
    const bool fin = chunk == remaining;
    st::protocol::ClipboardImage message;
    message.id = image_id_;
    message.total = static_cast<std::uint32_t>(image_png_.size());
    message.fin = fin;
    message.data.assign(
        reinterpret_cast<const std::uint8_t*>(image_png_.data() + image_offset_),
        reinterpret_cast<const std::uint8_t*>(image_png_.data() + image_offset_ + chunk));

    const auto status = writer_.send(
        message, st::transport::Lane::Interactive,
        [this, generation, chunk](st::transport::WriteStatus written) {
            core_.post([this, generation, chunk, written]() {
                if (closed_ || generation != image_generation_) return;
                if (written == st::transport::WriteStatus::Ok) {
                    image_offset_ += chunk;
                    sendClipboardImageFrame(generation);
                    return;
                }
                qWarning() << "[session] clipboard image push aborted:"
                           << static_cast<int>(written);
                ++image_generation_;
                image_pushing_ = false;
                image_png_.clear();
                pending_image_.reset();
                inflight_image_id_ = 0;
                setClipboardImageBusy(false);
                emit clipboardPushFinished(false, QStringLiteral("链路写入失败"));
            });
        });
    if (status == st::transport::SendStatus::Queued) return;
    if (status == st::transport::SendStatus::Busy ||
        status == st::transport::SendStatus::Backpressured) {
        core_.postAfter(kClipboardRetryDelay,
                        [this, generation]() { sendClipboardImageFrame(generation); });
        return;
    }
    qWarning() << "[session] clipboard image push failed: status=" << static_cast<int>(status);
    ++image_generation_;
    image_pushing_ = false;
    image_png_.clear();
    pending_image_.reset();
    inflight_image_id_ = 0;
    setClipboardImageBusy(false);
    emit clipboardPushFinished(false, QStringLiteral("发送队列已满"));
}

void Session::onClipboardImageAck(std::uint32_t id, std::uint8_t result) {
    if (id != inflight_image_id_) {
        qInfo() << "[session] CLIPBOARD_IMAGE_ACK for stale id=" << id;
        return;
    }
    inflight_image_id_ = 0;
    qInfo() << "[session] CLIPBOARD_IMAGE_ACK id=" << id << "result=" << result;
    if (result == 0) {
        emit clipboardPushFinished(true, QStringLiteral("图片已送达"));
    } else {
        emit clipboardPushFinished(
            false, QStringLiteral("图片接收失败 result=%1").arg(result));
    }
}

void Session::onPhoneClipboardPaste(const st::protocol::ClipboardPaste& message) {
    if (message.id == paste_rejected_id_) return;
    if (paste_id_ != 0 && message.id != paste_id_) {
        if (!paste_buffer_.empty()) {
            qWarning() << "[session] CLIPBOARD_PASTE id=" << paste_id_
                       << "superseded by id=" << message.id;
            paste_buffer_.clear();
            ackPaste(paste_id_, st::protocol::clipboard_paste::result::Superseded);
        }
        paste_id_ = 0;
    }
    if (message.id != paste_id_) {
        paste_id_ = message.id;
        paste_kind_ = message.kind;
        paste_total_ = message.total;
        paste_buffer_.clear();
        const bool kind_ok = st::protocol::clipboard_paste::is_valid_kind(message.kind);
        const bool total_ok =
            kind_ok && message.total >= 1 &&
            message.total <= st::protocol::clipboard_paste::max_total_for(message.kind);
        if (!total_ok) {
            qWarning() << "[session] CLIPBOARD_PASTE id=" << message.id
                       << "invalid kind/total" << message.kind << message.total;
            paste_rejected_id_ = message.id;
            paste_id_ = 0;
            paste_buffer_.clear();
            ackPaste(message.id, st::protocol::clipboard_paste::result::Dropped);
            return;
        }
    } else if (message.kind != paste_kind_ || message.total != paste_total_) {
        qWarning() << "[session] CLIPBOARD_PASTE id=" << message.id
                   << "kind/total changed; dropping";
        const auto id = paste_id_;
        paste_id_ = 0;
        paste_buffer_.clear();
        paste_rejected_id_ = id;
        ackPaste(id, st::protocol::clipboard_paste::result::Dropped);
        return;
    }

    paste_buffer_.insert(paste_buffer_.end(), message.data.begin(), message.data.end());
    if (paste_buffer_.size() > paste_total_) {
        qWarning() << "[session] CLIPBOARD_PASTE id=" << message.id
                   << "overflows total; dropping";
        const auto id = paste_id_;
        paste_id_ = 0;
        paste_buffer_.clear();
        paste_rejected_id_ = id;
        ackPaste(id, st::protocol::clipboard_paste::result::Dropped);
        return;
    }
    if (!message.fin) return;

    const auto id = paste_id_;
    const auto kind = paste_kind_;
    if (paste_buffer_.size() != paste_total_) {
        qWarning() << "[session] CLIPBOARD_PASTE id=" << id << "length mismatch";
        paste_id_ = 0;
        paste_buffer_.clear();
        ackPaste(id, st::protocol::clipboard_paste::result::Dropped);
        return;
    }
    std::string data(reinterpret_cast<const char*>(paste_buffer_.data()),
                     paste_buffer_.size());
    paste_id_ = 0;
    paste_buffer_.clear();
    qInfo() << "[session] CLIPBOARD_PASTE id=" << id
            << "kind=" << static_cast<int>(kind) << "bytes=" << data.size();
    paste_queue_.push_back(PasteJob{id, kind, std::move(data)});
    if (!paste_busy_) startNextPaste();
}

void Session::startNextPaste() {
    if (paste_busy_ || paste_queue_.empty() || closed_) return;
    paste_busy_ = true;
    PasteJob job = std::move(paste_queue_.front());
    paste_queue_.pop_front();
    applyPaste(std::move(job));
}

void Session::applyPaste(PasteJob job) {
    if (clipboard_ == nullptr) {
        paste_busy_ = false;
        ackPaste(job.id, st::protocol::clipboard_paste::result::WriteFailed);
        startNextPaste();
        return;
    }

    const auto id = job.id;
    const auto kind = job.kind;
    auto finish = [this, id, kind](bool ok) {
        if (ok) {
            injector_.tapKey(0x56, st::protocol::key_mods::Ctrl, 30);  // Ctrl+V
            ackPaste(id, st::protocol::clipboard_paste::result::Ok);
        } else {
            ackPaste(id, kind == st::protocol::clipboard_paste::KindImage
                             ? st::protocol::clipboard_paste::result::DecodeFailed
                             : st::protocol::clipboard_paste::result::WriteFailed);
        }
        paste_busy_ = false;
        startNextPaste();
    };

    if (kind == st::protocol::clipboard_paste::KindText) {
        last_from_phone_text_ = job.data;
        clipboard_->writeText(std::move(job.data), [this, finish = std::move(finish)](
                                                       bool ok) mutable {
            if (core_.isCoreThread()) {
                finish(ok);
            } else {
                core_.post([this, finish = std::move(finish), ok]() mutable {
                    finish(ok);
                });
            }
        });
        return;
    }

    if (kind == st::protocol::clipboard_paste::KindImage) {
        last_from_phone_image_fingerprint_ = image_fingerprint(job.data);
        clipboard_->writeImage(std::move(job.data), [this, finish = std::move(finish)](
                                                        bool ok) mutable {
            if (core_.isCoreThread()) {
                finish(ok);
            } else {
                core_.post([this, finish = std::move(finish), ok]() mutable {
                    finish(ok);
                });
            }
        });
        return;
    }

    paste_busy_ = false;
    ackPaste(id, st::protocol::clipboard_paste::result::Dropped);
    startNextPaste();
}

void Session::ackPaste(std::uint32_t id, std::uint8_t result) {
    sendControl(st::protocol::ClipboardPasteAck{id, result});
    qInfo() << "[session] CLIPBOARD_PASTE_ACK id=" << id << "result=" << result;
    emit clipboardPasteApplied(id, paste_kind_, result);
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
        const auto status = writer_.send(icon, st::transport::Lane::Interactive);
        if (status != st::transport::SendStatus::Queued) {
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
                           clipboard_image_busy_;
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
    const auto status = writer_.send(cfg, st::transport::Lane::Control);
    if (status == st::transport::SendStatus::Queued) {
        audio_cfg_sent_ = true;
        return;
    }
    if ((status == st::transport::SendStatus::Busy ||
         status == st::transport::SendStatus::Backpressured) &&
        attempt < 5) {
        core_.postAfter(kClipboardRetryDelay, [this, info = std::move(info), attempt]() mutable {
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
    const auto status = writer_.send(message, st::transport::Lane::Interactive);
    if (status == st::transport::SendStatus::Queued) {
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
                           clipboard_image_busy_;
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

void Session::setClipboardImageBusy(bool busy) {
    if (clipboard_image_busy_ == busy) return;
    clipboard_image_busy_ = busy;
    updateAudioSuspend();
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
    const auto status = writer_.send(
        message, st::transport::Lane::Interactive,
        [this, completion = std::move(completion)](st::transport::WriteStatus written) {
            core_.post([completion = std::move(completion), written]() {
                if (completion) {
                    completion(written == st::transport::WriteStatus::Ok);
                }
            });
        });
    return status == st::transport::SendStatus::Queued;
}

void Session::sendControl(const st::protocol::Message& message, int attempt) {
    const auto status = writer_.send(message, st::transport::Lane::Control);
    if (status == st::transport::SendStatus::Queued) return;
    if (status == st::transport::SendStatus::Backpressured && !closed_ && attempt < 5) {
        core_.postAfter(kControlRetryDelay, [this, message, attempt]() {
            if (!closed_) sendControl(message, attempt + 1);
        });
        return;
    }
    qWarning() << "[session] control send failed:" << static_cast<int>(status);
}

}  // namespace st::domain