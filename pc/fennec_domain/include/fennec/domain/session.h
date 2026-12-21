// Protocol session state machine (M1 slice: handshake + input + text).
//
// Threading contract (plan v2 §4.1): every method except the constructor/accessors runs
// on the CoreExecutor thread. Transport callbacks are bridged by the host into
// handleFrame()/handleDisconnected(); nothing here touches a socket or blocks on I/O.
// Sends go through the domain IMessageSender port (host adapts QoS FrameWriter); input
// goes to InjectWorker.
#pragma once

#include <QObject>
#include <QString>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/audio/audio_session.h"
#include "fennec/domain/frame_router.h"
#include "fennec/domain/input/input_session.h"
#include "fennec/domain/taskbar/taskbar_session.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/attachments/attachment_transfer_service.h"
#include "fennec/domain/folders/folder_session.h"
#include "fennec/domain/folders/folder_sync_session.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/messages/chat_session_bridge.h"
#include "fennec/domain/messages/message_repository.h"
#include "fennec/domain/messages/message_service.h"
#include "fennec/domain/ports/i_clipboard_port.h"
#include "fennec/domain/ports/i_clipboard_table_link.h"
#include "fennec/domain/ports/i_audio_stream_port.h"
#include "fennec/domain/ports/i_message_sender.h"
#include "fennec/domain/ports/i_mic_stream_port.h"
#include "fennec/domain/ports/i_gamepad.h"
#include "fennec/domain/ports/i_taskbar_port.h"
#include "fennec/domain/tiles/tile_session.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

class Session : public QObject {
    Q_OBJECT

public:
    Session(CoreExecutor& core, IMessageSender& sender, InjectWorker& injector,
            const HotkeyMap* hotkeys = nullptr, IClipboardPort* clipboard = nullptr,
            const IGamepad* gamepad = nullptr, ITaskbarPort* taskbar = nullptr,
            IAudioStreamPort* audio = nullptr, IMicStreamPort* mic = nullptr,
            FolderHost folder_host = {}, MessageRepository* message_repository = nullptr,
            TileHost tile_host = {}, QObject* parent = nullptr);
    ~Session() override;

    void setClipboardTableLink(IClipboardTableLink* link) { clipboard_table_link_ = link; }
    void setMoveScale(double scale);
    [[nodiscard]] double moveScale() const noexcept;

    // Core thread: stable conversation identity (BT address / LAN pcId) and fallback name.
    // Must be set before start(); the HELLO name refines the display name.
    void setPeerIdentity(const QString& peer_key, const QString& peer_name = {});

    // Core thread: PC→phone file send (host UI/folder). False when busy or not connected.
    bool sendFile(const QString& path);
    bool sendChatAttachment(const QString& path, const QString& caption = {},
                            QString* error = nullptr);
    bool sendChatText(const QString& text, QString* error = nullptr);
    void cancelFileTransfer();
    void setFileSaveDirectory(const QString& directory);
    void setClipboardSettings(bool text_enabled, bool push_on_connect, bool image_enabled,
                              int image_max_kb);
    // Core thread: force-push the current PC clipboard (reads text first, then image).
    void pushClipboardNow();
    // Core thread: shared-folder settings changed; resend FOLDER_SYNC when connected.
    void notifyFolderRootsChanged();
    // Core thread: a watched root changed on disk; forwards the path to the sync session.
    void notifyFolderRootsChanged(const QString& changed_path);
    // Core thread: PC tile layout saved; resend TILE_SYNC when the phone is connected.
    void notifyTilesChanged();

    // Core thread: link is connected; sends HELLO and arms the 5s handshake timeout.
    void start(const QString& local_name = QStringLiteral("FennecTools.PC"),
               std::uint32_t caps = 0);

    // Core thread: one decoded frame from the RX bridge.
    void handleFrame(fennec::protocol::ParsedFrame frame);

    // Core thread: link closed for any reason (transport error/disconnect/peer BYE).
    void handleDisconnected(const QString& reason);

    // Core thread: replace the LAN endpoint advertised over Bluetooth. Sent after the
    // handshake (if the peer declares caps.LAN) and on every LAN_INFO_REQ.
    void updateLanInfo(std::optional<fennec::protocol::LanInfo> info);

