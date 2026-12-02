#include "doctest/doctest.h"

#include "st/domain/frame_router.h"
#include "st/protocol/constants.h"

TEST_CASE("frame router: dispatches typed and raw handlers by variant index") {
    st::domain::FrameRouter router;
    std::int64_t ping_timestamp = 0;
    int bye_count = 0;
    bool bye_matched = false;

    router.on<st::protocol::Ping>(
        [&ping_timestamp](const st::protocol::Ping& ping) { ping_timestamp = ping.timestamp; });
    router.onRaw<st::protocol::Bye>([&](const st::protocol::Message& message) {
        ++bye_count;
        bye_matched = std::get_if<st::protocol::Bye>(&message) != nullptr;
    });

    router.dispatch(st::protocol::Ping{42});
    CHECK(ping_timestamp == 42);
    CHECK(bye_count == 0);

    router.dispatch(st::protocol::Bye{st::protocol::bye_reason::Normal});
    CHECK(bye_count == 1);
    CHECK(bye_matched);
    CHECK(ping_timestamp == 42);

    // Unregistered alternatives are ignored.
    router.dispatch(st::protocol::Ready{});
    router.dispatch(st::protocol::Unknown{0x7F, {}});
    CHECK(bye_count == 1);
}

TEST_CASE("frame router: re-registering an alternative replaces the handler") {
    st::domain::FrameRouter router;
    int first = 0;
    int second = 0;
    router.on<st::protocol::Ping>([&first](const st::protocol::Ping&) { ++first; });
    router.on<st::protocol::Ping>([&second](const st::protocol::Ping&) { ++second; });
    router.dispatch(st::protocol::Ping{1});
    CHECK(first == 0);
    CHECK(second == 1);
}