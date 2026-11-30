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
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "st/domain/config/hotkey_map.h"
#include "st/domain/core_executor.h"
#include "st/domain/attachments/attachment_transfer_service.h"
#include "st/domain/folders/folder_session.h"
#include "st/domain/folders/folder_sync_session.h"
#include "st/domain/inject_worker.h"
#include "st/domain/messages/chat_session_bridge.h"
#include "st/domain/messages/message_repository.h"
#include "st/domain/messages/message_service.h"
#include "st/domain/ports/i_clipboard_port.h"
#include "st/domain/ports/i_audio_stream_port.h"
#include "st/domain/ports/i_message_sender.h"
#include "st/domain/ports/i_mic_stream_port.h"
#include "st/domain/ports/i_gamepad.h"
#include "st/domain/ports/i_taskbar_port.h"
#include "st/domain/tiles/tile_session.h"
#include "st/protocol/constants.h"
#include "st/protocol/messages.h"

namespace st::domain {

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

    void setMoveScale(double scale);
    [[nodiscard]] double moveScale() const noexcept { return move_scale_; }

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
    void start(const QString& local_name = QStringLiteral("SimpleTouch.PC"),
               std::uint32_t caps = 0);

    // Core thread: one decoded frame from the RX bridge.
    void handleFrame(st::protocol::ParsedFrame frame);

    // Core thread: link closed for any reason (transport error/disconnect/peer BYE).
    void handleDisconnected(const QString& reason);

    // Core thread: replace the LAN endpoint advertised over Bluetooth. Sent after the
    // handshake (if the peer declares caps.LAN) and on every LAN_INFO_REQ.
    void updateLanInfo(std::optional<st::protocol::LanInfo> info);

    // Core thread: local shutdown; sends BYE and releases held input. Idempotent.
    void stop(std::uint8_t bye_reason = st::protocol::bye_reason::Normal);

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
    void clipboardPushStarted(QString kind, int bytes);
    void clipboardPushFinished(bool ok, QString detail);
    void clipboardPasteApplied(quint32 id, quint8 kind, quint8 result);

private:
    void finish(const QString& reason);
    void sendControl(const st::protocol::Message& message, int attempt = 0);
    void sendLanInfo();
    void armHeartbeat();

    // Clipboard sync (M2 text only). All on the core thread.
    void onPhoneClipboardBytes(const std::vector<std::uint8_t>& data, bool fin);
    void handleLocalClipboardText(std::string utf8);
    void startClipboardPush();
    void sendClipboardFrame(std::uint64_t generation);

    // Clipboard images (M4): PC→phone CLIPBOARD_IMAGE + ACK, latest-wins.
    void handleLocalClipboardImage(std::string png);
    void startClipboardImagePush();
    void sendClipboardImageFrame(std::uint64_t generation);
    void onClipboardImageAck(std::uint32_t id, std::uint8_t result);

    // Quick paste (M4): CLIPBOARD_PASTE → write clipboard → Ctrl+V → ACK.
    struct PasteJob {
        std::uint32_t id = 0;
        std::uint8_t kind = 0;
        std::string data;
    };
    void onPhoneClipboardPaste(const st::protocol::ClipboardPaste& message);
    void startNextPaste();
    void applyPaste(PasteJob job);
    void ackPaste(std::uint32_t id, std::uint8_t result);

    // Taskbar mirror (M4).
    void handleTaskbarSnapshot(std::vector<TaskbarItem> items);
    void handleTaskbarIcon(std::string icon_id, std::optional<std::string> png);

    // Audio mirror (M5): AUDIO_REQ/CFG/DATA/STOP and bulk-transfer suspension.
    void handleAudioRequest(bool on);
    void handleAudioConfig(AudioStreamInfo info);
    void handleAudioFrame(std::string aac);
    void handleAudioFailed(std::string error);
    void updateAudioSuspend();
    void setClipboardImageBusy(bool busy);
    void sendAudioStop(std::uint8_t reason);
    void sendAudioConfig(AudioStreamInfo info, int attempt = 0);
    void resetAudioState();

    // Microphone uplink (M5-4): MIC_REQ/CFG/DATA/STAT/STOP.
    void handleMicRequest(bool on);
    void handleMicConfig(const st::protocol::MicCfg& config);
    void handleMicData(const st::protocol::MicData& data);
    void handleMicStop(std::uint8_t reason, std::string error);
    void resetMicState();

    // Completion-driven file data send; false = enqueue failed, caller retries.
    bool sendFileData(const st::protocol::Message& message,
                      std::function<void(bool)> completion);

    void handleAttachmentEvent(const AttachmentEvent& event);

    CoreExecutor& core_;
    IMessageSender& sender_;
    InjectWorker& injector_;
    const HotkeyMap* hotkeys_;      // owned by the host; outlives the session
    IClipboardPort* clipboard_;     // owned by the host; outlives the session
    const IGamepad* gamepad_;       // owned by the host; outlives the session
    ITaskbarPort* taskbar_;         // owned by the host; outlives the session
    IAudioStreamPort* audio_;       // owned by the host; outlives the session
    IMicStreamPort* mic_;           // owned by the host; outlives the session
    std::vector<std::uint8_t> pending_text_;
    double move_scale_ = 1.0;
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
    std::optional<st::protocol::LanInfo> lan_info_;
    std::vector<std::uint8_t> pending_clipboard_;
    std::string last_from_phone_text_;
    std::string last_sent_text_;
    bool clipboard_text_enabled_ = true;
    bool clipboard_push_on_connect_ = true;
    std::optional<std::string> pending_push_;
    std::vector<std::vector<std::uint8_t>> push_frames_;
    std::size_t push_index_ = 0;
    std::uint64_t push_generation_ = 0;
    bool pushing_ = false;
    bool push_on_connect_done_ = false;

    std::optional<std::string> pending_image_;
    std::string image_png_;
    std::size_t image_offset_ = 0;
    std::uint32_t image_id_ = 0;
    std::uint32_t inflight_image_id_ = 0;
    std::uint64_t image_generation_ = 0;
    bool image_pushing_ = false;
    bool clipboard_image_busy_ = false;
    bool clipboard_image_enabled_ = true;
    std::size_t clipboard_image_max_bytes_ = 2u * 1024u * 1024u;
    std::string last_sent_image_fingerprint_;
    std::string last_from_phone_image_fingerprint_;

    std::uint32_t paste_id_ = 0;
    std::uint8_t paste_kind_ = 0;
    std::uint32_t paste_total_ = 0;
    std::uint32_t paste_rejected_id_ = 0;
    std::vector<std::uint8_t> paste_buffer_;
    std::deque<PasteJob> paste_queue_;
    bool paste_busy_ = false;

    std::unique_ptr<AttachmentTransferService> attachments_;
    std::unique_ptr<MessageService> messages_;
    std::unique_ptr<ChatSessionBridge> chat_;
    std::unique_ptr<FolderSession> folder_session_;
    std::unique_ptr<FolderSyncSession> folder_sync_;
    std::unique_ptr<TileSession> tile_session_;
    QString peer_key_;
    QString peer_name_;
    QString file_save_dir_;

    bool audio_requested_ = false;
    bool audio_running_ = false;
    bool audio_starting_ = false;
    bool audio_suspended_ = false;
    bool audio_cfg_sent_ = false;
    std::uint64_t audio_frames_ = 0;
    std::uint64_t audio_dropped_ = 0;
    bool mic_requested_ = false;
};

}  // namespace st::domain