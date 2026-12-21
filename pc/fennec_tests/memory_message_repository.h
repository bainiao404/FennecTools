// Test-only in-memory MessageRepository with the same semantics as the SQLite one.
#pragma once

#include <QHash>
#include <QVector>

#include <algorithm>

#include "fennec/domain/messages/message_repository.h"

namespace fennec::test {

class MemoryMessageRepository final : public fennec::domain::MessageRepository {
public:
    void ensureConversation(const QString& peer_key, const QString& peer_name) override {
        auto& conversation = conversations_[peer_key];
        if (conversation.peer_key.isEmpty()) conversation.peer_key = peer_key;
        if (conversation.peer_name.isEmpty() || !peer_name.isEmpty()) {
            conversation.peer_name = peer_name.isEmpty() ? peer_key : peer_name;
        }
    }

    std::optional<fennec::domain::Conversation> conversation(
        const QString& peer_key) const override {
        const auto it = conversations_.constFind(peer_key);
        if (it == conversations_.constEnd()) return std::nullopt;
        return *it;
    }

    QVector<fennec::domain::Conversation> conversations() const override {
        QVector<fennec::domain::Conversation> out;
        out.reserve(conversations_.size());
        for (const auto& conversation : conversations_) out.push_back(conversation);
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
            const bool a_unread = a.unread_count > 0;
            const bool b_unread = b.unread_count > 0;
            if (a_unread != b_unread) return a_unread;
            if (a.unread_count != b.unread_count) return a.unread_count > b.unread_count;
            if (a.last_message_at_ms != b.last_message_at_ms) {
                return a.last_message_at_ms > b.last_message_at_ms;
            }
            return a.peer_key < b.peer_key;
        });
        return out;
    }

    bool hasMessage(const QString& peer_key, std::uint64_t id) const override {
        return indexOf(peer_key, id) >= 0;
    }

    std::uint64_t appendMessage(const fennec::domain::ChatMessage& message) override {
        if (hasMessage(message.peer_key, message.id)) return 0;
        auto& conversation = conversations_[message.peer_key];
        if (conversation.peer_key.isEmpty()) conversation.peer_key = message.peer_key;
        if (conversation.peer_name.isEmpty()) conversation.peer_name = message.peer_key;
        fennec::domain::ChatMessage row = message;
        row.local_seq = ++seq_[message.peer_key];
        messages_.push_back(row);
        conversation.last_message_at_ms =
            std::max(conversation.last_message_at_ms, message.sent_at_ms);
        if (message.direction == fennec::domain::MessageDirection::In && !message.seen) {
            ++conversation.unread_count;
        }
        return row.local_seq;
    }

    std::optional<fennec::domain::ChatMessage> message(const QString& peer_key,
                                                    std::uint64_t id) const override {
        const int index = indexOf(peer_key, id);
        if (index < 0) return std::nullopt;
        return messages_[index];
    }

    QVector<fennec::domain::ChatMessage> messages(const QString& peer_key,
                                               std::uint64_t before_local_seq,
                                               int limit) const override {
        QVector<fennec::domain::ChatMessage> out;
        for (const auto& message : messages_) {
            if (message.peer_key != peer_key) continue;
            if (before_local_seq != 0 && message.local_seq >= before_local_seq) continue;
            out.push_back(message);
        }
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
            return a.local_seq > b.local_seq;
        });
        if (static_cast<int>(out.size()) > limit) out.resize(limit);
        return out;
    }

    void updateDelivery(const QString& peer_key, std::uint64_t id,
                        fennec::domain::DeliveryState state) override {
        const int index = indexOf(peer_key, id);
        if (index >= 0) messages_[index].delivery = state;
    }

    void updateTransfer(const QString& peer_key, std::uint64_t id,
                        fennec::domain::TransferState state) override {
        const int index = indexOf(peer_key, id);
        if (index >= 0) messages_[index].transfer = state;
    }

    void updateAttachment(const QString& peer_key, std::uint64_t id,
                          const fennec::domain::AttachmentMeta& attachment) override {
        const int index = indexOf(peer_key, id);
        if (index >= 0) messages_[index].attachment = attachment;
    }

    std::uint64_t messageIdForTransfer(const QString& peer_key,
                                        std::uint32_t transfer_id) const override {
        if (transfer_id == 0) return 0;
        for (auto it = messages_.crbegin(); it != messages_.crend(); ++it) {
            if (it->peer_key == peer_key && it->attachment.has_value() &&
                it->attachment->transfer_id == transfer_id) {
                return it->id;
            }
        }
        return 0;
    }

    void markConversationSeen(const QString& peer_key) override {
        for (auto& message : messages_) {
            if (message.peer_key == peer_key &&
                message.direction == fennec::domain::MessageDirection::In) {
                message.seen = true;
            }
        }
        const auto it = conversations_.find(peer_key);
        if (it != conversations_.end()) it->unread_count = 0;
    }

private:
    int indexOf(const QString& peer_key, std::uint64_t id) const {
        for (int i = 0; i < messages_.size(); ++i) {
            if (messages_[i].peer_key == peer_key && messages_[i].id == id) return i;
        }
        return -1;
    }

    QHash<QString, fennec::domain::Conversation> conversations_;
    QHash<QString, std::uint64_t> seq_;
    QVector<fennec::domain::ChatMessage> messages_;
};

}  // namespace fennec::test