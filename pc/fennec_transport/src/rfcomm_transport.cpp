#include "fennec/transport/rfcomm_transport.h"

#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QBluetoothLocalDevice>
#include <QBluetoothServiceInfo>
#include <QBluetoothUuid>
#include <QEventLoop>
#include <QList>

#include <cstdio>
#include <span>
#include <utility>

namespace fennec::transport {
namespace {

const QBluetoothUuid kServiceUuid(QStringLiteral("8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d"));

QString describe_devices(const QList<QBluetoothDeviceInfo>& devices) {
    QStringList names;
    for (const auto& device : devices) {
        names << QStringLiteral("%1 [%2]").arg(device.name(), device.address().toString());
    }
    return names.join(QStringLiteral(", "));
}

bool same_name(const QString& a, const QString& b) {
    return a.compare(b, Qt::CaseInsensitive) == 0;
}


}  // namespace

RfcommTransport::RfcommTransport(QObject* parent) : QObject(parent) {
    qRegisterMetaType<fennec::protocol::ParsedFrame>("fennec::protocol::ParsedFrame");

    socket_ = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(socket_, &QBluetoothSocket::connected, this, &RfcommTransport::onConnected);
    connect(socket_, &QBluetoothSocket::readyRead, this, &RfcommTransport::onReadyRead);
    connect(socket_, &QBluetoothSocket::disconnected, this, &RfcommTransport::onDisconnected);
    connect(socket_, &QBluetoothSocket::bytesWritten, this, [this](qint64) { pumpWrite(); });
    connect(socket_,
            QOverload<QBluetoothSocket::SocketError>::of(&QBluetoothSocket::errorOccurred), this,
            &RfcommTransport::onSocketError);

    connect_timeout_.setSingleShot(true);
    connect(&connect_timeout_, &QTimer::timeout, this,
            [this]() { fail(QStringLiteral("RFCOMM connect timed out")); });
}

RfcommTransport::~RfcommTransport() = default;

void RfcommTransport::startByName(const QString& device_name, int discovery_timeout_ms) {
    device_name_ = device_name;
    closed_ = false;

    if (QBluetoothLocalDevice::allDevices().isEmpty()) {
        fail(QStringLiteral("no Bluetooth radio found"));
        return;
    }
    QBluetoothLocalDevice local;
    if (local.hostMode() == QBluetoothLocalDevice::HostPoweredOff) {
        fail(QStringLiteral("Bluetooth radio is powered off"));
        return;
    }

    // Asynchronous discovery: no nested event loop, so an error emitted from any signal
    // can safely schedule link teardown without deleting the transport under its own stack.
    if (discovery_ != nullptr) {
        discovery_->stop();
        discovery_->deleteLater();
        discovery_ = nullptr;
    }
    discovered_.clear();
    discovery_error_.clear();
    discovery_done_ = false;

    discovery_ = new QBluetoothDeviceDiscoveryAgent(this);
    connect(discovery_, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this,
            [this](const QBluetoothDeviceInfo& info) {
                if (closed_ || discovery_done_) return;
                discovered_.append(info);
                if (device_name_.isEmpty() || same_name(info.name(), device_name_) ||
                    info.name().contains(device_name_, Qt::CaseInsensitive)) {
                    finishDiscovery();
                }
            });
    connect(discovery_, &QBluetoothDeviceDiscoveryAgent::finished, this,
            [this]() { finishDiscovery(); });
    connect(discovery_,
            QOverload<QBluetoothDeviceDiscoveryAgent::Error>::of(
                &QBluetoothDeviceDiscoveryAgent::errorOccurred),
            this, [this](QBluetoothDeviceDiscoveryAgent::Error) {
                if (discovery_ != nullptr) discovery_error_ = discovery_->errorString();
                finishDiscovery();
            });
    connect(&discovery_deadline_, &QTimer::timeout, this, [this]() { finishDiscovery(); });
    discovery_deadline_.setSingleShot(true);
    discovery_deadline_.start(discovery_timeout_ms);
    discovery_->start(QBluetoothDeviceDiscoveryAgent::ClassicMethod);
}

void RfcommTransport::finishDiscovery() {
    if (discovery_done_ || closed_) return;
    discovery_done_ = true;
    discovery_deadline_.stop();
    if (discovery_ != nullptr) discovery_->stop();

    if (discovered_.isEmpty()) {
        const QString message =
            discovery_error_.isEmpty()
                ? QStringLiteral("no paired Bluetooth device found (is the tablet paired?)")
                : QStringLiteral("Bluetooth discovery failed: %1").arg(discovery_error_);
        if (discovery_ != nullptr) {
            discovery_->deleteLater();
            discovery_ = nullptr;
        }
        fail(message);
        return;
    }

    std::optional<QBluetoothAddress> target;
    for (const auto& info : discovered_) {
        if (!device_name_.isEmpty() && same_name(info.name(), device_name_)) {
            target = info.address();
            break;
        }
    }
    if (!target.has_value() && !device_name_.isEmpty()) {
        for (const auto& info : discovered_) {
            if (info.name().contains(device_name_, Qt::CaseInsensitive)) {
                target = info.address();
                break;
            }
        }
    }
    if (!target.has_value() && device_name_.isEmpty()) target = discovered_.front().address();

    if (discovery_ != nullptr) {
        discovery_->deleteLater();
        discovery_ = nullptr;
    }
    if (!target.has_value()) {
        fail(QStringLiteral("device '%1' not found; paired devices: %2")
                 .arg(device_name_, describe_devices(discovered_)));
        return;
    }
    connectToAddress(*target);
}

void RfcommTransport::startByAddress(const QBluetoothAddress& address) {
    closed_ = false;
    connectToAddress(address);
}

void RfcommTransport::connectToAddress(const QBluetoothAddress& address) {
    if (address.isNull()) {
        fail(QStringLiteral("invalid Bluetooth address"));
        return;
    }
    open_ = false;
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    reader_.clear();
    peer_name_.clear();
    connect_timeout_.start(10000);
    socket_->connectToService(address, kServiceUuid);
}

void RfcommTransport::onConnected() {
    connect_timeout_.stop();
    closed_ = false;
    open_ = true;
    reader_.clear();
    peer_name_ = socket_->peerName();
    emit connected();
}

void RfcommTransport::onReadyRead() {
    const QByteArray data = socket_->readAll();
    reader_.append(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(data.constData()),
        static_cast<std::size_t>(data.size())));

