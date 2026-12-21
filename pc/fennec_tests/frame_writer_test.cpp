#include "doctest/doctest.h"

#include <atomic>
#include <chrono>
#include <string>
#include <variant>
#include <vector>

#include "fennec/transport/frame_writer.h"
#include "test_support.h"

using namespace std::chrono_literals;
using fennec::protocol::AudioData;
using fennec::protocol::FolderThumb;
using fennec::protocol::Ping;
using fennec::protocol::Text;
using fennec::test::RecordingSink;
using fennec::transport::FrameWriter;
using fennec::transport::FrameWriterConfig;
using fennec::transport::Lane;
using fennec::transport::SendStatus;

namespace {

enum class Kind { Other, Ping, Audio, Thumb, Text };

Kind kind_of(const std::optional<fennec::protocol::Message>& message) {
    if (!message.has_value()) return Kind::Other;
    if (std::holds_alternative<Ping>(*message)) return Kind::Ping;
    if (std::holds_alternative<AudioData>(*message)) return Kind::Audio;
    if (std::holds_alternative<FolderThumb>(*message)) return Kind::Thumb;
    if (std::holds_alternative<Text>(*message)) return Kind::Text;
    return Kind::Other;
}

Text text_message(std::uint8_t tag) { return Text{true, {tag}}; }
Ping ping_message(std::int64_t timestamp) { return Ping{timestamp}; }
AudioData audio_message(std::uint8_t tag) { return AudioData{{tag}}; }
FolderThumb thumb_message(std::uint8_t tag) {
    return FolderThumb{std::string(32, 'a'), false, {tag}};
}

}  // namespace

TEST_CASE("frame writer: control preempts realtime/interactive/bulk after the in-flight frame") {
    RecordingSink sink;
    FrameWriter writer;
    writer.start(sink);

    sink.gateFirstWrite();
    CHECK(writer.send(text_message(1), Lane::Bulk) == SendStatus::Queued);
    REQUIRE(sink.waitGateEntered(1000ms));
    CHECK(writer.send(ping_message(1), Lane::Control) == SendStatus::Queued);
    CHECK(writer.send(audio_message(1), Lane::Realtime) == SendStatus::Queued);
    CHECK(writer.send(thumb_message(1), Lane::Interactive) == SendStatus::Queued);
    sink.releaseGate();

    CHECK(writer.flush(2000ms));
    const auto frames = sink.frames();
    REQUIRE(frames.size() == 4);
    CHECK(kind_of(frames[0].message) == Kind::Text);
    CHECK(kind_of(frames[1].message) == Kind::Ping);
    CHECK(kind_of(frames[2].message) == Kind::Audio);
    CHECK(kind_of(frames[3].message) == Kind::Thumb);
    writer.stop();
}

TEST_CASE("frame writer: control burst is capped so lower lanes make progress") {
    RecordingSink sink;
    FrameWriter writer;
    writer.start(sink);

    sink.gateFirstWrite();
    CHECK(writer.send(text_message(0), Lane::Bulk) == SendStatus::Queued);
    REQUIRE(sink.waitGateEntered(1000ms));
    for (int i = 0; i < 10; ++i) {
        CHECK(writer.send(ping_message(i), Lane::Control) == SendStatus::Queued);
    }
    CHECK(writer.send(text_message(9), Lane::Bulk) == SendStatus::Queued);
    sink.releaseGate();

    CHECK(writer.flush(3000ms));
    const auto frames = sink.frames();
    REQUIRE(frames.size() == 12);
    CHECK(kind_of(frames[0].message) == Kind::Text);
    for (int i = 1; i <= 8; ++i) CHECK(kind_of(frames[static_cast<std::size_t>(i)].message) == Kind::Ping);
    CHECK(kind_of(frames[9].message) == Kind::Text);
    CHECK(kind_of(frames[10].message) == Kind::Ping);
    CHECK(kind_of(frames[11].message) == Kind::Ping);
    writer.stop();
}

TEST_CASE("frame writer: control queue is bounded with backpressure, never dropped") {
    FrameWriterConfig config;
    config.control_max_frames = 2;
    RecordingSink sink;
    FrameWriter writer(config);
    writer.start(sink);

    sink.gateFirstWrite();
    CHECK(writer.send(ping_message(0), Lane::Control) == SendStatus::Queued);
    REQUIRE(sink.waitGateEntered(1000ms));
    CHECK(writer.send(ping_message(1), Lane::Control) == SendStatus::Queued);
    CHECK(writer.send(ping_message(2), Lane::Control) == SendStatus::Queued);
    CHECK(writer.send(ping_message(3), Lane::Control) == SendStatus::Backpressured);
    sink.releaseGate();

    CHECK(writer.flush(2000ms));
    CHECK(sink.frames().size() == 3);
    CHECK(writer.stats().backpressure_events == 1);
    writer.stop();
}

