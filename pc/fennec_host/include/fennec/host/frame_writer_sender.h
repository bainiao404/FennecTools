// Adapts the transport QoS FrameWriter to fennec::domain::IMessageSender so Session and
// other domain state machines never include fennec_transport headers.
#pragma once

#include "fennec/domain/ports/i_message_sender.h"

namespace fennec::transport {
class FrameWriter;
}

namespace fennec::host {

class FrameWriterSender final : public fennec::domain::IMessageSender {
public:
    explicit FrameWriterSender(fennec::transport::FrameWriter& writer);

    fennec::domain::SendStatus send(const fennec::protocol::Message& message,
                                fennec::domain::SendLane lane,
                                fennec::domain::SendCompletion completion = {}) override;

private:
    fennec::transport::FrameWriter& writer_;
};

}  // namespace fennec::host