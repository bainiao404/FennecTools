#include "st/host/frame_writer_sender.h"

#include <utility>

#include "st/transport/frame_writer.h"

namespace st::host {
namespace {

st::transport::Lane to_transport(st::domain::SendLane lane) {
    switch (lane) {
        case st::domain::SendLane::Control:
            return st::transport::Lane::Control;
        case st::domain::SendLane::Realtime:
            return st::transport::Lane::Realtime;
        case st::domain::SendLane::Interactive:
            return st::transport::Lane::Interactive;
        case st::domain::SendLane::Bulk:
            return st::transport::Lane::Bulk;
    }
    return st::transport::Lane::Control;
}

st::domain::SendStatus to_domain(st::transport::SendStatus status) {
    switch (status) {
        case st::transport::SendStatus::Queued:
            return st::domain::SendStatus::Queued;
        case st::transport::SendStatus::Backpressured:
            return st::domain::SendStatus::Backpressured;
        case st::transport::SendStatus::Busy:
            return st::domain::SendStatus::Busy;
        case st::transport::SendStatus::LinkDown:
            return st::domain::SendStatus::LinkDown;
        case st::transport::SendStatus::EncodeError:
            return st::domain::SendStatus::EncodeError;
    }
    return st::domain::SendStatus::LinkDown;
}

st::domain::WriteStatus to_domain(st::transport::WriteStatus status) {
    switch (status) {
        case st::transport::WriteStatus::Ok:
            return st::domain::WriteStatus::Ok;
        case st::transport::WriteStatus::LinkDown:
            return st::domain::WriteStatus::LinkDown;
        case st::transport::WriteStatus::Error:
            return st::domain::WriteStatus::Error;
        case st::transport::WriteStatus::Dropped:
            return st::domain::WriteStatus::Dropped;
    }
    return st::domain::WriteStatus::Error;
}

}  // namespace

FrameWriterSender::FrameWriterSender(st::transport::FrameWriter& writer) : writer_(writer) {}

st::domain::SendStatus FrameWriterSender::send(const st::protocol::Message& message,
                                               st::domain::SendLane lane,
                                               st::domain::SendCompletion completion) {
    st::transport::WriteCompletion write_completion;
    if (completion) {
        write_completion = [completion = std::move(completion)](
                               st::transport::WriteStatus status) {
            completion(to_domain(status));
        };
    }
    return to_domain(writer_.send(message, to_transport(lane),
                                  std::move(write_completion)));
}

}  // namespace st::host