#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerChatHandlers() {
    frame_router_.on<fennec::protocol::MsgText>([this](const fennec::protocol::MsgText& text) {
        if (chat_ == nullptr) return;
        QString error;
        const auto incoming = chat_->onText(text, &error);
        if (incoming.has_value()) {
            fennec::protocol::MsgDelivered ack;
            ack.ids.push_back(incoming->id);
            sendControl(ack);
            emit chatChanged(peer_key_);
        } else if (!error.isEmpty()) {
            qWarning().noquote() << "[chat] MSG_TEXT rejected:" << error;
        }
    });
    frame_router_.on<fennec::protocol::MsgDelivered>(
        [this](const fennec::protocol::MsgDelivered& delivered) {
            if (chat_ == nullptr) return;
            chat_->onDelivered(delivered);
            emit chatChanged(peer_key_);
        });
    // MsgTyping is intentionally ignored.

    const FrameRouter::Handler attachment_handler = [this](const fennec::protocol::Message& message) {
        if (attachments_ != nullptr) attachments_->handleFrame(message);
    };
    frame_router_.onRaw<fennec::protocol::MsgFileOffer>(attachment_handler);
    frame_router_.onRaw<fennec::protocol::MsgFileAccept>(attachment_handler);
    frame_router_.onRaw<fennec::protocol::MsgFileData>(attachment_handler);
    frame_router_.onRaw<fennec::protocol::MsgFileCancel>(attachment_handler);
    frame_router_.onRaw<fennec::protocol::MsgFileResult>(attachment_handler);
}

}  // namespace fennec::domain
