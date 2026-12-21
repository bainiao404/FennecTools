// RFCOMM transport (Qt Bluetooth, Windows) — M1 link worker.
//
// Validated findings from pc/tools/qt_rfcomm_poc:
//   - QBluetoothServiceDiscoveryAgent is unusable on the Windows backend; connect directly
//     with QBluetoothSocket::connectToService(address, uuid).
//   - bytesToWrite() stays 0 (sync Win32 writes); backpressure must be our own bounded queue
//     (see fennec::transport::FrameWriter).
//
// Threading: the QBluetoothSocket lives on the thread that created this object (normally
// the Qt main thread). writeFrame() is called from the FrameWriter thread and marshals the
// actual write onto the socket thread; partial writes retain the remainder until
// bytesWritten. The FrameWriter guarantees at most one outstanding frame.
#pragma once

#include <QBluetoothAddress>
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QBluetoothSocket>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QList>
#include <QTimer>

#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

#include "fennec/protocol/frame_reader.h"
#include "fennec/protocol/messages.h"
#include "fennec/transport/frame_types.h"
#include "fennec/transport/frame_writer.h"


namespace fennec::transport {

class RfcommTransport : public QObject, public IFrameSink {
    Q_OBJECT

public:
    explicit RfcommTransport(QObject* parent = nullptr);
    ~RfcommTransport() override;

    // Discover a paired device by name (ClassicMethod; Windows returns paired devices),
    // then connect to the FennecTools service UUID. Emits connected()/error().
    void startByName(const QString& device_name, int discovery_timeout_ms = 10000);

    // Skip discovery and connect by address (useful for tests/CLI --address).
    void startByAddress(const QBluetoothAddress& address);

    void stop();

    // IFrameSink: thread-safe.
    void writeFrame(std::vector<std::uint8_t> frame, WriteCompletion completion) override;
    [[nodiscard]] bool isOpen() const override;

    [[nodiscard]] bool isConnected() const;
    [[nodiscard]] QString peerName() const { return peer_name_; }
    [[nodiscard]] QString peerAddress() const;

signals:
    void connected();
    void frameReceived(fennec::protocol::ParsedFrame frame);
    void disconnected(QString reason);
    void error(QString message);

private:
    void connectToAddress(const QBluetoothAddress& address);
    void finishDiscovery();
    void onConnected();
    void onReadyRead();
    void onSocketError(QBluetoothSocket::SocketError error);
    void onDisconnected();
    void fail(const QString& message);

    // Socket-thread-only write path.
    void beginWrite(std::vector<std::uint8_t> frame, WriteCompletion completion);
    void pumpWrite();
    void completeWrite(WriteStatus status);

    QBluetoothSocket* socket_ = nullptr;
    QBluetoothDeviceDiscoveryAgent* discovery_ = nullptr;
    QList<QBluetoothDeviceInfo> discovered_;
    QTimer discovery_deadline_;
    QString discovery_error_;
    bool discovery_done_ = false;
    QTimer connect_timeout_;
    fennec::protocol::FrameReader reader_;
    QString device_name_;
    QString peer_name_;
    std::vector<std::uint8_t> write_frame_;
    std::size_t write_offset_ = 0;
    WriteCompletion write_completion_;
    bool pumping_ = false;
    bool retry_requested_ = false;
    std::atomic<bool> open_{false};
    std::uint64_t frames_written_ = 0;
    std::uint64_t partial_writes_ = 0;
    bool closed_ = false;
};

}  // namespace fennec::transport