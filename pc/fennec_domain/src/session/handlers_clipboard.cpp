#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerClipboardHandlers() {
    auto forward_clipboard_table = [this](const auto& message) {
        if (clipboard_table_link_ != nullptr) {
            clipboard_table_link_->clipboardTableMessage(fennec::protocol::Message{message});
        }
    };
    frame_router_.on<fennec::protocol::ClipboardTableSnapshot>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableDelta>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableItemRequest>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableItem>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableItemAck>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableOp>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableResult>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardPasteByEntry>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardPasteResult>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardApplyEntry>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardApplyResult>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardApplyContent>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardContentResult>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableImport>(forward_clipboard_table);
    frame_router_.on<fennec::protocol::ClipboardTableImportResult>(forward_clipboard_table);
}

}  // namespace fennec::domain