TEST_CASE("frame writer: bulk credit gates enqueue and refills on write completion") {
    FrameWriterConfig config;
    config.bulk_initial_credit = 2;
    RecordingSink sink;
    FrameWriter writer(config);
    writer.start(sink);

    sink.gateFirstWrite();
    CHECK(writer.send(text_message(1), Lane::Bulk) == SendStatus::Queued);
    REQUIRE(sink.waitGateEntered(1000ms));
    CHECK(writer.send(text_message(2), Lane::Bulk) == SendStatus::Queued);
    CHECK(writer.send(text_message(3), Lane::Bulk) == SendStatus::Busy);
    CHECK(writer.stats().busy_events == 1);
    sink.releaseGate();

    CHECK(writer.flush(2000ms));
    CHECK(sink.frames().size() == 2);
    CHECK(writer.stats().bulk_credit == 2);
    CHECK(writer.send(text_message(4), Lane::Bulk) == SendStatus::Queued);
    CHECK(writer.flush(2000ms));
    CHECK(sink.frames().size() == 3);
    writer.stop();
}

TEST_CASE("frame writer: realtime backlog keeps the newest three frames") {
    RecordingSink sink;
    FrameWriter writer;
    writer.start(sink);

    sink.gateFirstWrite();
    CHECK(writer.send(ping_message(0), Lane::Control) == SendStatus::Queued);
    REQUIRE(sink.waitGateEntered(1000ms));

    std::atomic<int> dropped{0};
    for (std::uint8_t i = 0; i < 5; ++i) {
        CHECK(writer.send(audio_message(i), Lane::Realtime, [&](fennec::transport::WriteStatus status) {
                  if (status == fennec::transport::WriteStatus::Dropped) dropped.fetch_add(1);
              }) == SendStatus::Queued);
    }
    sink.releaseGate();

    CHECK(writer.flush(2000ms));
    const auto frames = sink.frames();
    REQUIRE(frames.size() == 4);
    CHECK(kind_of(frames[0].message) == Kind::Ping);
    for (std::size_t i = 1; i < 4; ++i) CHECK(kind_of(frames[i].message) == Kind::Audio);
    CHECK(dropped.load() == 2);
    const auto stats = writer.stats();
    CHECK(stats.lanes[static_cast<int>(Lane::Realtime)].dropped_frames == 2);
    writer.stop();
}

TEST_CASE("frame writer: link failure completes in-flight and queued frames with LinkDown") {
    RecordingSink sink;
    FrameWriter writer;
    writer.start(sink);

    sink.gateFirstWrite();
    std::atomic<int> link_down{0};
    CHECK(writer.send(ping_message(0), Lane::Control, [&](fennec::transport::WriteStatus status) {
              if (status == fennec::transport::WriteStatus::LinkDown) link_down.fetch_add(1);
          }) == SendStatus::Queued);
    REQUIRE(sink.waitGateEntered(1000ms));
    CHECK(writer.send(audio_message(1), Lane::Realtime, [&](fennec::transport::WriteStatus status) {
              if (status == fennec::transport::WriteStatus::LinkDown) link_down.fetch_add(1);
          }) == SendStatus::Queued);

    sink.setOpen(false);
    sink.releaseGate();
    CHECK(writer.flush(2000ms));
    CHECK(link_down.load() == 2);
    CHECK(sink.frames().empty());
    CHECK(writer.stats().write_errors >= 1);
    CHECK(!writer.isRunning());
    writer.stop();
}

TEST_CASE("frame writer: send before start or after stop is LinkDown") {
    RecordingSink sink;
    FrameWriter writer;
    CHECK(writer.send(ping_message(0), Lane::Control) == SendStatus::LinkDown);
    writer.start(sink);
    CHECK(writer.send(ping_message(0), Lane::Control) == SendStatus::Queued);
    CHECK(writer.flush(1000ms));
    writer.stop();
    CHECK(writer.send(ping_message(0), Lane::Control) == SendStatus::LinkDown);
}