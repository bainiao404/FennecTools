// LAN session runner: owns the FrameWriter + Session for one authenticated
// TcpTransport. The transport belongs to the LAN server thread; this object lives
// on the host thread and bridges frames into the CoreExecutor.
#pragma once

#include <QObject>
#include <QString>

#include <cstdint>
#include <functional>
#include <vector>

#include "fennec/host/connection/session_runner_base.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"
#include "fennec/transport/frame_writer.h"

namespace fennec::transport {
class TcpTransport;
}

namespace fennec::host {

class LanSessionRunner : public SessionRunnerBase {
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

    [[nodiscard]] QString peerKey() const {
        return device_id_.isEmpty() ? QString() : QStringLiteral("lan:") + device_id_;
    }

    [[nodiscard]] bool isActive() const { return active_; }
    [[nodiscard]] QString deviceId() const { return device_id_; }
    [[nodiscard]] QString deviceName() const { return device_name_; }
    [[nodiscard]] fennec::transport::FrameWriterStats writerStats() const;

signals:
    void connected(QString peer, std::uint16_t version, std::uint32_t caps);
    void closed(QString reason);

private:
    void onFrame(fennec::protocol::ParsedFrame frame);
    void onHandshake(const QString& peer, std::uint16_t version, std::uint32_t caps);
    void onSessionClosed(const QString& reason);
    void scheduleEnd(const QString& reason);
    void runEnd(const QString& reason);
    void finalize(bool graceful, const QString& reason, std::uint8_t bye_reason,
                  bool notify = true);

    fennec::transport::TcpTransport* transport_ = nullptr;
    std::function<void(fennec::transport::TcpTransport*)> dispose_transport_;
    std::vector<fennec::protocol::ParsedFrame> pending_frames_;
    QString device_id_;
    QString device_name_;
    bool active_ = false;
    bool starting_ = false;
    bool session_started_ = false;
    bool end_scheduled_ = false;
    bool finalizing_ = false;
    QString pending_end_reason_;
};

}  // namespace fennec::host