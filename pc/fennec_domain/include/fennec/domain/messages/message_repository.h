// Message persistence contract. Implementations must be safe to call from the session
// core thread and from UI/query threads (the SQLite implementation serializes access).
#pragma once

#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

#include "fennec/domain/messages/chat_models.h"

namespace fennec::domain {

class MessageRepository {
public:
    virtual ~MessageRepository() = default;

    // Creates the conversation when absent, otherwise refreshes the display name.
    virtual void ensureConversation(const QString& peer_key, const QString& peer_name) = 0;

    [[nodiscard]] virtual std::optional<Conversation> conversation(
        const QString& peer_key) const = 0;

    // Conversations with unread first (unread_count desc), then last_message_at desc.
    [[nodiscard]] virtual QVector<Conversation> conversations() const = 0;

    // True when this peer already has a message with the wire id (dedupe/replay guard).
    [[nodiscard]] virtual bool hasMessage(const QString& peer_key,
                                          std::uint64_t id) const = 0;

    // Assigns local_seq, inserts the message row + attachment (if any), updates the
    // conversation last_message_at and unread_count atomically, and returns local_seq.
    // Returns 0 when the id already exists for this peer.
    virtual std::uint64_t appendMessage(const ChatMessage& message) = 0;

    // Wire ids are only unique inside a conversation, so lookups are peer-scoped.
    [[nodiscard]] virtual std::optional<ChatMessage> message(const QString& peer_key,
                                                             std::uint64_t id) const = 0;

    // Newest first, strictly older than before_local_seq (0 = from the newest).
    [[nodiscard]] virtual QVector<ChatMessage> messages(const QString& peer_key,
                                                        std::uint64_t before_local_seq,
                                                        int limit) const = 0;

    virtual void updateDelivery(const QString& peer_key, std::uint64_t id,
                                DeliveryState state) = 0;
    virtual void updateTransfer(const QString& peer_key, std::uint64_t id,
                                TransferState state) = 0;

    // Fills in attachment transfer metadata (local path, mime, thumbnail, ...).
    virtual void updateAttachment(const QString& peer_key, std::uint64_t id,
                                  const AttachmentMeta& attachment) = 0;

    // Maps a transfer id to its chat message id (0 when not a chat file).
    [[nodiscard]] virtual std::uint64_t messageIdForTransfer(const QString& peer_key,
                                                             std::uint32_t transfer_id) const = 0;

    // Clears unread_count and marks all inbound messages seen.
    virtual void markConversationSeen(const QString& peer_key) = 0;
};

}  // namespace fennec::domain