    for (;;) {
        auto next = reader_.next();
        if (!next.ok()) {
            fail(QStringLiteral("frame parse failed: %1").arg(QString::fromStdString(next.error())));
            return;
        }
        if (!next.value().has_value()) break;
        auto frame = std::move(*next.value());
        emit frameReceived(std::move(frame));
    }
}

void RfcommTransport::onSocketError(QBluetoothSocket::SocketError error) {
    if (closed_) return;
    Q_UNUSED(error);
    fail(socket_->errorString().isEmpty() ? QStringLiteral("RFCOMM socket error")
                                          : socket_->errorString());
}

void RfcommTransport::onDisconnected() {
    if (closed_) return;
    closed_ = true;
    open_ = false;
    connect_timeout_.stop();
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    emit disconnected(QStringLiteral("peer closed the RFCOMM link"));
}

void RfcommTransport::stop() {
    if (closed_) return;
    closed_ = true;
    open_ = false;
    connect_timeout_.stop();
    discovery_deadline_.stop();
    if (discovery_ != nullptr) {
        discovery_->stop();
        discovery_->deleteLater();
        discovery_ = nullptr;
    }
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    if (socket_->state() != QBluetoothSocket::SocketState::UnconnectedState) socket_->close();
    emit disconnected(QStringLiteral("local stop"));
}

