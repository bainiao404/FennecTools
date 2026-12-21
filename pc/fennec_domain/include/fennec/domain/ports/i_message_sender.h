// Domain-level outbound frame port (plan v2 §3.4/§4.2).
//
// Session owns protocol state and must not include fennec_transport. The host adapts the
// QoS FrameWriter to this interface; lanes/status are mirrored here so the domain can
// reason about backpressure without seeing transport headers.
#pragma once

#include <functional>

#include "fennec/protocol/messages.h"

namespace fennec::domain {

enum class SendLane { Control = 0, Realtime = 1, Interactive = 2, Bulk = 3 };

enum class SendStatus {
    Queued,
    Backpressured,  // Control lane full: retry later (never drop control frames)
    Busy,           // Bulk credit/limits exhausted or interactive queue full
    LinkDown,
    EncodeError,
};

enum class WriteStatus {
    Ok,
    LinkDown,
    Error,
    Dropped,  // Realtime backlog trimming
};

// Invoked exactly once per enqueued frame, after it was written or the link failed.
using SendCompletion = std::function<void(WriteStatus)>;

class IMessageSender {
public:
    virtual ~IMessageSender() = default;

    // Thread-safe enqueue; the implementation owns sequence numbers and encoding.
    virtual SendStatus send(const fennec::protocol::Message& message, SendLane lane,
                            SendCompletion completion = {}) = 0;
};

}  // namespace fennec::domain