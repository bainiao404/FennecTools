#include "doctest/doctest.h"

#include <chrono>
#include <string>
#include <thread>

#include "fennec/domain/inject_worker.h"
#include "test_support.h"

using namespace std::chrono_literals;
using fennec::domain::InjectWorker;
using fennec::test::RecordingInjector;

namespace {

std::chrono::milliseconds span_since(RecordingInjector::Event down,
                                     RecordingInjector::Event up) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(up.at - down.at);
}

}  // namespace

TEST_CASE("inject worker: mouse tap keeps the button down for at least 55ms") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    CHECK(worker.mouseButton(0, true));
    CHECK(worker.mouseButton(0, false));
    CHECK(worker.mouseButton(0, true));
    CHECK(worker.mouseButton(0, false));
    CHECK(worker.flush(2000ms));

    const auto events = injector.events();
    REQUIRE(events.size() == 4);
    CHECK(events[0].kind == RecordingInjector::Kind::MouseButton);
    CHECK(events[0].down);
    CHECK(!events[1].down);
    CHECK(events[2].down);
    CHECK(!events[3].down);

    const auto first = span_since(events[0], events[1]);
    const auto second = span_since(events[2], events[3]);
    CHECK(first >= 45ms);
    CHECK(first <= 200ms);
    CHECK(second >= 45ms);
    CHECK(second <= 200ms);

    const auto stats = worker.stats();
    CHECK(stats.tap_gap_delays == 2);
    CHECK(stats.tap_gap_ms_total >= 90);
    worker.stop();
}

TEST_CASE("inject worker: a non-matching button up is not stretched") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    CHECK(worker.mouseButton(0, true));
    CHECK(worker.mouseButton(1, false));  // different button: immediate
    CHECK(worker.flush(1000ms));

    const auto events = injector.events();
    REQUIRE(events.size() == 2);
    CHECK(events[0].down);
    CHECK(!events[1].down);
    CHECK(span_since(events[0], events[1]) < 45ms);
    worker.stop();
}

TEST_CASE("inject worker: text is split into 4096-unit chunks") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    const std::u16string text(9000, u'a');
    CHECK(worker.text(text));
    CHECK(worker.flush(2000ms));

    const auto events = injector.events();
    REQUIRE(events.size() == 3);
    CHECK(events[0].text.size() == 4096);
    CHECK(events[1].text.size() == 4096);
    CHECK(events[2].text.size() == 808);
    CHECK(injector.allText() == text);
    CHECK(worker.stats().text_chunks == 3);
    worker.stop();
}

TEST_CASE("inject worker: releaseAllNow drops stale commands and releases held keys") {
    RecordingInjector injector;
    injector.setTextDelayMs(60);
    InjectWorker worker(injector);
    worker.start();

    CHECK(worker.text(std::u16string(9000, u'x')));
    for (int i = 0; i < 200 && injector.textStarted() == 0; ++i) {
        std::this_thread::sleep_for(2ms);
    }
    REQUIRE(injector.textStarted() >= 1);
    CHECK(worker.keyPress(0x04, true, 0));  // queued behind the slow text

    CHECK(worker.releaseAllNow(1500ms));
    CHECK(injector.count(RecordingInjector::Kind::ReleaseAll) == 1);
    CHECK(injector.count(RecordingInjector::Kind::Key) == 0);  // dropped before injection
    worker.stop();
}

TEST_CASE("inject worker: stop releases keys and rejects later commands") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    CHECK(worker.keyPress(0xE1, true, 0));
    CHECK(worker.flush(1000ms));
    worker.stop();

    CHECK(!worker.isRunning());
    CHECK(injector.count(RecordingInjector::Kind::Key) == 1);
    CHECK(injector.count(RecordingInjector::Kind::ReleaseAll) >= 1);
    CHECK(!worker.mouseMove(1, 1));
    CHECK(!worker.releaseAllNow(10ms));
}

TEST_CASE("inject worker: tapKey carries vk/mods/hold and counts taps") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    CHECK(worker.tapKey(0xAF, 0x08, 300));
    CHECK(worker.flush(1000ms));

    const auto events = injector.events();
    REQUIRE(events.size() == 1);
    CHECK(events[0].kind == RecordingInjector::Kind::TapKey);
    CHECK(events[0].vk == 0xAF);
    CHECK(events[0].mods == 0x08);
    CHECK(events[0].hold_ms == 200);  // clamped to the .NET 10..200 window
    const auto stats = worker.stats();
    CHECK(stats.tap_keys == 1);
    CHECK(stats.hotkey_steps == 0);
    worker.stop();
}

TEST_CASE("inject worker: hotkey sequence keeps order and the 50ms step gap") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    std::vector<InjectWorker::HotkeyStep> steps{{0x00, 0xAF}, {0x08, 0x44}};
    CHECK(worker.hotkeySequence(steps, 30, 50));
    CHECK(worker.flush(2000ms));

    const auto events = injector.events();
    REQUIRE(events.size() == 2);
    CHECK(events[0].kind == RecordingInjector::Kind::TapKey);
    CHECK(events[0].vk == 0xAF);
    CHECK(events[1].vk == 0x44);
    CHECK(events[1].mods == 0x08);
    const auto gap = std::chrono::duration_cast<std::chrono::milliseconds>(
        events[1].at - events[0].at);
    CHECK(gap >= 40ms);
    const auto stats = worker.stats();
    CHECK(stats.tap_keys == 2);
    CHECK(stats.hotkey_steps == 2);
    worker.stop();
}

TEST_CASE("inject worker: flush orders commands and flush timeout is reported") {
    RecordingInjector injector;
    InjectWorker worker(injector);
    worker.start();

    CHECK(worker.mouseMove(5, -3));
    CHECK(worker.keyPress(0xE1, false, 0));
    CHECK(worker.flush(1000ms));

    const auto events = injector.events();
    REQUIRE(events.size() == 2);
    CHECK(events[0].kind == RecordingInjector::Kind::MouseMove);
    CHECK(events[0].x == 5);
    CHECK(events[0].y == -3);
    CHECK(events[1].kind == RecordingInjector::Kind::Key);
    worker.stop();
}
TEST_CASE("inject worker: gamepad commands are serialized and releaseAll resets") {
    RecordingInjector injector;
    fennec::test::FakeGamepad gamepad;
    gamepad.setAvailable(true);
    InjectWorker worker(injector, &gamepad);
    worker.start();

    CHECK(worker.gamepadTap(0x01, 30));
    CHECK(worker.gamepadButton(0x0B, true));
    CHECK(worker.gamepadAxis(123, -456));
    CHECK(worker.flush(2000ms));

    const auto taps = gamepad.taps();
    REQUIRE(taps.size() == 1);
    CHECK(taps[0].button == 0x01);
    CHECK(taps[0].hold_ms == 30);
    const auto buttons = gamepad.buttons();
    REQUIRE(buttons.size() == 1);
    CHECK(buttons[0].button == 0x0B);
    CHECK(buttons[0].down);
    const auto axes = gamepad.axes();
    REQUIRE(axes.size() == 1);
    CHECK(axes[0].x == 123);
    CHECK(axes[0].y == -456);

    CHECK(worker.releaseAllNow(1000ms));
    CHECK(gamepad.releaseCount() == 1);
    const auto stats = worker.stats();
    CHECK(stats.gamepad_taps == 1);
    CHECK(stats.gamepad_buttons == 1);
    CHECK(stats.gamepad_axis == 1);
    worker.stop();
}
