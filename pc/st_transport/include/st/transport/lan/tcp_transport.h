// Authenticated TCP frame link (LAN). Lives on the thread that owns the QTcpSocket
// (the LAN server thread); FrameWriter marshals writes here via queued invocation.
#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <vector>

#include "st/protocol/frame_reader.h"
#include "st/protocol/messages.h"
#include "st/transport/frame_types.h"
#include "st/transport/frame_writer.h"

class QTcpSocket;

namespace st::transport {

class TcpTransport : public QObject, public IFrameSink {
    Q_OBJECT

public:
    explicit TcpTransport(QTcpSocket* socket, QString description,
                          QObject* parent = nullptr);
    ~TcpTransport() override;

    void start();
    void stop();
    void stopAsync();

    void writeFrame(std::vector<std::uint8_t> frame, WriteCompletion completion) override;
    [[nodiscard]] bool isOpen() const override;

    [[nodiscard]] QString description() const { return description_; }

signals:
    void frameReceived(st::protocol::ParsedFrame frame);
    void disconnected(QString reason);
    void error(QString message);

private:
    void beginWrite(std::vector<std::uint8_t> frame, WriteCompletion completion);
    void pumpWrite();
    void completeWrite(WriteStatus status);
    void fail(const QString& message);
    void onDisconnected();

    QTcpSocket* socket_ = nullptr;
    QString description_;
    st::protocol::FrameReader reader_;
    std::vector<std::uint8_t> write_frame_;
    std::size_t write_offset_ = 0;
    WriteCompletion write_completion_;
    std::atomic<bool> open_{false};
    bool started_ = false;
    bool closed_ = false;
};

}  // namespace st::transport