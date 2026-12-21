// Per-link RFCOMM runner with the .NET reconnect backoff (1s → 2s → 4s → 8s →
// 15s → 30s cap). Owns only link-scoped objects; the core executor, injection
// worker, clipboard and gamepad are host-lifetime services.
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <cstdint>
#include <memory>
#include <optional>

#include "fennec/host/connection/session_runner_base.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"
#include "fennec/transport/frame_writer.h"

namespace fennec::transport {
class RfcommTransport;
}

namespace fennec::host {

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
    fennec::transport::FrameWriterStats writer_stats;
};

class LinkRunner : public SessionRunnerBase {
    Q_OBJECT

public:
    LinkRunner(fennec::domain::CoreExecutor& core, fennec::domain::InjectWorker& injection,
               const fennec::domain::HotkeyMap& hotkeys, fennec::domain::IClipboardPort* clipboard,
               fennec::domain::IClipboardTableLink* clipboard_tables,
               const fennec::domain::IGamepad* gamepad,
               fennec::domain::ITaskbarPort* taskbar = nullptr,
               fennec::domain::IAudioStreamPort* audio = nullptr,
               fennec::domain::IMicStreamPort* mic = nullptr,
               fennec::domain::FolderHost folder_host = {},
               fennec::domain::MessageRepository* messages = nullptr,
               fennec::domain::TileHost tile_host = {}, QObject* parent = nullptr);
    ~LinkRunner() override;

    LinkRunner(const LinkRunner&) = delete;
    LinkRunner& operator=(const LinkRunner&) = delete;

    void setConfig(const LinkConfig& config);
    void setMoveScale(double scale);

    // Advertise the LAN endpoint over Bluetooth (LAN_INFO). Safe to call before the
    // session exists; the latest snapshot is applied once a session starts.
    void updateLanInfo(std::optional<fennec::protocol::LanInfo> info);
    void start();

    [[nodiscard]] QString peerKey() const { return peer_key_; }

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
                      std::uint8_t bye_reason = fennec::protocol::bye_reason::Normal);
    void maybeRetry(const QString& reason);
    void setState(LinkState state, const QString& text);

    LinkConfig config_;
    std::optional<fennec::protocol::LanInfo> lan_info_;
    LinkStats stats_;
    LinkState state_ = LinkState::Idle;
    QString peer_key_;
    QTimer retry_timer_;

    std::unique_ptr<fennec::transport::RfcommTransport> transport_;

    int retry_count_ = 0;
    QString pending_end_reason_;
    bool end_scheduled_ = false;
    bool stopping_ = false;
    bool finalizing_ = false;
    bool link_open_ = false;
};

}  // namespace fennec::host