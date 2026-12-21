// Core-thread chat bridge: turns routed MSG_* frames into repository rows and attachment
// state, without touching sockets or UI. Session owns one bridge per link and forwards
// text frames, attachment offers/events and delivery receipts.
#pragma once

#include <QHash>
#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

#include "fennec/domain/attachments/attachment_transfer_service.h"
#include "fennec/domain/messages/message_repository.h"
#include "fennec/domain/messages/message_service.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

class ChatSessionBridge {
public:
    ChatSessionBridge(MessageRepository& repository, MessageService& messages);

    // Core thread. Called when the link is established / HELLO names the peer.
    void setPeer(QString peer_key, QString peer_name);
    void clearPeer();
    [[nodiscard]] QString peerKey() const { return peer_key_; }
    [[nodiscard]] QString peerName() const { return peer_name_; }

    // Inbound text fragment -> stored message id that must be acknowledged.
    std::optional<MessageService::IncomingText> onText(
        const fennec::protocol::MsgText& frame, QString* error = {});

    void onDelivered(const fennec::protocol::MsgDelivered& delivered);

    // Outgoing text (stored before frames are sent).
    std::optional<MessageService::OutgoingText> createText(const QString& text,
                                                           QString* error = {});
    void markTextSent(std::uint64_t id, bool ok);

    // Attachment engine policy: chat offers are persisted here; folder downloads pass
    // through untouched. Returns fennec::protocol::attachment::accept_result.
    std::uint8_t acceptOffer(const AttachmentOffer& offer);

    // Attachment engine event -> repository update. `ack` is a message id that must be
// acknowledged with MSG_DELIVERED (incoming chat file completed); `changed` is true when
// a row/metadata field actually changed (drives UI refresh; progress spam stays silent).
    struct AttachmentUpdate {
        std::optional<std::uint64_t> ack;
        bool changed = false;
    };
    AttachmentUpdate onAttachmentEvent(const AttachmentEvent& event);

    // Creates the Out/File row and fills request.message_id/purpose. The engine is then
    // expected to enqueue it; false means the row could not be stored.
    std::optional<AttachmentRequest> prepareOutgoingFile(const QString& path,
                                                         const QString& caption,
                                                         QString* error = {});
    void markFileFailed(std::uint64_t message_id, const QString& error);

    // Peer went offline: drop fragment state and per-transfer event cache.
    void reset();

private:
    [[nodiscard]] std::optional<ChatMessage> find(std::uint64_t message_id) const;
    [[nodiscard]] std::int64_t nowMs() const;
    void updateTransfer(const ChatMessage& message, TransferState state,
                        DeliveryState delivery);

    MessageRepository& repository_;
    MessageService& messages_;
    QString peer_key_;
    QString peer_name_;
    QHash<std::uint32_t, AttachmentState> last_states_;
};

}  // namespace fennec::domain