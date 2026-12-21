#include "fennec/transport/lan/tcp_transport.h"

#include <QTcpSocket>

#include <QMetaObject>
#include <QThread>

#include <span>
#include <utility>

namespace fennec::transport {

TcpTransport::TcpTransport(QTcpSocket* socket, QString description, QObject* parent)
    : QObject(parent), socket_(socket), description_(std::move(description)) {
    socket_->setParent(this);
    socket_->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(socket_, &QTcpSocket::bytesWritten, this, [this](qint64) { pumpWrite(); });
    connect(socket_, &QTcpSocket::disconnected, this, &TcpTransport::onDisconnected);
    connect(socket_, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        fail(socket_->errorString().isEmpty() ? QStringLiteral("TCP socket error")
                                              : socket_->errorString());
    });
}

TcpTransport::~TcpTransport() = default;

void TcpTransport::start() {
    if (started_) return;
    started_ = true;
    open_ = socket_->state() == QAbstractSocket::ConnectedState;
    if (!open_) return;
    connect(socket_, &QTcpSocket::readyRead, this, [this]() {
        const QByteArray data = socket_->readAll();
        reader_.append(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(data.constData()),
            static_cast<std::size_t>(data.size())));
        for (;;) {
            auto next = reader_.next();
            if (!next.ok()) {
                fail(QStringLiteral("frame parse failed: %1")
                         .arg(QString::fromStdString(next.error())));
                return;
            }
            if (!next.value().has_value()) break;
            emit frameReceived(std::move(*next.value()));
        }
    });
    // The consumer attaches after the authenticated() signal; pick up anything that
    // arrived while no receiver was connected yet.
    if (socket_->bytesAvailable() > 0) {
        const QByteArray data = socket_->readAll();
        reader_.append(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(data.constData()),
            static_cast<std::size_t>(data.size())));
        for (;;) {
            auto next = reader_.next();
            if (!next.ok()) break;
            if (!next.value().has_value()) break;
            emit frameReceived(std::move(*next.value()));
        }
    }
}

void TcpTransport::stop() {
    if (closed_) return;
    closed_ = true;
    open_ = false;
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    if (socket_ != nullptr && socket_->state() != QAbstractSocket::UnconnectedState) {
        socket_->close();
    }
    emit disconnected(QStringLiteral("local stop"));
}

void TcpTransport::stopAsync() {
    if (QThread::currentThread() == thread()) {
        stop();
        return;
    }
    QMetaObject::invokeMethod(this, [this]() { stop(); }, Qt::QueuedConnection);
}

bool TcpTransport::isOpen() const { return open_.load(std::memory_order_acquire); }

void TcpTransport::writeFrame(std::vector<std::uint8_t> frame, WriteCompletion completion) {
    if (!isOpen()) {
        if (completion) completion(WriteStatus::LinkDown);
        return;
    }
    WriteCompletion fallback = completion;
    const bool queued = QMetaObject::invokeMethod(
        this,
        [this, frame = std::move(frame), completion = std::move(completion)]() mutable {
            beginWrite(std::move(frame), std::move(completion));
        },
        Qt::QueuedConnection);
    if (!queued && fallback) fallback(WriteStatus::LinkDown);
}

void TcpTransport::beginWrite(std::vector<std::uint8_t> frame, WriteCompletion completion) {
    if (socket_->state() != QAbstractSocket::ConnectedState) {
        if (completion) completion(WriteStatus::LinkDown);
        return;
    }
    if (write_completion_) {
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

void TcpTransport::pumpWrite() {
    while (write_completion_ && write_offset_ < write_frame_.size()) {
        const qint64 written = socket_->write(
            reinterpret_cast<const char*>(write_frame_.data() + write_offset_),
            static_cast<qint64>(write_frame_.size() - write_offset_));
        if (written < 0) {
            completeWrite(WriteStatus::LinkDown);
            return;
        }
        if (written == 0) return;
        write_offset_ += static_cast<std::size_t>(written);
    }
    if (write_completion_ && write_offset_ >= write_frame_.size() &&
        socket_->bytesToWrite() == 0) {
        completeWrite(WriteStatus::Ok);
    }
}

void TcpTransport::completeWrite(WriteStatus status) {
    if (!write_completion_) return;
    auto completion = std::move(write_completion_);
    write_completion_ = nullptr;
    write_frame_.clear();
    write_offset_ = 0;
    completion(status);
}

void TcpTransport::onDisconnected() {
    if (closed_) return;
    closed_ = true;
    open_ = false;
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    emit disconnected(QStringLiteral("peer closed the TCP link"));
}

void TcpTransport::fail(const QString& message) {
    if (closed_) return;
    closed_ = true;
    open_ = false;
    if (write_completion_) completeWrite(WriteStatus::LinkDown);
    if (socket_ != nullptr && socket_->state() != QAbstractSocket::UnconnectedState) {
        socket_->close();
    }
    emit error(message);
}

}  // namespace fennec::transport