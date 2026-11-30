// Adapts the transport QoS FrameWriter to st::domain::IMessageSender so Session and
// other domain state machines never include st_transport headers.
#pragma once

#include "st/domain/ports/i_message_sender.h"

namespace st::transport {
class FrameWriter;
}

namespace st::host {

class FrameWriterSender final : public st::domain::IMessageSender {
public:
    explicit FrameWriterSender(st::transport::FrameWriter& writer);

    st::domain::SendStatus send(const st::protocol::Message& message,
                                st::domain::SendLane lane,
                                st::domain::SendCompletion completion = {}) override;

private:
    st::transport::FrameWriter& writer_;
};

}  // namespace st::host