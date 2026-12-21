#include "fennec/domain/messages/chat_session_bridge.h"

#include <QDateTime>
#include <QFileInfo>

#include <algorithm>
#include <limits>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

TransferState map_state(AttachmentState state) {
    switch (state) {
        case AttachmentState::Queued: return TransferState::Queued;
        case AttachmentState::Sending: return TransferState::Sending;
        case AttachmentState::WaitAccept: return TransferState::WaitAccept;
        case AttachmentState::Receiving: return TransferState::Receiving;
        case AttachmentState::Completed: return TransferState::Completed;
        case AttachmentState::Failed: return TransferState::Failed;
        case AttachmentState::Cancelled: return TransferState::Cancelled;
    }
    return TransferState::None;
}

}  // namespace

ChatSessionBridge::ChatSessionBridge(MessageRepository& repository,
                                     MessageService& messages)
    : repository_(repository), messages_(messages) {}

void ChatSessionBridge::setPeer(QString peer_key, QString peer_name) {
    if (!peer_key_.isEmpty() && peer_key_ != peer_key) {
        messages_.resetPeer(peer_key_);
        last_states_.clear();
    }
    peer_key_ = std::move(peer_key);
    peer_name_ = std::move(peer_name);
    if (!peer_key_.isEmpty()) {
        repository_.ensureConversation(peer_key_,
                                       peer_name_.isEmpty() ? peer_key_ : peer_name_);
    }
}

void ChatSessionBridge::clearPeer() {
    if (!peer_key_.isEmpty()) messages_.resetPeer(peer_key_);
    last_states_.clear();
    peer_key_.clear();
    peer_name_.clear();
}

std::optional<MessageService::IncomingText> ChatSessionBridge::onText(
    const fennec::protocol::MsgText& frame, QString* error) {
    if (peer_key_.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("会话尚未建立");
        return std::nullopt;
    }
    return messages_.acceptTextFrame(peer_key_, peer_name_, frame, error);
}

void ChatSessionBridge::onDelivered(const fennec::protocol::MsgDelivered& delivered) {
    if (peer_key_.isEmpty()) return;
    messages_.onDelivered(peer_key_, delivered);
}

std::optional<MessageService::OutgoingText> ChatSessionBridge::createText(
    const QString& text, QString* error) {
    if (peer_key_.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("会话尚未建立");
        return std::nullopt;
    }
    return messages_.createText(peer_key_, peer_name_, text, error);
}

void ChatSessionBridge::markTextSent(std::uint64_t id, bool ok) {
    if (peer_key_.isEmpty()) return;
    messages_.markSent(peer_key_, id, ok);
}

std::uint8_t ChatSessionBridge::acceptOffer(const AttachmentOffer& offer) {
    using namespace fennec::protocol::attachment;
    if (offer.purpose != purpose::Chat) return accept_result::Accepted;
    if (peer_key_.isEmpty() || offer.message_id == 0) return accept_result::Declined;
    if (repository_.hasMessage(peer_key_, offer.message_id)) {
        return accept_result::Declined;  // replay
    }
    if (offer.name.isEmpty() || offer.sha256.size() != static_cast<int>(Sha256Bytes) ||
        offer.size < 0) {
        return accept_result::Declined;
    }

    ChatMessage message;
    message.id = offer.message_id;
    message.peer_key = peer_key_;
    message.direction = MessageDirection::In;
    message.kind = MessageKind::File;
    message.sent_at_ms = offer.sent_at_ms <=
                                 static_cast<std::uint64_t>(
                                     std::numeric_limits<std::int64_t>::max())
                             ? static_cast<std::int64_t>(offer.sent_at_ms)
                             : nowMs();
    message.delivery = DeliveryState::Sent;
    message.transfer = TransferState::Receiving;
    message.seen = false;

    AttachmentMeta attachment;
    attachment.name = offer.name;
    attachment.size = offer.size;
    attachment.sha256 = offer.sha256;
    attachment.caption = offer.caption;
    attachment.transfer_id = offer.transfer_id;
    attachment.purpose = purpose::Chat;
    message.attachment = std::move(attachment);

    if (repository_.appendMessage(message) == 0) return accept_result::Declined;
    return accept_result::Accepted;
}

