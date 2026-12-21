#include "fennec/host/connection/lan_server.h"

#include <QCoreApplication>
#include <QDebug>
#include <QHostAddress>
#include <QMetaObject>
#include <QTcpServer>
#include <QTcpSocket>

#include <algorithm>
#include <utility>

#include "fennec/transport/lan/tcp_transport.h"

namespace fennec::host {

LanServer::LanServer(QObject* parent) : QThread(parent) {
    qRegisterMetaType<fennec::transport::TcpTransport*>("fennec::transport::TcpTransport*");
    setObjectName(QStringLiteral("lan-server"));
}

LanServer::~LanServer() {
    stopServer();
}

void LanServer::configure(const LanServerConfig& config) {
    std::lock_guard lock(config_mutex_);
    config_ = config;
}

void LanServer::startServer() {
    if (isRunning()) return;
    stop_requested_ = false;
    listening_ = false;
    start();
}

void LanServer::stopServer() {
    if (!isRunning()) return;
    stop_requested_ = true;
    QTcpServer* server = server_.load();
    if (server != nullptr) {
        QMetaObject::invokeMethod(
            server, [this]() { stopInThread(); }, Qt::QueuedConnection);
    }
    if (!wait(6000)) {
        qWarning() << "[lan] server thread did not stop in time";
        QThread::terminate();
        wait(1000);
    }
}

bool LanServer::isListening() const { return listening_.load(); }

std::uint16_t LanServer::port() const { return port_.load(); }

QString LanServer::lastError() const {
    std::lock_guard lock(error_mutex_);
    return last_error_;
}

void LanServer::setLastError(const QString& error) {
    std::lock_guard lock(error_mutex_);
    last_error_ = error;
}

void LanServer::run() {
    LanServerConfig config;
    {
        std::lock_guard lock(config_mutex_);
        config = config_;
    }

    QTcpServer server;
    server_.store(&server);
    if (stop_requested_ || !server.listen(QHostAddress::Any, config.port)) {
        const QString error = server.errorString();
        setLastError(error);
        server_.store(nullptr);
        listening_ = false;
        emit listeningChanged(false, 0, error);
        return;
    }
    port_ = server.serverPort();
    listening_ = true;
    setLastError({});
    emit listeningChanged(true, port_.load(), QString());
    qInfo().noquote() << "[lan] listening on port" << port_.load();

    // Receiver context is the server object (this thread), so the slot runs here even
    // though the LanServer QObject itself lives on the main thread.
    connect(&server, &QTcpServer::newConnection, &server,
            [this]() { handleNewConnections(); });

    exec();

    for (auto* transport : transports_) {
        transport->stop();
        delete transport;
    }
    transports_.clear();
    server.close();
    server_.store(nullptr);
    listening_ = false;
    emit listeningChanged(false, port_.load(), QString());
}

void LanServer::handleNewConnections() {
    QTcpServer* server = server_.load();
    if (server == nullptr) return;

    LanServerConfig config;
    {
        std::lock_guard lock(config_mutex_);
        config = config_;
    }

    while (server->hasPendingConnections()) {
        QTcpSocket* socket = server->nextPendingConnection();
        if (socket == nullptr) continue;
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        const QString remote = socket->peerAddress().toString();

        LanAuthServerOptions options;
        options.pc_id = config.pc_id;
        options.pc_name = config.pc_name.toStdString();
        options.pairing_code = config.pairing_code;
        options.devices = config.devices;
        options.active_device_id = config.active_device_id;
        options.limiter = &limiter_;

        qInfo().noquote() << "[lan] accepted TCP connection from" << remote;
        const auto result = lan_server_handshake(*socket, options, remote.toStdString(), 5000);
        if (!result.success) {
            qWarning().noquote() << "[lan] auth rejected:" << remote
                                 << "code=" << result.error
                                 << QString::fromStdString(result.failure_reason);
            emit authRejected(remote, result.error,
                              QString::fromStdString(result.failure_reason));
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }

        auto* transport = new fennec::transport::TcpTransport(
            socket, QStringLiteral("LAN %1 (%2)").arg(remote, QString::fromStdString(
                                                              result.device_name)));
        transports_.push_back(transport);
        // The consumer starts the transport after wiring frameReceived (queued via the
        // server thread). Starting here could lose frames that arrive before the
        // consumer's slot runs.
        connect(transport, &fennec::transport::TcpTransport::disconnected, this,
                [this, transport](const QString&) {
                    emit transportClosed(transport);
                });
        emit authenticated(transport, QString::fromStdString(result.device_id),
                           QString::fromStdString(result.device_name), result.pairing,
                           result.token_issued
                               ? QByteArray(reinterpret_cast<const char*>(
                                                result.issued_token.data()),
                                            static_cast<qsizetype>(result.issued_token.size()))
                               : QByteArray());
        // Persist lastSeenAt (token reconnect) and any newly issued token.
        emit devicesChanged();
    }
}

void LanServer::stopInThread() {
    QTcpServer* server = server_.load();
    if (server != nullptr) server->close();
    for (auto* transport : transports_) {
        transport->stop();
        delete transport;
    }
    transports_.clear();
    QThread::currentThread()->quit();
}

void LanServer::disposeTransport(fennec::transport::TcpTransport* transport) {
    QTcpServer* server = server_.load();
    if (server == nullptr || transport == nullptr) return;
    QMetaObject::invokeMethod(
        server,
        [this, transport]() {
            auto it = std::find(transports_.begin(), transports_.end(), transport);
            if (it == transports_.end()) return;
            transports_.erase(it);
            transport->deleteLater();
        },
        Qt::QueuedConnection);
}

}  // namespace fennec::host