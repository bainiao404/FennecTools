#include "doctest/doctest.h"

#include "fennec/domain/frame_router.h"
#include "fennec/protocol/constants.h"

TEST_CASE("frame router: dispatches typed and raw handlers by variant index") {
    fennec::domain::FrameRouter router;
    std::int64_t ping_timestamp = 0;
    int bye_count = 0;
    bool bye_matched = false;

    router.on<fennec::protocol::Ping>(
        [&ping_timestamp](const fennec::protocol::Ping& ping) { ping_timestamp = ping.timestamp; });
    router.onRaw<fennec::protocol::Bye>([&](const fennec::protocol::Message& message) {
        ++bye_count;
        bye_matched = std::get_if<fennec::protocol::Bye>(&message) != nullptr;
    });

    router.dispatch(fennec::protocol::Ping{42});
    CHECK(ping_timestamp == 42);
    CHECK(bye_count == 0);

    router.dispatch(fennec::protocol::Bye{fennec::protocol::bye_reason::Normal});
    CHECK(bye_count == 1);
    CHECK(bye_matched);
    CHECK(ping_timestamp == 42);

    // Unregistered alternatives are ignored.
    router.dispatch(fennec::protocol::Ready{});
    router.dispatch(fennec::protocol::Unknown{0x7F, {}});
    CHECK(bye_count == 1);
}

TEST_CASE("frame router: re-registering an alternative replaces the handler") {
    fennec::domain::FrameRouter router;
    int first = 0;
    int second = 0;
    router.on<fennec::protocol::Ping>([&first](const fennec::protocol::Ping&) { ++first; });
    router.on<fennec::protocol::Ping>([&second](const fennec::protocol::Ping&) { ++second; });
    router.dispatch(fennec::protocol::Ping{1});
    CHECK(first == 0);
    CHECK(second == 1);
}