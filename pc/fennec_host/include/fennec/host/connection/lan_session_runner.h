// LAN session runner: owns the FrameWriter + Session for one authenticated TcpTransport.
// The transport belongs to the LAN server thread; this object lives on the host thread
// and bridges frames into the CoreExecutor.
#pragma once

#include <QObject>
#include <QString>

#include <cstdint>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/folders/folder_session.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/ports/i_clipboard_port.h"
#include "fennec/domain/ports/i_clipboard_table_link.h"
#include "fennec/domain/ports/i_audio_stream_port.h"
#include "fennec/domain/ports/i_mic_stream_port.h"
#include "fennec/domain/ports/i_gamepad.h"
#include "fennec/domain/ports/i_taskbar_port.h"
#include "fennec/domain/tiles/tile_session.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"
#include "fennec/transport/frame_writer.h"

namespace fennec::transport {
class TcpTransport;
}

namespace fennec::domain {
class MessageRepository;
class Session;
}

namespace fennec::host {

class FrameWriterSender;

class LanSessionRunner : public QObject {
    Q_OBJECT

public:
    LanSessionRunner(fennec::domain::CoreExecutor& core, fennec::domain::InjectWorker& injection,
                     const fennec::domain::HotkeyMap& hotkeys,
                     fennec::domain::IClipboardPort* clipboard,
                     fennec::domain::IClipboardTableLink* clipboard_tables,
                     const fennec::domain::IGamepad* gamepad,
                     fennec::domain::ITaskbarPort* taskbar = nullptr,
                     fennec::domain::IAudioStreamPort* audio = nullptr,
                     fennec::domain::IMicStreamPort* mic = nullptr,
                     fennec::domain::FolderHost folder_host = {},
                     std::function<void(fennec::transport::TcpTransport*)> dispose_transport = {},
                     fennec::domain::MessageRepository* messages = nullptr,
                     fennec::domain::TileHost tile_host = {}, QObject* parent = nullptr);
    ~LanSessionRunner() override;

    LanSessionRunner(const LanSessionRunner&) = delete;
    LanSessionRunner& operator=(const LanSessionRunner&) = delete;

    // Starts the session on an authenticated transport. Returns false when the
    // transport could not be opened or a session is already active.
    bool start(fennec::transport::TcpTransport* transport, QString device_id,
               QString device_name, double move_scale);

    // Graceful local stop (BYE). Safe to call more than once.
    void stop(std::uint8_t bye_reason = fennec::protocol::bye_reason::Normal);

    // UI commands (host thread): stored and applied to the current session.
    void setClipboardSettings(bool text_enabled, bool push_on_connect, bool image_enabled,
                              int image_max_kb);
    void setFileSaveDirectory(const QString& directory);
    void pushClipboardNow();
    void sendFile(const QString& path);
    bool sendChatText(const QString& text, QString* error = nullptr);
    bool sendChatAttachment(const QString& path, const QString& caption,
                            QString* error = nullptr);
    [[nodiscard]] QString peerKey() const {
        return device_id_.isEmpty() ? QString() : QStringLiteral("lan:") + device_id_;
    }
    void cancelFileTransfer();
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void notifyTilesChanged();

    [[nodiscard]] bool isActive() const { return active_; }
    [[nodiscard]] QString deviceId() const { return device_id_; }
    [[nodiscard]] QString deviceName() const { return device_name_; }
    [[nodiscard]] fennec::transport::FrameWriterStats writerStats() const;

signals:
    void connected(QString peer, std::uint16_t version, std::uint32_t caps);
    void closed(QString reason);
    void fileTransferProgress(QString direction, QString name, qint64 bytes_done,
                              qint64 total_bytes, int state, QString error);
    void clipboardPushStarted(QString kind, int bytes);
    void clipboardPushFinished(bool ok, QString detail);
    void clipboardPasteApplied(quint32 id, quint8 kind, quint8 result);
    void chatChanged(QString peer_key);
    void chatAttachmentProgress(QString peer_key, quint64 message_id, qint64 bytes_done,
                                qint64 total_bytes);

private:
    void onFrame(fennec::protocol::ParsedFrame frame);
    void onHandshake(const QString& peer, std::uint16_t version, std::uint32_t caps);
    void onSessionClosed(const QString& reason);
    void scheduleEnd(const QString& reason);
    void runEnd(const QString& reason);
    void finalize(bool graceful, const QString& reason, std::uint8_t bye_reason,
                  bool notify = true);

    fennec::domain::CoreExecutor& core_;
    fennec::domain::InjectWorker& injection_;
    const fennec::domain::HotkeyMap& hotkeys_;
    fennec::domain::IClipboardPort* clipboard_;
    fennec::domain::IClipboardTableLink* clipboard_tables_;
    const fennec::domain::IGamepad* gamepad_;
    fennec::domain::ITaskbarPort* taskbar_;
    fennec::domain::IAudioStreamPort* audio_;
    fennec::domain::IMicStreamPort* mic_;
    fennec::domain::FolderHost folder_host_;
    fennec::domain::MessageRepository* messages_ = nullptr;
    fennec::domain::TileHost tile_host_;

    fennec::transport::TcpTransport* transport_ = nullptr;
    std::function<void(fennec::transport::TcpTransport*)> dispose_transport_;
    std::unique_ptr<fennec::transport::FrameWriter> writer_;
    std::unique_ptr<FrameWriterSender> sender_;
    std::unique_ptr<fennec::domain::Session> session_;
    std::vector<fennec::protocol::ParsedFrame> pending_frames_;
    QString device_id_;
    QString device_name_;
    bool clipboard_text_enabled_ = true;
    bool clipboard_push_on_connect_ = true;
    bool clipboard_image_enabled_ = true;
    int clipboard_image_max_kb_ = 2048;
    QString file_save_dir_;
    std::uint64_t generation_ = 0;
    std::atomic<bool> chat_ready_{false};
    bool active_ = false;
    bool starting_ = false;
    bool session_started_ = false;
    bool end_scheduled_ = false;
    bool finalizing_ = false;
    QString pending_end_reason_;
};

}  // namespace fennec::host