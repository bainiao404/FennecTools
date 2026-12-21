// Per-session tile-board service (protocol v2.2): sends the layout document, serves
// icon requests, validates + executes tile actions on the PC, and returns results.
//
// Threading: all methods run on the CoreExecutor thread. Icon extraction is asynchronous
// (host callback on any thread); completion is posted back to the core thread.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

struct TileDocumentSnapshot {
    std::uint32_t revision = 0;
    std::vector<std::uint8_t> payload;
};

using TileIconCallback = std::function<void(std::optional<std::string> png, bool error)>;

// PC-side callbacks supplied by AppController.
struct TileHost {
    std::function<TileDocumentSnapshot()> document;
    std::function<void(std::string icon_id, TileIconCallback)> request_icon;
    std::function<std::uint8_t(std::string board_id, std::uint16_t tile_id)> perform_action;

    [[nodiscard]] bool valid() const noexcept {
        return document && request_icon && perform_action;
    }
};

class TileSession {
public:
    using ControlSend = std::function<void(const fennec::protocol::Message&)>;
    using IconSend = std::function<bool(const fennec::protocol::Message&)>;

    TileSession(CoreExecutor& core, ControlSend send_control, IconSend send_icon, TileHost host);
    ~TileSession();

    TileSession(const TileSession&) = delete;
    TileSession& operator=(const TileSession&) = delete;

    // Handshake completed (peer declared caps.Tiles): send the current document.
    void set_session_active(bool active);
    // Layout saved on PC: resend the full document when active.
    void notify_layout_changed();

    void handle_action(const fennec::protocol::TileAction& action);
    void handle_icon_request(const fennec::protocol::TileIconRequest& request);

    // Session teardown: drop late icon callbacks.
    void reset();

private:
    void send_sync();
    void send_icon_frames(const std::string& icon_id, const std::string& png);

    CoreExecutor& core_;
    ControlSend send_control_;
    IconSend send_icon_;
    TileHost host_;
    bool active_ = false;
    std::uint64_t icon_generation_ = 0;
    std::shared_ptr<bool> alive_;
};

}  // namespace fennec::domain