#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerTaskbarTileHandlers() {
    frame_router_.on<fennec::protocol::TaskbarAction>(
        [this](const fennec::protocol::TaskbarAction& action) {
            if (taskbar_session_ != nullptr) taskbar_session_->handleAction(action);
        });
    frame_router_.on<fennec::protocol::TaskbarIconRequest>(
        [this](const fennec::protocol::TaskbarIconRequest& request) {
            if (taskbar_session_ != nullptr) taskbar_session_->handleIconRequest(request);
        });
    frame_router_.on<fennec::protocol::TileAction>([this](const fennec::protocol::TileAction& action) {
        if (tile_session_ != nullptr) tile_session_->handle_action(action);
    });
    frame_router_.on<fennec::protocol::TileIconRequest>(
        [this](const fennec::protocol::TileIconRequest& request) {
            if (tile_session_ != nullptr) tile_session_->handle_icon_request(request);
        });
}

}  // namespace fennec::domain
