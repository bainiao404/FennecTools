#include "fennec/host/chat/chat_controller.h"

#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace fennec::host {

ChatController::ChatController(fennec::domain::MessageRepository& repository,
                               QString thumbnail_dir, QObject* parent)
    : QObject(parent),
      repository_(repository),
      thumbnails_(std::move(thumbnail_dir)) {
    thumbnails_.prune();
}

void ChatController::setSendHandlers(SendTextFn send_text, SendAttachmentFn send_attachment) {
    send_text_ = std::move(send_text);
    send_attachment_ = std::move(send_attachment);
}

QVector<fennec::domain::Conversation> ChatController::conversations() const {
    return repository_.conversations();
}

QVector<fennec::domain::ChatMessage> ChatController::messages(const QString& peer_key,
                                                          std::uint64_t before_local_seq,
                                                          int limit) {
    auto messages = repository_.messages(peer_key, before_local_seq, limit);
    for (auto& message : messages) {
        if (message.kind != fennec::domain::MessageKind::File ||
            !message.attachment.has_value()) {
            continue;
        }
        auto& attachment = *message.attachment;
        if (attachment.local_path.isEmpty()) continue;
        const QString thumbnail = thumbnails_.ensureThumbnail(attachment.local_path);
        if (!thumbnail.isEmpty() && attachment.thumbnail_path != thumbnail) {
            attachment.thumbnail_path = thumbnail;
            repository_.updateAttachment(peer_key, message.id, attachment);
        }
    }
    return messages;
}

void ChatController::onAttachmentProgress(const QString& peer_key,
                                           std::uint64_t message_id, qint64 bytes_done,
                                           qint64 total_bytes) {
    if (message_id == 0 || total_bytes <= 0) return;
    const int percent = static_cast<int>(
        std::clamp<qint64>(bytes_done, 0, total_bytes) * 100 / total_bytes);
    emit attachmentProgress(peer_key, message_id, percent);
}

void ChatController::markSeen(const QString& peer_key) {
    repository_.markConversationSeen(peer_key);
    emit conversationsChanged();
    emit messagesChanged(peer_key);
}

bool ChatController::sendText(const QString& peer_key, const QString& text, QString* error) {
    if (error != nullptr) error->clear();
    if (!send_text_) {
        if (error != nullptr) *error = QStringLiteral("消息发送通道不可用");
        return false;
    }
    const bool ok = send_text_(peer_key, text, error);
    if (ok) {
        emit conversationsChanged();
        emit messagesChanged(peer_key);
    }
    return ok;
}

bool ChatController::sendAttachment(const QString& peer_key, const QString& path,
                                    const QString& caption, QString* error) {
    if (error != nullptr) error->clear();
    if (!send_attachment_) {
        if (error != nullptr) *error = QStringLiteral("附件发送通道不可用");
        return false;
    }
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable()) {
        if (error != nullptr) *error = QStringLiteral("文件不存在或不可读");
        return false;
    }
    const bool ok = send_attachment_(peer_key, info.absoluteFilePath(), caption, error);
    if (ok) {
        emit conversationsChanged();
        emit messagesChanged(peer_key);
    }
    return ok;
}

void ChatController::onPeerActivity(const QString& peer_key) {
    const auto conversation = repository_.conversation(peer_key);
    const QString peer_name = conversation.has_value() && !conversation->peer_name.isEmpty()
                                  ? conversation->peer_name
                                  : peer_key;

    const auto newest = repository_.messages(peer_key, 0, 1);
    if (!newest.isEmpty()) {
        const auto& message = newest.front();
        if (message.direction == fennec::domain::MessageDirection::In && !message.seen) {
            if (last_notified_.value(peer_key, 0) != message.id) {
                last_notified_[peer_key] = message.id;
                QString preview;
                if (message.kind == fennec::domain::MessageKind::Text) {
                    preview = message.text.simplified();
                    if (preview.size() > 80) preview = preview.left(80) + QStringLiteral("…");
                } else {
                    const QString name = message.attachment.has_value()
                                             ? message.attachment->name
                                             : QStringLiteral("附件");
                    preview = QStringLiteral("收到附件：") + name;
                }
                emit messageReceived(peer_key, peer_name, preview);
            }
        }
    }
    emit conversationsChanged();
    emit messagesChanged(peer_key);
}

}  // namespace fennec::host