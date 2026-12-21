#include "fennec/host/connection/frame_writer_sender.h"

#include <utility>

#include "fennec/transport/frame_writer.h"

namespace fennec::host {
namespace {

fennec::transport::Lane to_transport(fennec::domain::SendLane lane) {
    switch (lane) {
        case fennec::domain::SendLane::Control:
            return fennec::transport::Lane::Control;
        case fennec::domain::SendLane::Realtime:
            return fennec::transport::Lane::Realtime;
        case fennec::domain::SendLane::Interactive:
            return fennec::transport::Lane::Interactive;
        case fennec::domain::SendLane::Bulk:
            return fennec::transport::Lane::Bulk;
    }
    return fennec::transport::Lane::Control;
}

fennec::domain::SendStatus to_domain(fennec::transport::SendStatus status) {
    switch (status) {
        case fennec::transport::SendStatus::Queued:
            return fennec::domain::SendStatus::Queued;
        case fennec::transport::SendStatus::Backpressured:
            return fennec::domain::SendStatus::Backpressured;
        case fennec::transport::SendStatus::Busy:
            return fennec::domain::SendStatus::Busy;
        case fennec::transport::SendStatus::LinkDown:
            return fennec::domain::SendStatus::LinkDown;
        case fennec::transport::SendStatus::EncodeError:
            return fennec::domain::SendStatus::EncodeError;
    }
    return fennec::domain::SendStatus::LinkDown;
}

fennec::domain::WriteStatus to_domain(fennec::transport::WriteStatus status) {
    switch (status) {
        case fennec::transport::WriteStatus::Ok:
            return fennec::domain::WriteStatus::Ok;
        case fennec::transport::WriteStatus::LinkDown:
            return fennec::domain::WriteStatus::LinkDown;
        case fennec::transport::WriteStatus::Error:
            return fennec::domain::WriteStatus::Error;
        case fennec::transport::WriteStatus::Dropped:
            return fennec::domain::WriteStatus::Dropped;
    }
    return fennec::domain::WriteStatus::Error;
}

}  // namespace

FrameWriterSender::FrameWriterSender(fennec::transport::FrameWriter& writer) : writer_(writer) {}

fennec::domain::SendStatus FrameWriterSender::send(const fennec::protocol::Message& message,
                                               fennec::domain::SendLane lane,
                                               fennec::domain::SendCompletion completion) {
    fennec::transport::WriteCompletion write_completion;
    if (completion) {
        write_completion = [completion = std::move(completion)](
                               fennec::transport::WriteStatus status) {
            completion(to_domain(status));
        };
    }
    return to_domain(writer_.send(message, to_transport(lane),
                                  std::move(write_completion)));
}

}  // namespace fennec::host