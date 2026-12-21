// LAN UDP discovery responder (protocol v1.12 §1.2): listens on 47820, answers valid
// FTD1 queries with an FTD1 reply after 0-120 ms jitter. Runs on the thread that owns
// the QUdpSocket (normally the UI thread; traffic is tiny and rate limited).
#pragma once

#include <QHostAddress>
#include <QObject>
#include <QString>

#include <cstdint>
#include <functional>
#include <string>

#include "fennec/transport/lan/lan_discovery_limiter.h"

class QUdpSocket;

namespace fennec::host {

struct LanDiscoveryConfig {
    QHostAddress bind_address = QHostAddress::AnyIPv4;
    std::uint16_t bind_port = 47820;
    QString pc_name;
    std::function<std::string()> pc_id_hex;
    std::function<std::uint16_t()> tcp_port;
    std::function<bool()> listening;
    std::function<bool()> pairing_enabled;
    std::function<bool(const std::string& device_id)> client_known;
};

class LanDiscoveryResponder : public QObject {
    Q_OBJECT

public:
    explicit LanDiscoveryResponder(QObject* parent = nullptr);
    ~LanDiscoveryResponder() override;

    bool start(const LanDiscoveryConfig& config, QString* error = nullptr);
    void stop();

    [[nodiscard]] bool isRunning() const { return running_; }
    [[nodiscard]] std::uint16_t port() const { return port_; }

signals:
    void queryReceived(QString source, QString device_id, QString name);

private:
    void onReadyRead();

    QUdpSocket* socket_ = nullptr;
    LanDiscoveryConfig config_;
    fennec::transport::LanDiscoveryLimiter limiter_;
    std::uint16_t port_ = 0;
    bool running_ = false;
};

}  // namespace fennec::host