void RfcommTransport::fail(const QString& message) {
    if (closed_) return;
    closed_ = true;
    open_ = false;
    connect_timeout_.stop();
    discovery_deadline_.stop();
    if (discovery_ != nullptr) {
        discovery_->stop();
        discovery_->deleteLater();
        discovery_ = nullptr;
    }
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    // Closing inside errorOccurred re-enters the Qt Bluetooth backend and can crash the
    // WinRT socket handler after the signal returns; defer the close one event loop turn.
    if (socket_->state() != QBluetoothSocket::SocketState::UnconnectedState) {
        QBluetoothSocket* socket = socket_;
        QTimer::singleShot(0, socket, [socket]() {
            if (socket->state() != QBluetoothSocket::SocketState::UnconnectedState) {
                socket->close();
            }
        });
    }
    emit error(message);
}

bool RfcommTransport::isConnected() const {
    return socket_->state() == QBluetoothSocket::SocketState::ConnectedState;
}

QString RfcommTransport::peerAddress() const {
    return socket_->peerAddress().toString();
}

bool RfcommTransport::isOpen() const { return open_.load(std::memory_order_acquire); }

void RfcommTransport::writeFrame(std::vector<std::uint8_t> frame, WriteCompletion completion) {
    if (!isOpen()) {
        if (completion) completion(WriteStatus::LinkDown);
        return;
    }
    WriteCompletion fallback = completion;  // copy kept only for the enqueue-failure path
    const bool queued = QMetaObject::invokeMethod(
        this,
        [this, frame = std::move(frame), completion = std::move(completion)]() mutable {
            beginWrite(std::move(frame), std::move(completion));
        },
        Qt::QueuedConnection);
    if (!queued && fallback) fallback(WriteStatus::LinkDown);
}

void RfcommTransport::beginWrite(std::vector<std::uint8_t> frame, WriteCompletion completion) {
    if (!isConnected()) {
        if (completion) completion(WriteStatus::LinkDown);
        return;
    }
    if (write_completion_) {
        // The writer only allows one frame in flight; treat a second as a protocol error
        // on the old frame instead of mixing bytes.
        auto previous = std::move(write_completion_);
        write_completion_ = nullptr;
        write_frame_.clear();
        write_offset_ = 0;
        previous(WriteStatus::Error);
    }
    write_frame_ = std::move(frame);
    write_offset_ = 0;
    write_completion_ = std::move(completion);
    pumpWrite();
}

void RfcommTransport::pumpWrite() {
    // The Windows backend may emit bytesWritten synchronously from inside write().
    // Without this guard the re-entrant call would see the old write_offset_ and write
    // the same bytes again -> infinite recursion / stack overflow (M1 real-device bug).
    if (pumping_) {
        retry_requested_ = true;
        return;
    }
    pumping_ = true;
    while (write_completion_ && write_offset_ < write_frame_.size()) {
        retry_requested_ = false;
        const auto remaining = write_frame_.size() - write_offset_;
        const qint64 written = socket_->write(
            reinterpret_cast<const char*>(write_frame_.data() + write_offset_),
            static_cast<qint64>(remaining));
        if (written < 0) {
            pumping_ = false;
            completeWrite(WriteStatus::LinkDown);
            return;
        }
        if (written == 0) {
            if (retry_requested_) continue;  // writable arrived while we were inside write()
            pumping_ = false;
            return;  // wait for the next bytesWritten
        }
        if (static_cast<std::size_t>(written) < remaining) ++partial_writes_;
        write_offset_ += static_cast<std::size_t>(written);
    }
    pumping_ = false;
    if (write_completion_ && write_offset_ >= write_frame_.size()) {
        completeWrite(WriteStatus::Ok);
    }
}

void RfcommTransport::completeWrite(WriteStatus status) {
    if (!write_completion_) return;
    auto completion = std::move(write_completion_);
    write_completion_ = nullptr;
    write_frame_.clear();
    write_offset_ = 0;
    if (status == WriteStatus::Ok) ++frames_written_;
    completion(status);
}

}  // namespace fennec::transport