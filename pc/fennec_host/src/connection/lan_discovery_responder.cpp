#include "fennec/host/connection/lan_discovery_responder.h"

#include <QByteArray>
#include <QDateTime>
#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QTimer>
#include <QUdpSocket>

#include <span>
#include <vector>

#include "fennec/protocol/constants.h"
#include "fennec/transport/lan/lan_discovery_codec.h"
#include "fennec/transport/lan/lan_discovery_limiter.h"

namespace fennec::host {
namespace {

constexpr int kMaxReplyDelayMs = 120;
constexpr int kMaxQueryBytes = 96;

}  // namespace

LanDiscoveryResponder::LanDiscoveryResponder(QObject* parent) : QObject(parent) {}

LanDiscoveryResponder::~LanDiscoveryResponder() { stop(); }

bool LanDiscoveryResponder::start(const LanDiscoveryConfig& config, QString* error) {
    stop();
    config_ = config;
    socket_ = new QUdpSocket(this);
    if (!socket_->bind(config.bind_address, config.bind_port,
                       QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        if (error != nullptr) *error = socket_->errorString();
        delete socket_;
        socket_ = nullptr;
        return false;
    }
    port_ = socket_->localPort();
    running_ = true;
    connect(socket_, &QUdpSocket::readyRead, this, &LanDiscoveryResponder::onReadyRead);
    return true;
}

void LanDiscoveryResponder::stop() {
    running_ = false;
    if (socket_ != nullptr) {
        socket_->close();
        socket_->deleteLater();
        socket_ = nullptr;
    }
    port_ = 0;
}

void LanDiscoveryResponder::onReadyRead() {
    while (socket_ != nullptr && socket_->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = socket_->receiveDatagram(kMaxQueryBytes);
        if (!datagram.isValid()) continue;
        if (datagram.data().size() > kMaxQueryBytes) continue;  // truncated

        const std::string source = datagram.senderAddress().toString().toStdString();
        if (!limiter_.try_acquire(source, QDateTime::currentMSecsSinceEpoch())) continue;

        fennec::transport::LanDiscoveryQuery query;
        std::string decode_error;
        const QByteArray data = datagram.data();
        const auto bytes = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(data.constData()),
            static_cast<std::size_t>(data.size()));
        if (!fennec::transport::decode_discovery_query(bytes, &query, &decode_error)) continue;

        std::uint8_t flags = 0;
        if (config_.listening && config_.listening()) {
            flags |= fennec::protocol::lan::FlagListening;
        }
        if (config_.pairing_enabled && config_.pairing_enabled()) {
            flags |= fennec::protocol::lan::FlagPairingEnabled;
        }
        if (config_.client_known && config_.client_known(query.device_id)) {
            flags |= fennec::protocol::lan::FlagClientKnown;
        }
        const std::string pc_id = config_.pc_id_hex ? config_.pc_id_hex() : std::string();
        const std::uint16_t tcp_port = config_.tcp_port ? config_.tcp_port() : 0;
        const std::vector<std::uint8_t> reply = fennec::transport::encode_discovery_reply(
            pc_id, tcp_port, flags, config_.pc_name.toStdString());
        if (reply.empty()) continue;

        emit queryReceived(QString::fromStdString(source),
                           QString::fromStdString(query.device_id),
                           QString::fromStdString(query.name));

        const QHostAddress address = datagram.senderAddress();
        const quint16 sender_port = datagram.senderPort();
        const int delay = QRandomGenerator::global()->bounded(kMaxReplyDelayMs + 1);
        QTimer::singleShot(delay, this, [this, address, sender_port, reply]() {
            if (!running_ || socket_ == nullptr) return;
            socket_->writeDatagram(reinterpret_cast<const char*>(reply.data()),
                                   static_cast<qint64>(reply.size()), address, sender_port);
        });
    }
}

}  // namespace fennec::host