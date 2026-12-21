// LAN TCP server thread (port 47821): blocking auth on a dedicated thread with an event
// loop for accepted sockets. Authenticated transports live on this thread so their
// QTcpSocket affinity is respected; FrameWriter marshals writes here.
#pragma once

#include <QByteArray>
#include <QString>
#include <QThread>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "fennec/host/connection/lan_auth.h"
#include "fennec/transport/lan/lan_auth_limiter.h"
#include "fennec/transport/lan/lan_device_book.h"

class QTcpServer;

namespace fennec::transport {
class TcpTransport;
}

namespace fennec::host {

struct LanServerConfig {
    std::uint16_t port = 47821;
    std::array<std::uint8_t, 16> pc_id{};
    QString pc_name;
    std::function<std::string()> pairing_code;
    fennec::transport::LanDeviceBook* devices = nullptr;
    std::function<std::string()> active_device_id;
};

class LanServer : public QThread {
    Q_OBJECT

public:
    explicit LanServer(QObject* parent = nullptr);
    ~LanServer() override;

    void configure(const LanServerConfig& config);
    void startServer();
    void stopServer();

    [[nodiscard]] bool isListening() const;
    [[nodiscard]] std::uint16_t port() const;
    [[nodiscard]] QString lastError() const;

    // Queued to the server thread: closes and deletes an authenticated transport.
    void disposeTransport(fennec::transport::TcpTransport* transport);

signals:
    void listeningChanged(bool listening, quint16 port, QString error);
    void authenticated(fennec::transport::TcpTransport* transport, QString device_id,
                       QString device_name, bool pairing, QByteArray issued_token);
    void authRejected(QString remote, int code, QString reason);
    void transportClosed(fennec::transport::TcpTransport* transport);
    void devicesChanged();

protected:
    void run() override;

private:
    void handleNewConnections();
    void stopInThread();
    void setLastError(const QString& error);

    LanServerConfig config_;
    mutable std::mutex config_mutex_;
    std::atomic<QTcpServer*> server_{nullptr};
    std::atomic<bool> listening_{false};
    std::atomic<std::uint16_t> port_{0};
    mutable std::mutex error_mutex_;
    QString last_error_;
    std::vector<fennec::transport::TcpTransport*> transports_;  // server thread only
    fennec::transport::LanAuthLimiter limiter_;
    std::atomic<bool> stop_requested_{false};
};

}  // namespace fennec::host