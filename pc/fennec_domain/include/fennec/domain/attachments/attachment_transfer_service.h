// Generic attachment transfer engine (protocol v2.0 MSG_FILE_*).
//
// One transfer at a time plus a FIFO queue of at most 8 outgoing requests. The engine is
// chat-agnostic: chat and shared-folder downloads differ only by `purpose` and by the
// host-supplied OfferPolicy, which decides whether an incoming offer is accepted (and may
// persist a chat row as a side effect). All state lives on the session core thread.
#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QFile>
#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>

#include "fennec/domain/core_executor.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

enum class AttachmentDirection { Send, Receive };
enum class AttachmentState { Queued, Sending, WaitAccept, Receiving, Completed, Failed, Cancelled };

struct AttachmentRequest {
    QString path;
    QString caption;
    std::uint64_t message_id = 0;  // 0 = legacy/UI transfer without a chat row
    std::uint8_t purpose = 0;      // fennec::protocol::attachment::purpose::Chat
    bool hash_only = false;        // reserved (pre-hash UI); unused in 0.40.0
};

struct AttachmentOffer {
    std::uint64_t message_id = 0;
    std::uint32_t transfer_id = 0;
    std::uint64_t sent_at_ms = 0;
    std::uint8_t purpose = 0;
    QString name;
    std::int64_t size = 0;
    QByteArray sha256;
    QString caption;
};

struct AttachmentEvent {
    AttachmentDirection direction = AttachmentDirection::Send;
    std::uint32_t transfer_id = 0;
    std::uint64_t message_id = 0;
    std::uint8_t purpose = 0;
    QString file_name;
    QString final_path;
    QString caption;
    QByteArray sha256;
    std::int64_t total_bytes = 0;
    std::int64_t bytes_done = 0;
    AttachmentState state = AttachmentState::Queued;
    QString error;
};

class AttachmentTransferService {
public:
    using SendControl = std::function<void(const fennec::protocol::Message&)>;
    using SendData =
        std::function<bool(const fennec::protocol::Message&, std::function<void(bool)> done)>;
    // Core thread. Return fennec::protocol::attachment::accept_result; the policy may store
    // the incoming message before the engine opens the target file.
    using OfferPolicy = std::function<std::uint8_t(const AttachmentOffer&)>;
    using EventSink = std::function<void(const AttachmentEvent&)>;

    AttachmentTransferService(CoreExecutor& core, SendControl send_control, SendData send_data,
                              std::function<QString()> save_dir, OfferPolicy offer_policy,
                              EventSink event_sink);
    ~AttachmentTransferService();

    AttachmentTransferService(const AttachmentTransferService&) = delete;
    AttachmentTransferService& operator=(const AttachmentTransferService&) = delete;

    // Core thread: dispatch a MSG_FILE_* frame.
    void handleFrame(const fennec::protocol::Message& message);

    // Core thread: append an outgoing request. False when the queue is full (8).
    bool enqueue(const AttachmentRequest& request);

    // Core thread: cancel the active transfer (queue items are kept).
    void cancelActive();

    // Core thread: cancel everything, drop queue and delete partial receive files.
    void abort(const QString& reason);

    [[nodiscard]] bool isBusy() const;
    [[nodiscard]] std::size_t queueSize() const noexcept { return queue_.size(); }
    [[nodiscard]] std::optional<std::uint32_t> activeTransferId() const;

    static QString sanitizeFileName(const QString& raw);
    static QString uniquePath(const QString& directory, const QString& name);
    static QString resultText(std::uint8_t code);

private:
    struct SendState {
        AttachmentRequest request;
        std::uint32_t tid = 0;
        QString name;
        QString path;
        std::int64_t total = 0;
        std::int64_t bytes = 0;
        std::array<std::uint8_t, 32> sha{};
        std::unique_ptr<QFile> file;
        CoreExecutor::TimerId accept_timer = 0;
        CoreExecutor::TimerId result_timer = 0;
    };
    struct ReceiveState {
        AttachmentOffer offer;
        QString name;
        std::int64_t total = 0;
        std::int64_t bytes = 0;
        std::array<std::uint8_t, 32> sha{};
        std::unique_ptr<QFile> file;
        QCryptographicHash hash{QCryptographicHash::Sha256};
        QString temp_path;
        QString final_path;
    };

    void startNext();
    void startSend(AttachmentRequest request);
    void onHashReady(std::uint64_t generation, QByteArray sha, std::int64_t size,
                     QString error);
    void onAccept(const fennec::protocol::MsgFileAccept& accept);
    void sendNextChunk();
    void onResult(const fennec::protocol::MsgFileResult& result);
    void finishSend(AttachmentState state, const QString& error = {});
    void emitEvent(const AttachmentEvent& event) const;

    void onOffer(const fennec::protocol::MsgFileOffer& offer);
    void onData(const fennec::protocol::MsgFileData& data);
    void completeReceive();
    void failReceive(const QString& error, bool send_cancel);
    void cleanupReceive();
    void finishReceive(AttachmentState state, const QString& error = {});

    CoreExecutor& core_;
    SendControl send_control_;
    SendData send_data_;
    std::function<QString()> save_dir_;
    OfferPolicy offer_policy_;
    EventSink event_sink_;
    std::shared_ptr<std::atomic<bool>> alive_;
    std::deque<AttachmentRequest> queue_;
    std::unique_ptr<SendState> send_;
    std::unique_ptr<ReceiveState> receive_;
    std::uint64_t generation_ = 0;
    std::uint32_t next_tid_ = 1;
    bool starting_ = false;
};

}  // namespace fennec::domain