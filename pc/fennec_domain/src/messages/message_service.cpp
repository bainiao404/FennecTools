#include "fennec/domain/messages/message_service.h"

#include <QDateTime>
#include <QStringDecoder>

#include <algorithm>
#include <limits>
#include <utility>

#include "fennec/protocol/constants.h"
#include "fennec/protocol/text_splitter.h"

namespace fennec::domain {
namespace {

constexpr int kMaxRecentIds = 1024;
constexpr std::int64_t kPartialTimeoutMs = 30000;

QString utf8_error_text() { return QStringLiteral("MSG_TEXT 内容不是合法 UTF-8"); }

}  // namespace

MessageService::MessageService(MessageRepository& repository, NowFn now)
    : repository_(repository),
      now_(now ? std::move(now)
               : NowFn([]() { return QDateTime::currentMSecsSinceEpoch(); })) {}

std::int64_t MessageService::nowMs() const { return now_(); }

bool MessageService::isRecentlySeen(const QString& peer_key, std::uint64_t id) const {
    const auto it = recent_ids_.constFind(peer_key);
    return it != recent_ids_.constEnd() && it->contains(id);
}

void MessageService::rememberId(const QString& peer_key, std::uint64_t id) {
    auto& set = recent_ids_[peer_key];
    auto& order = recent_order_[peer_key];
    if (set.contains(id)) return;
    set.insert(id);
    order.enqueue(id);
    while (order.size() > kMaxRecentIds) {
        set.remove(order.dequeue());
    }
}

void MessageService::dropPartial(const QString& peer_key, const QString& reason) {
    Q_UNUSED(reason);
    partials_.remove(peer_key);
}

std::optional<MessageService::IncomingText> MessageService::acceptTextFrame(
    const QString& peer_key, const QString& peer_name, const fennec::protocol::MsgText& frame,
    QString* error) {
    if (error != nullptr) error->clear();
    const auto fail = [error](const QString& text) -> std::optional<IncomingText> {
        if (error != nullptr) *error = text;
        return std::nullopt;
    };

    if (peer_key.isEmpty()) return fail(QStringLiteral("会话缺少对端标识"));
    repository_.ensureConversation(peer_key, peer_name.isEmpty() ? peer_key : peer_name);
    if (frame.id == 0 ||
        frame.id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return fail(QStringLiteral("MSG_TEXT id 越界"));
    }
    if (frame.sent_at_ms >
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return fail(QStringLiteral("MSG_TEXT sentAt 越界"));
    }
    if (frame.total < 1 || frame.total > fennec::protocol::message::MaxTextBytes) {
        return fail(QStringLiteral("MSG_TEXT total 越界"));
    }
    if (frame.data.size() > fennec::protocol::message::MaxTextChunkBytes ||
        frame.data.size() > frame.total) {
        return fail(QStringLiteral("MSG_TEXT 数据块越界"));
    }

    // Replays and duplicate ids are dropped silently (the stored row is authoritative).
    if (isRecentlySeen(peer_key, frame.id) || repository_.hasMessage(peer_key, frame.id)) {
        return std::nullopt;
    }

    const std::int64_t now = nowMs();
    auto it = partials_.find(peer_key);
    if (it != partials_.end() && it->id != frame.id) {
        // Protocol requires one contiguous fragment stream per peer.
        dropPartial(peer_key, QStringLiteral("新的 MSG_TEXT 打断了未完成分片"));
        it = partials_.end();
    }
    if (it != partials_.end() && now - it->last_update_ms > kPartialTimeoutMs) {
        dropPartial(peer_key, QStringLiteral("MSG_TEXT 分片超时"));
        it = partials_.end();
    }
    if (it == partials_.end()) {
        Partial partial;
        partial.id = frame.id;
        partial.sent_at_ms = static_cast<std::int64_t>(frame.sent_at_ms);
        partial.total = frame.total;
        partial.last_update_ms = now;
        it = partials_.insert(peer_key, std::move(partial));
    } else {
        if (it->sent_at_ms != static_cast<std::int64_t>(frame.sent_at_ms) ||
            it->total != frame.total) {
            dropPartial(peer_key, QStringLiteral("MSG_TEXT 分片元数据不一致"));
            return fail(QStringLiteral("MSG_TEXT 分片元数据不一致"));
        }
        it->last_update_ms = now;
    }

    it->data.append(reinterpret_cast<const char*>(frame.data.data()),
                    static_cast<qsizetype>(frame.data.size()));
    if (static_cast<std::uint32_t>(it->data.size()) > it->total) {
        dropPartial(peer_key, QStringLiteral("MSG_TEXT 数据超过 total"));
        return fail(QStringLiteral("MSG_TEXT 数据超过 total"));
    }
    if (!frame.fin) return std::nullopt;
    if (static_cast<std::uint32_t>(it->data.size()) != it->total) {
        dropPartial(peer_key, QStringLiteral("MSG_TEXT FIN 时字节数不足"));
        return fail(QStringLiteral("MSG_TEXT FIN 时字节数不足"));
    }

    const QByteArray data = it->data;
    const std::uint64_t id = it->id;
    const std::int64_t sent_at = it->sent_at_ms;
    partials_.remove(peer_key);

    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder.decode(data);
    if (decoder.hasError()) return fail(utf8_error_text());
    if (text.contains(QChar::Null)) return fail(utf8_error_text());

    ChatMessage message;
    message.id = id;
    message.peer_key = peer_key;
    message.direction = MessageDirection::In;
    message.kind = MessageKind::Text;
    message.sent_at_ms = sent_at;
    message.text = text;
    message.delivery = DeliveryState::Delivered;
    message.transfer = TransferState::None;
    message.seen = false;

    const std::uint64_t seq = repository_.appendMessage(message);
    if (seq == 0) return std::nullopt;  // lost a race with a replay; already stored
    rememberId(peer_key, id);
    return IncomingText{id, text};
}

void MessageService::onDelivered(const QString& peer_key,
                                 const fennec::protocol::MsgDelivered& delivered) {
    for (const auto id : delivered.ids) {
        if (id == 0 ||
            id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            continue;
        }
        const auto message = repository_.message(peer_key, id);
        if (!message.has_value() || message->peer_key != peer_key ||
            message->direction != MessageDirection::Out) {
            continue;
        }
        repository_.updateDelivery(peer_key, id, DeliveryState::Delivered);
    }
}

std::optional<MessageService::OutgoingText> MessageService::createText(
    const QString& peer_key, const QString& peer_name, const QString& text, QString* error) {
    if (error != nullptr) error->clear();
    const auto fail = [error](const QString& why) -> std::optional<OutgoingText> {
        if (error != nullptr) *error = why;
        return std::nullopt;
    };

    if (peer_key.isEmpty()) return fail(QStringLiteral("会话缺少对端标识"));
    repository_.ensureConversation(peer_key, peer_name.isEmpty() ? peer_key : peer_name);
    if (text.isEmpty()) return fail(QStringLiteral("消息不能为空"));
    const QByteArray utf8 = text.toUtf8();
    if (utf8.isEmpty() || utf8.size() > static_cast<int>(fennec::protocol::message::MaxTextBytes)) {
        return fail(QStringLiteral("消息超过 16 KiB 上限"));
    }

    OutgoingText outgoing;
    outgoing.sent_at_ms = nowMs();
    ChatMessage message;
    message.peer_key = peer_key;
    message.direction = MessageDirection::Out;
    message.kind = MessageKind::Text;
    message.sent_at_ms = outgoing.sent_at_ms;
    message.text = text;
    message.delivery = DeliveryState::Sent;
    message.transfer = TransferState::None;

    for (int attempt = 0; attempt < 4; ++attempt) {
        message.id = allocateId();
        const std::uint64_t seq = repository_.appendMessage(message);
        if (seq != 0) {
            outgoing.id = message.id;
            break;
        }
    }
    if (outgoing.id == 0) return fail(QStringLiteral("无法分配消息 id"));
    rememberId(peer_key, outgoing.id);

    const auto chunks =
        fennec::protocol::split_text(std::string(utf8.constData(), static_cast<std::size_t>(utf8.size())),
                                 fennec::protocol::message::MaxTextChunkBytes);
    outgoing.frames.reserve(static_cast<int>(chunks.size()));
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        fennec::protocol::MsgText frame;
        frame.id = outgoing.id;
        frame.sent_at_ms = static_cast<std::uint64_t>(outgoing.sent_at_ms);
        frame.total = static_cast<std::uint32_t>(utf8.size());
        frame.fin = i + 1 == chunks.size();
        frame.data = chunks[i];
        outgoing.frames.push_back(std::move(frame));
    }
    return outgoing;
}

void MessageService::markSent(const QString& peer_key, std::uint64_t id, bool ok) {
    if (ok) return;
    const auto message = repository_.message(peer_key, id);
    if (!message.has_value() || message->direction != MessageDirection::Out) return;
    repository_.updateDelivery(peer_key, id, DeliveryState::Failed);
}

std::uint64_t MessageService::allocateId() {
    std::int64_t ms = nowMs();
    if (ms <= 0) ms = 1;
    ++counter_;
    std::uint64_t id = (static_cast<std::uint64_t>(ms) << 16) |
                       static_cast<std::uint64_t>(counter_ & 0xFFFFu);
    if (id <= last_id_) id = last_id_ + 1;
    if (id == 0) id = 1;
    last_id_ = id;
    return id;
}

void MessageService::resetPeer(const QString& peer_key) {
    partials_.remove(peer_key);
    recent_ids_.remove(peer_key);
    recent_order_.remove(peer_key);
}

void MessageService::resetAll() {
    partials_.clear();
    recent_ids_.clear();
    recent_order_.clear();
}

}  // namespace fennec::domain