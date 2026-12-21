// Text message orchestration (protocol v2.0 MSG_TEXT / MSG_DELIVERED).
//
// Runs on the session core thread and is storage-neutral: persistence goes through
// MessageRepository, wire framing through fennec::protocol::MsgText. Inbound fragments are
// assembled per peer, validated as UTF-8, stored once (unread) and acknowledged by the
// caller with MSG_DELIVERED. Outbound text is stored before its frames are handed to the
// caller, so a send failure only flips delivery to Failed.
#pragma once

#include <QHash>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QVector>

#include <cstdint>
#include <functional>
#include <optional>

#include "fennec/domain/messages/message_repository.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

class MessageService {
public:
    using NowFn = std::function<std::int64_t()>;

    struct IncomingText {
        std::uint64_t id = 0;
        QString text;
    };

    struct OutgoingText {
        std::uint64_t id = 0;
        std::int64_t sent_at_ms = 0;
        QVector<fennec::protocol::MsgText> frames;
    };

    explicit MessageService(MessageRepository& repository, NowFn now = {});

    // Core thread. Returns the complete message exactly once (on FIN). Duplicates,
    // interleaved ids, invalid UTF-8, size violations and timeouts return nullopt with a
    // non-empty error (or silently for duplicates). Newly completed messages are stored
    // as In/Delivered/unseen.
    std::optional<IncomingText> acceptTextFrame(const QString& peer_key,
                                                const QString& peer_name,
                                                const fennec::protocol::MsgText& frame,
                                                QString* error = nullptr);

    // Core thread. Marks outgoing messages Delivered; unknown/inbound ids are ignored.
    void onDelivered(const QString& peer_key, const fennec::protocol::MsgDelivered& delivered);

    // Core thread. Stores an Out/Sent text row and returns its wire frames. Empty text or
    // text above Message::MaxTextBytes fails with an error.
    std::optional<OutgoingText> createText(const QString& peer_key, const QString& peer_name,
                                           const QString& text, QString* error = nullptr);

    // Core thread. Called after the frames were queued; failure flips the row to Failed.
    void markSent(const QString& peer_key, std::uint64_t id, bool ok);

    // Session-local id allocation: (unix_ms << 16) | counter, monotonic and non-zero.
    [[nodiscard]] std::uint64_t allocateId();

    // Drops in-flight fragment state (disconnect). Stored messages are untouched.
    void resetPeer(const QString& peer_key);
    void resetAll();

private:
    struct Partial {
        std::uint64_t id = 0;
        std::int64_t sent_at_ms = 0;
        std::uint32_t total = 0;
        QByteArray data;
        std::int64_t last_update_ms = 0;
    };

    [[nodiscard]] std::int64_t nowMs() const;
    [[nodiscard]] bool isRecentlySeen(const QString& peer_key, std::uint64_t id) const;
    void rememberId(const QString& peer_key, std::uint64_t id);
    void dropPartial(const QString& peer_key, const QString& reason);

    MessageRepository& repository_;
    NowFn now_;
    QHash<QString, Partial> partials_;
    QHash<QString, QSet<std::uint64_t>> recent_ids_;
    QHash<QString, QQueue<std::uint64_t>> recent_order_;
    std::uint16_t counter_ = 0;
    std::uint64_t last_id_ = 0;
};

}  // namespace fennec::domain