    // Core thread: local shutdown; sends BYE and releases held input. Idempotent.
    void stop(std::uint8_t bye_reason = fennec::protocol::bye_reason::Normal);

    // Core thread: LAN keepalive. PC sends PING every interval and closes the session
    // when no inbound frame arrives for timeout. Configure before start().
    void setHeartbeat(bool enabled,
                      std::chrono::milliseconds interval = std::chrono::milliseconds(5000),
                      std::chrono::milliseconds timeout = std::chrono::milliseconds(15000));

    [[nodiscard]] bool handshakeDone() const noexcept { return handshake_done_; }
    [[nodiscard]] bool isClosed() const noexcept { return closed_; }

signals:
    void handshakeCompleted(QString peer_name, std::uint16_t version, std::uint32_t caps);
    void closed(QString reason);
    void fileTransferProgress(QString direction, QString name, qint64 bytes_done,
                              qint64 total_bytes, int state, QString error);
    void chatChanged(QString peer_key);
    void chatAttachmentProgress(QString peer_key, quint64 message_id, qint64 bytes_done,
                                qint64 total_bytes);
    void clipboardPushStarted(QString kind, int bytes);
    void clipboardPushFinished(bool ok, QString detail);
    void clipboardPasteApplied(quint32 id, quint8 kind, quint8 result);

private:
    void finish(const QString& reason);
    void sendControl(const fennec::protocol::Message& message, int attempt = 0);
    void sendLanInfo();
    void armHeartbeat();

    // Frame routing: one handler per Message alternative, dispatched by variant index.
    // installFrameHandlers only wires feature groups; the handlers live in
    // src/session/handlers_*.cpp.
    void installFrameHandlers();
    void registerSystemHandlers();
    void registerInputHandlers();
    void registerChatHandlers();
    void registerFolderHandlers();
    void registerAudioHandlers();
    void registerClipboardHandlers();
    void registerTaskbarTileHandlers();
    FrameRouter frame_router_;

    // Clipboard tables (v3) are host-lifetime; Session forwards 0x80-0x8E here.
    // Taskbar mirror (M4) lives in TaskbarSession.
    // Audio mirror (M5) and microphone uplink live in AudioSession.

    // Completion-driven file data send; false = enqueue failed, caller retries.
    bool sendFileData(const fennec::protocol::Message& message,
                      std::function<void(bool)> completion);

    void handleAttachmentEvent(const AttachmentEvent& event);

    CoreExecutor& core_;
    IMessageSender& sender_;
    CoreExecutor::TimerId handshake_timer_ = 0;
    CoreExecutor::TimerId heartbeat_timer_ = 0;
    bool heartbeat_enabled_ = false;
    std::chrono::milliseconds heartbeat_interval_{5000};
    std::chrono::milliseconds heartbeat_timeout_{15000};
    std::chrono::steady_clock::time_point last_inbound_{};
    bool started_ = false;
    bool handshake_done_ = false;
    bool closed_ = true;
    std::uint64_t moves_ = 0;
    std::uint64_t buttons_ = 0;
    std::uint64_t keys_ = 0;
    std::uint64_t gamepad_axes_ = 0;

    std::uint32_t peer_caps_ = 0;
    IClipboardTableLink* clipboard_table_link_ = nullptr;
    std::optional<fennec::protocol::LanInfo> lan_info_;

    std::unique_ptr<InputSession> input_session_;
    std::unique_ptr<TaskbarSession> taskbar_session_;
    std::unique_ptr<AudioSession> audio_session_;

    std::unique_ptr<AttachmentTransferService> attachments_;
    std::unique_ptr<MessageService> messages_;
    std::unique_ptr<ChatSessionBridge> chat_;
    std::unique_ptr<FolderSession> folder_session_;
    std::unique_ptr<FolderSyncSession> folder_sync_;
    std::unique_ptr<TileSession> tile_session_;
    QString peer_key_;
    QString peer_name_;
    QString file_save_dir_;
};

}  // namespace fennec::domain