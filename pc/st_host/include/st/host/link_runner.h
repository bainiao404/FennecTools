// Per-link transport/writer/session runner with the .NET reconnect backoff
// (1s → 2s → 4s → 8s → 15s → 30s cap). Owns only link-scoped objects; the core
// executor, injection worker, clipboard and gamepad are host-lifetime services.
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>

#include "st/domain/config/hotkey_map.h"
#include "st/domain/core_executor.h"
#include "st/domain/folders/folder_session.h"
#include "st/domain/inject_worker.h"
#include "st/domain/ports/i_clipboard_port.h"
#include "st/domain/ports/i_clipboard_table_link.h"
#include "st/domain/ports/i_audio_stream_port.h"
#include "st/domain/ports/i_mic_stream_port.h"
#include "st/domain/ports/i_gamepad.h"
#include "st/domain/ports/i_taskbar_port.h"
#include "st/domain/tiles/tile_session.h"
#include "st/protocol/constants.h"
#include "st/protocol/messages.h"
#include "st/transport/frame_writer.h"

namespace st::transport {
class FrameWriter;
class RfcommTransport;
}  // namespace st::transport

namespace st::domain {
class MessageRepository;
class Session;
}

namespace st::host {

class FrameWriterSender;

enum class LinkState { Idle, Connecting, Connected, Reconnecting, Stopped };

struct LinkConfig {
    QString device_name;
    QString address;      // optional; skips discovery when set
    int max_retries = 0;  // reconnect attempts after a failure; 0 = single-shot
    double move_scale = 1.0;
};

struct LinkStats {
    int attempts = 0;
    int reconnects = 0;
    int last_delay_ms = 0;
    st::transport::FrameWriterStats writer_stats;
};

class LinkRunner : public QObject {
    Q_OBJECT

public:
    LinkRunner(st::domain::CoreExecutor& core, st::domain::InjectWorker& injection,
               const st::domain::HotkeyMap& hotkeys, st::domain::IClipboardPort* clipboard,
               st::domain::IClipboardTableLink* clipboard_tables,
               const st::domain::IGamepad* gamepad,
               st::domain::ITaskbarPort* taskbar = nullptr,
               st::domain::IAudioStreamPort* audio = nullptr,
               st::domain::IMicStreamPort* mic = nullptr,
               st::domain::FolderHost folder_host = {},
               st::domain::MessageRepository* messages = nullptr,
               st::domain::TileHost tile_host = {}, QObject* parent = nullptr);
    ~LinkRunner() override;

    LinkRunner(const LinkRunner&) = delete;
    LinkRunner& operator=(const LinkRunner&) = delete;

    void setConfig(const LinkConfig& config);
    void setMoveScale(double scale);

    // Advertise the LAN endpoint over Bluetooth (LAN_INFO). Safe to call before the
    // session exists; the latest snapshot is applied once a session starts.
    void updateLanInfo(std::optional<st::protocol::LanInfo> info);
    void start();

    // UI commands (main thread): values are stored and applied to the current session.
    void setClipboardSettings(bool text_enabled, bool push_on_connect, bool image_enabled,
                              int image_max_kb);
    void setFileSaveDirectory(const QString& directory);
    void pushClipboardNow();
    void sendFile(const QString& path);
    // Chat sends are posted to the core thread; false means no live/ready session.
    bool sendChatText(const QString& text, QString* error = nullptr);
    bool sendChatAttachment(const QString& path, const QString& caption,
                            QString* error = nullptr);
    [[nodiscard]] QString peerKey() const { return peer_key_; }
    void cancelFileTransfer();
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void notifyTilesChanged();

    // Synchronous shutdown: sends BYE when a link is active, tears everything down.
    void stop();

    // LAN took over: sends BYE(5) TRANSPORT_SWITCH, cancels retries and stays stopped
    // until start() is called again.
    void stopForTransportSwitch();

    [[nodiscard]] LinkState state() const noexcept { return state_; }
    [[nodiscard]] LinkStats stats() const noexcept { return stats_; }

    // Same table as AgentHost.BackoffDelayMs (failed_attempt is 1-based).
    [[nodiscard]] static int backoffDelayMs(int failed_attempt);

signals:
    void stateChanged(QString status);
    void connected(QString peer, std::uint16_t version, std::uint32_t caps);
    void linkEnded(QString reason);
    void errorOccurred(QString message);
    void gaveUp(QString reason);
    void fileTransferProgress(QString direction, QString name, qint64 bytes_done,
                              qint64 total_bytes, int state, QString error);
    void clipboardPushStarted(QString kind, int bytes);
    void clipboardPushFinished(bool ok, QString detail);
    void clipboardPasteApplied(quint32 id, quint8 kind, quint8 result);
    void chatChanged(QString peer_key);
    void chatAttachmentProgress(QString peer_key, quint64 message_id, qint64 bytes_done,
                                qint64 total_bytes);
    /// 已排定下一次退避重连：attempt=第几次重连，delay_ms=等待时长，max_retries=上限（<=0 表示不限）
    void retryScheduled(int attempt, int delay_ms, int max_retries);
    /// 倒计时结束（尝试已发起/停止/放弃）：UI 收起重试倒计时
    void retryCleared();

private:
    void startAttempt();
    void createLink();
    void onTransportConnected();
    void onTransportError(const QString& message);
    void onTransportDisconnected(const QString& reason);
    void onHandshake(QString peer, std::uint16_t version, std::uint32_t caps);
    void onSessionClosed(const QString& reason);
    void scheduleFinalize(const QString& reason);
    void runDeferredEnd();
    void finalizeLink(bool graceful, const QString& reason,
                      std::uint8_t bye_reason = st::protocol::bye_reason::Normal);
    void maybeRetry(const QString& reason);
    void setState(LinkState state, const QString& text);

    st::domain::CoreExecutor& core_;
    st::domain::InjectWorker& injection_;
    const st::domain::HotkeyMap& hotkeys_;
    st::domain::IClipboardPort* clipboard_;
    st::domain::IClipboardTableLink* clipboard_tables_;
    const st::domain::IGamepad* gamepad_;
    st::domain::ITaskbarPort* taskbar_;
    st::domain::IAudioStreamPort* audio_;
    st::domain::IMicStreamPort* mic_;
    st::domain::FolderHost folder_host_;
    st::domain::MessageRepository* messages_ = nullptr;
    st::domain::TileHost tile_host_;

    LinkConfig config_;
    bool clipboard_text_enabled_ = true;
    bool clipboard_push_on_connect_ = true;
    bool clipboard_image_enabled_ = true;
    int clipboard_image_max_kb_ = 2048;
    QString file_save_dir_;
    std::optional<st::protocol::LanInfo> lan_info_;
    LinkStats stats_;
    LinkState state_ = LinkState::Idle;
    QString peer_key_;
    std::atomic<bool> chat_ready_{false};
    QTimer retry_timer_;

    std::unique_ptr<st::transport::RfcommTransport> transport_;
    std::unique_ptr<st::transport::FrameWriter> writer_;
    std::unique_ptr<FrameWriterSender> sender_;
    std::unique_ptr<st::domain::Session> session_;
    std::atomic<std::uint64_t> generation_{0};

    int retry_count_ = 0;
    QString pending_end_reason_;
    bool end_scheduled_ = false;
    bool stopping_ = false;
    bool finalizing_ = false;
    bool link_open_ = false;
};

}  // namespace st::host