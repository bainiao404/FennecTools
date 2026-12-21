#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerSystemHandlers() {
    frame_router_.on<fennec::protocol::Hello>([this](const fennec::protocol::Hello& hello) {
        if (hello.version != fennec::protocol::kProtocolVersion) {
            qWarning().noquote() << "[session] protocol version mismatch:" << hello.version;
            sendControl(fennec::protocol::Bye{fennec::protocol::bye_reason::VersionMismatch});
            finish(QStringLiteral("version mismatch"));
            return;
        }
        if (handshake_timer_ != 0) {
            core_.cancel(handshake_timer_);
            handshake_timer_ = 0;
        }
        sendControl(fennec::protocol::Ready{});
        handshake_done_ = true;
        peer_caps_ = hello.caps;
        qInfo().noquote() << "[session] peer HELLO:" << QString::fromStdString(hello.name)
                          << "ver=" << hello.version << "caps=0x"
                          << QString::number(hello.caps, 16);
        emit handshakeCompleted(QString::fromStdString(hello.name), hello.version, hello.caps);
        if (clipboard_table_link_ != nullptr) {
            if ((hello.caps & fennec::protocol::caps::ClipboardTables) != 0) {
                clipboard_table_link_->clipboardTableAttached(
                    [this](const fennec::protocol::Message& message) {
                        const bool bulk =
                            std::holds_alternative<fennec::protocol::ClipboardTableItem>(message);
                        const auto status = sender_.send(
                            message, bulk ? SendLane::Bulk : SendLane::Control);
                        return status == SendStatus::Queued;
                    },
                    hello.caps);
            } else {
                clipboard_table_link_->clipboardTableDetached();
            }
        }
        if (audio_session_ != nullptr) {
            audio_session_->setPeerCaps(hello.caps);
            audio_session_->setHandshakeDone(true);
        }
        if ((hello.caps & fennec::protocol::caps::Lan) != 0) sendLanInfo();
        // Taskbar is PC→phone static capability; Android 0.38 does not advertise the bit
        // yet still consumes TASKBAR_SYNC, so do not gate the push on peer caps.
        if (taskbar_session_ != nullptr) {
            taskbar_session_->setHandshakeDone(true);
            taskbar_session_->setSessionActive(true);
        }
        if (folder_session_ != nullptr &&
            (hello.caps & fennec::protocol::caps::Folder) != 0) {
            folder_session_->setSessionActive(true);
        }
        if (folder_sync_ != nullptr &&
            (hello.caps & fennec::protocol::caps::FolderSync) != 0) {
            folder_sync_->setSessionActive(true);
        }
        if (tile_session_ != nullptr && (hello.caps & fennec::protocol::caps::Tiles) != 0) {
            tile_session_->set_session_active(true);
        }
        if (chat_ != nullptr) {
            if (peer_key_.isEmpty()) {
                peer_key_ = QStringLiteral("peer:") + QString::fromStdString(hello.name);
                qWarning().noquote() << "[chat] peer identity missing; fallback key"
                                     << peer_key_;
            }
            peer_name_ = QString::fromStdString(hello.name);
            chat_->setPeer(peer_key_, peer_name_);
        }
    });

    frame_router_.onRaw<fennec::protocol::LanInfoRequest>(
        [this](const fennec::protocol::Message&) { sendLanInfo(); });


    frame_router_.on<fennec::protocol::Ping>([this](const fennec::protocol::Ping& ping) {
        sendControl(fennec::protocol::Pong{ping.timestamp});
    });


    frame_router_.on<fennec::protocol::Bye>([this](const fennec::protocol::Bye& bye) {
        qInfo() << "[session] BYE reason=" << bye.reason;
        finish(QStringLiteral("peer BYE"));
    });
}

}  // namespace fennec::domain
