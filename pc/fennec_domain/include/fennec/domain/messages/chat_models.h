// Message-center domain models (protocol v2.0 / 0.40.0).
//
// These types are storage/UI neutral: the wire codec lives in fennec_protocol and the SQLite
// mapping lives in fennec_host. Text is UTF-8 via QString; sha256 is raw 32 bytes.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

namespace fennec::domain {

enum class MessageDirection : std::int32_t { In = 0, Out = 1 };
enum class MessageKind : std::int32_t { Text = 0, File = 1 };

// Text delivery. Incoming text is stored Delivered (it reached this device); outgoing
// text starts Sent and becomes Delivered on MSG_DELIVERED, Failed on disconnect.
enum class DeliveryState : std::int32_t { Sent = 0, Delivered = 1, Failed = 2 };

// Attachment state machine. Text messages keep TransferState::None.
enum class TransferState : std::int32_t {
    None = 0,
    Queued = 1,
    Sending = 2,
    WaitAccept = 3,
    Receiving = 4,
    Completed = 5,
    Failed = 6,
    Cancelled = 7,
};

struct AttachmentMeta {
    QString name;
    std::int64_t size = 0;
    QByteArray sha256;  // 32 bytes
    QString caption;
    QString local_path;
    QString mime;
    std::uint32_t transfer_id = 0;
    std::uint8_t purpose = 0;  // fennec::protocol::attachment::purpose
    QString thumbnail_path;    // local cache (may be empty)
};

struct ChatMessage {
    std::uint64_t id = 0;  // wire message id (per peer unique, non-zero)
    QString peer_key;
    MessageDirection direction = MessageDirection::In;
    MessageKind kind = MessageKind::Text;
    std::int64_t sent_at_ms = 0;
    std::uint64_t local_seq = 0;  // assigned by the repository, per-peer ascending
    QString text;
    std::optional<AttachmentMeta> attachment;
    DeliveryState delivery = DeliveryState::Sent;
    TransferState transfer = TransferState::None;
    bool seen = false;  // local unread only; never sent to the peer
};

struct Conversation {
    QString peer_key;   // Bluetooth address or LAN pcId
    QString peer_name;
    std::int64_t last_message_at_ms = 0;
    std::int32_t unread_count = 0;
};

}  // namespace fennec::domain