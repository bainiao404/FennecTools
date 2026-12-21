// Shared link-scoped assembly for RFCOMM (LinkRunner) and LAN (LanSessionRunner):
// dependency bundle, FrameWriter/FrameWriterSender/Session ownership, and the
// UI command facade that posts into the core thread with a generation guard.
#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/folders/folder_session.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/ports/i_audio_stream_port.h"
#include "fennec/domain/ports/i_clipboard_port.h"
#include "fennec/domain/ports/i_clipboard_table_link.h"
#include "fennec/domain/ports/i_gamepad.h"
#include "fennec/domain/ports/i_mic_stream_port.h"
#include "fennec/domain/ports/i_taskbar_port.h"
#include "fennec/domain/tiles/tile_session.h"
#include "fennec/protocol/messages.h"

namespace fennec::transport {
class FrameWriter;
class IFrameSink;
}  // namespace fennec::transport

namespace fennec::domain {
class MessageRepository;
class Session;
}  // namespace fennec::domain

namespace fennec::host {

class FrameWriterSender;

class SessionRunnerBase : public QObject {
    Q_OBJECT

public:
    SessionRunnerBase(fennec::domain::CoreExecutor& core,
                      fennec::domain::InjectWorker& injection,
                      const fennec::domain::HotkeyMap& hotkeys,
                      fennec::domain::IClipboardPort* clipboard,
                      fennec::domain::IClipboardTableLink* clipboard_tables,
                      const fennec::domain::IGamepad* gamepad,
                      fennec::domain::ITaskbarPort* taskbar,
                      fennec::domain::IAudioStreamPort* audio,
                      fennec::domain::IMicStreamPort* mic,
                      fennec::domain::FolderHost folder_host,
                      fennec::domain::MessageRepository* messages,
                      fennec::domain::TileHost tile_host,
                      QObject* parent = nullptr);
    ~SessionRunnerBase() override;

    SessionRunnerBase(const SessionRunnerBase&) = delete;
    SessionRunnerBase& operator=(const SessionRunnerBase&) = delete;

    // UI commands (host thread): stored and applied to the current session.
    void setClipboardSettings(bool text_enabled, bool push_on_connect, bool image_enabled,
                              int image_max_kb);
    void setFileSaveDirectory(const QString& directory);
    void pushClipboardNow();
    void sendFile(const QString& path);
    bool sendChatText(const QString& text, QString* error = nullptr);
    bool sendChatAttachment(const QString& path, const QString& caption,
                            QString* error = nullptr);
    void cancelFileTransfer();
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void notifyTilesChanged();
    void setMoveScale(double scale);

signals:
    void fileTransferProgress(QString direction, QString name, qint64 bytes_done,
                              qint64 total_bytes, int state, QString error);
    void clipboardPushStarted(QString kind, int bytes);
    void clipboardPushFinished(bool ok, QString detail);
    void clipboardPasteApplied(quint32 id, quint8 kind, quint8 result);
    void chatChanged(QString peer_key);
    void chatAttachmentProgress(QString peer_key, quint64 message_id, qint64 bytes_done,
                                qint64 total_bytes);

protected:
    // Creates FrameWriter/FrameWriterSender/Session and applies the stored settings.
    // The session is NOT started; the link-specific runner calls postSessionStart()
    // once its transport is ready.
    bool startSession(fennec::transport::IFrameSink& sink, const QString& peer_key,
                      const QString& peer_name, double move_scale, bool heartbeat);
    void postSessionStart();
    void postSession(std::function<void(fennec::domain::Session&)> fn);
    void postFrame(fennec::protocol::ParsedFrame frame);
    void markChatReady(bool ready) { chat_ready_.store(ready); }
    [[nodiscard]] bool chatReady() const { return chat_ready_.load(); }
    [[nodiscard]] std::uint64_t generation() const { return generation_.load(); }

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

    std::unique_ptr<fennec::transport::FrameWriter> writer_;
    std::unique_ptr<FrameWriterSender> sender_;
    std::unique_ptr<fennec::domain::Session> session_;
    std::atomic<std::uint64_t> generation_{0};
    std::atomic<bool> chat_ready_{false};

    bool clipboard_text_enabled_ = true;
    bool clipboard_push_on_connect_ = true;
    bool clipboard_image_enabled_ = true;
    int clipboard_image_max_kb_ = 2048;
    QString file_save_dir_;
    double move_scale_ = 1.0;
};

}  // namespace fennec::host