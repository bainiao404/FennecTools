#include "doctest/doctest.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

#include "fennec/domain/core_executor.h"

using namespace std::chrono_literals;
using fennec::domain::CoreExecutor;

TEST_CASE("core executor: FIFO on the core thread") {
    CoreExecutor core;
    core.start();

    std::vector<int> order;
    std::mutex mutex;
    for (int i = 0; i < 20; ++i) {
        CHECK(core.post([&, i]() {
            std::lock_guard lock(mutex);
            order.push_back(i);
        }));
    }
    CHECK(core.flush(2000ms));

    std::lock_guard lock(mutex);
    REQUIRE(order.size() == 20);
    for (int i = 0; i < 20; ++i) CHECK(order[static_cast<std::size_t>(i)] == i);
    core.stop();
}

TEST_CASE("core executor: timers fire in deadline order and are cancellable") {
    CoreExecutor core;
    core.start();

    std::vector<int> order;
    std::mutex mutex;
    auto record = [&](int value) {
        std::lock_guard lock(mutex);
        order.push_back(value);
    };

    core.post([&]() { record(0); });
    core.postAfter(40ms, [&]() { record(2); });
    const auto cancelled = core.postAfter(10ms, [&]() { record(9); });
    core.postAfter(20ms, [&]() { record(1); });
    CHECK(cancelled != 0);
    CHECK(core.cancel(cancelled));

    std::this_thread::sleep_for(120ms);
    CHECK(core.flush(1000ms));

    std::lock_guard lock(mutex);
    REQUIRE(order.size() == 3);
    CHECK(order[0] == 0);
    CHECK(order[1] == 1);
    CHECK(order[2] == 2);
    core.stop();
}

TEST_CASE("core executor: stop drains queued tasks, rejects new ones and cancels timers") {
    CoreExecutor core;
    core.start();

    std::atomic<int> ran{0};
    std::atomic<int> timer_ran{0};
    for (int i = 0; i < 5; ++i) core.post([&]() { ran.fetch_add(1); });
    core.postAfter(30ms, [&]() { timer_ran.fetch_add(1); });

    core.stop();
    CHECK(ran.load() == 5);
    CHECK(timer_ran.load() == 0);
    CHECK(!core.isRunning());
    CHECK(!core.post([&]() { ran.fetch_add(1); }));
    CHECK(!core.flush(50ms));
}

TEST_CASE("core executor: flush is rejected on the core thread") {
    CoreExecutor core;
    core.start();

    std::atomic<bool> result{true};
    std::atomic<bool> executed{false};
    core.post([&]() {
        result.store(core.flush(10ms));
        executed.store(true);
    });
    CHECK(core.flush(1000ms));
    CHECK(executed.load());
    CHECK(!result.load());
    core.stop();
}

TEST_CASE("core executor: run() can own the calling thread") {
    CoreExecutor core;
    std::atomic<int> ran{0};

    std::thread runner([&]() { core.run(); });
    // Give run() a moment to install its thread id, then post from this thread.
    for (int i = 0; i < 100 && core.queued() == 0; ++i) {
        if (core.post([&]() { ran.fetch_add(1); })) break;
        std::this_thread::sleep_for(1ms);
    }
    // run() sets started_ before the loop; retry posting until accepted.
    for (int i = 0; i < 100 && ran.load() == 0; ++i) {
        core.post([&]() { ran.fetch_add(1); });
        std::this_thread::sleep_for(2ms);
    }
    CHECK(ran.load() >= 1);
    core.stop();
    runner.join();
}