ChatSessionBridge::AttachmentUpdate ChatSessionBridge::onAttachmentEvent(
    const AttachmentEvent& event) {
    if (peer_key_.isEmpty() || event.purpose != fennec::protocol::attachment::purpose::Chat ||
        event.message_id == 0) {
        return {};
    }
    const auto message = find(event.message_id);
    if (!message.has_value()) return {};

    const TransferState transfer = map_state(event.state);
    DeliveryState delivery = message->delivery;
    if (transfer == TransferState::Completed) {
        delivery = DeliveryState::Delivered;
    } else if (transfer == TransferState::Failed || transfer == TransferState::Cancelled) {
        delivery = DeliveryState::Failed;
    }

    bool changed = message->transfer != transfer || message->delivery != delivery;
    if (event.transfer_id != 0) {
        const auto it = last_states_.find(event.transfer_id);
        if (it != last_states_.end() && it.value() == event.state &&
            transfer == message->transfer && delivery == message->delivery) {
            return {};
        }
        last_states_[event.transfer_id] = event.state;
    }

    AttachmentMeta meta = message->attachment.value_or(AttachmentMeta{});
    bool meta_changed = false;
    const auto assign = [&meta_changed](auto& field, const auto& value) {
        if (field != value) {
            field = value;
            meta_changed = true;
        }
    };
    if (!meta.name.isEmpty() && !event.file_name.isEmpty()) {
        assign(meta.name, event.file_name);
    } else if (meta.name.isEmpty()) {
        assign(meta.name, event.file_name);
    }
    if (meta.size == 0 && event.total_bytes > 0) assign(meta.size, event.total_bytes);
    if (event.transfer_id != 0) assign(meta.transfer_id, event.transfer_id);
    if (!event.sha256.isEmpty()) assign(meta.sha256, event.sha256);
    if (!event.caption.isEmpty()) assign(meta.caption, event.caption);
    if (!event.final_path.isEmpty()) assign(meta.local_path, event.final_path);
    if (meta.purpose == 0) assign(meta.purpose, event.purpose);
    if (meta_changed) repository_.updateAttachment(peer_key_, event.message_id, meta);

    if (changed) updateTransfer(*message, transfer, delivery);
    AttachmentUpdate update;
    update.changed = changed || meta_changed;
    if (transfer == TransferState::Completed &&
        message->direction == MessageDirection::In) {
        update.ack = event.message_id;
    }
    return update;
}

std::optional<AttachmentRequest> ChatSessionBridge::prepareOutgoingFile(
    const QString& path, const QString& caption, QString* error) {
    if (peer_key_.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("会话尚未建立");
        return std::nullopt;
    }
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable()) {
        if (error != nullptr) *error = QStringLiteral("文件不存在或不可读");
        return std::nullopt;
    }

    ChatMessage message;
    message.id = messages_.allocateId();
    message.peer_key = peer_key_;
    message.direction = MessageDirection::Out;
    message.kind = MessageKind::File;
    message.sent_at_ms = nowMs();
    message.delivery = DeliveryState::Sent;
    message.transfer = TransferState::Queued;
    message.seen = true;  // outgoing rows are always "seen"

    AttachmentMeta attachment;
    attachment.name = AttachmentTransferService::sanitizeFileName(info.fileName());
    attachment.size = info.size();
    attachment.caption = caption;
    attachment.local_path = info.absoluteFilePath();
    attachment.purpose = fennec::protocol::attachment::purpose::Chat;
    message.attachment = std::move(attachment);

    if (repository_.appendMessage(message) == 0) {
        if (error != nullptr) *error = QStringLiteral("无法保存消息");
        return std::nullopt;
    }

    AttachmentRequest request;
    request.path = info.absoluteFilePath();
    request.caption = caption;
    request.message_id = message.id;
    request.purpose = fennec::protocol::attachment::purpose::Chat;
    return request;
}

void ChatSessionBridge::markFileFailed(std::uint64_t message_id, const QString& error) {
    Q_UNUSED(error);
    const auto message = find(message_id);
    if (!message.has_value()) return;
    updateTransfer(*message, TransferState::Failed, DeliveryState::Failed);
}

void ChatSessionBridge::reset() {
    if (!peer_key_.isEmpty()) messages_.resetPeer(peer_key_);
    last_states_.clear();
}

std::optional<ChatMessage> ChatSessionBridge::find(std::uint64_t message_id) const {
    if (peer_key_.isEmpty()) return std::nullopt;
    return repository_.message(peer_key_, message_id);
}

std::int64_t ChatSessionBridge::nowMs() const {
    return QDateTime::currentMSecsSinceEpoch();
}

void ChatSessionBridge::updateTransfer(const ChatMessage& message, TransferState state,
                                       DeliveryState delivery) {
    if (message.transfer != state) repository_.updateTransfer(peer_key_, message.id, state);
    if (message.delivery != delivery) {
        repository_.updateDelivery(peer_key_, message.id, delivery);
    }
}

}  // namespace fennec::domain