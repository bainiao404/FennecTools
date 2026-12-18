// Bridge between the per-link domain Session and the host-lifetime dual clipboard
// tables. The Session forwards protocol v3 clipboard-table frames here; the host keeps
// table state/persistence across reconnects and sends replies through the supplied
// thread-safe send callback (FrameWriter::send is mutex-protected).
#pragma once

#include <cstdint>
#include <functional>

#include "st/protocol/codec.h"

namespace st::domain {

class IClipboardTableLink {
public:
    using SendFn = std::function<bool(const st::protocol::Message&)>;

    virtual ~IClipboardTableLink() = default;

    // Called after a protocol-v3 HELLO when both sides advertise CLIPBOARD_TABLES.
    virtual void clipboardTableAttached(SendFn send, std::uint32_t peer_caps) = 0;
    // Called on BYE/close/reconnect before the Session is destroyed.
    virtual void clipboardTableDetached() = 0;
    virtual void clipboardTableMessage(const st::protocol::Message& message) = 0;
};

}  // namespace st::domain