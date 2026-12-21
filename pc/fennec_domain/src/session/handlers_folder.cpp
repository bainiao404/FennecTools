#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerFolderHandlers() {
    const FrameRouter::Handler folder_handler = [this](const fennec::protocol::Message& message) {
        qInfo() << "[session] FOLDER frame received, active=" << (folder_session_ != nullptr);
        if (folder_session_ != nullptr) folder_session_->handleFrame(message);
    };
    frame_router_.onRaw<fennec::protocol::FolderListRequest>(folder_handler);
    frame_router_.onRaw<fennec::protocol::FolderAction>(folder_handler);
    frame_router_.onRaw<fennec::protocol::FolderThumbRequest>(folder_handler);
    frame_router_.onRaw<fennec::protocol::FolderPreviewRequest>(folder_handler);

    const FrameRouter::Handler sync_handler = [this](const fennec::protocol::Message& message) {
        if (folder_sync_ != nullptr) folder_sync_->handleFrame(message);
    };
    frame_router_.onRaw<fennec::protocol::SyncBegin>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncHashReq>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncMkdir>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncDelete>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncPullReq>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncPushBegin>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncFileData>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncFileResult>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncEnd>(sync_handler);
    frame_router_.onRaw<fennec::protocol::SyncCancel>(sync_handler);
}

}  // namespace fennec::domain
