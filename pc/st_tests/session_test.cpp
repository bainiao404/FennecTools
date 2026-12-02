#include "doctest/doctest.h"

#include <QDir>
#include <QFile>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <variant>

#include "st/domain/config/hotkey_map.h"
#include "st/domain/core_executor.h"
#include "st/domain/inject_worker.h"
#include "st/domain/session.h"
#include "st/host/frame_writer_sender.h"
#include "st/transport/frame_writer.h"
#include "test_support.h"

using namespace std::chrono_literals;
using st::protocol::Bye;
using st::protocol::ClipboardImage;
using st::protocol::ClipboardImageAck;
using st::protocol::ClipboardPaste;
using st::protocol::ClipboardPasteAck;
using st::protocol::ClipboardSet;
using st::protocol::Hello;
using st::protocol::Hotkey;
using st::protocol::HotkeyKeys;
using st::protocol::HotkeyStep;
using st::protocol::GamepadAxis;
using st::protocol::GamepadBtn;
using st::protocol::GamepadTap;
using st::protocol::Key;
using st::protocol::LanInfo;
using st::protocol::LanInfoRequest;
using st::protocol::MouseMove;
using st::protocol::ParsedFrame;
using st::protocol::Ping;
using st::protocol::Pong;
using st::protocol::Ready;
using st::protocol::TaskbarAction;
using st::protocol::TaskbarIcon;
using st::protocol::TaskbarIconRequest;
using st::protocol::TaskbarSync;
using st::protocol::Text;
using st::test::FakeAudioStreamPort;
using st::test::FakeMicStreamPort;
using st::test::FakeClipboardPort;
using st::test::FakeGamepad;
using st::test::FakeTaskbarPort;
using st::test::RecordingInjector;
using st::test::RecordingSink;

namespace {

class SessionHarness {
public:
    RecordingSink sink;
    st::transport::FrameWriter writer;
    st::host::FrameWriterSender sender;
    RecordingInjector injector;
    FakeGamepad gamepad;
    st::domain::InjectWorker worker;
    st::domain::CoreExecutor core;
    st::domain::HotkeyMap hotkeys;
    FakeClipboardPort clipboard;
    FakeTaskbarPort taskbar;
    FakeAudioStreamPort audio;
    FakeMicStreamPort mic;
    st::domain::Session session;

    std::atomic<int> closed_count{0};
    std::atomic<int> handshake_count{0};
    std::atomic<std::uint32_t> peer_caps{0};

    SessionHarness()
        : writer(),
          sender(writer),
          worker(injector, &gamepad),
          core(),
          hotkeys(st::domain::HotkeyMap::loadOrCreate(QString())),
          clipboard(),
          taskbar(),
          session(core, sender, worker, &hotkeys, &clipboard, &gamepad, &taskbar, &audio,
                    &mic) {
        audio.setAvailable(false);
        mic.setAvailable(false);
        writer.start(sink);
        worker.start();
        core.start();
        QObject::connect(&session, &st::domain::Session::closed, [this](const QString&) {
            closed_count.fetch_add(1);
        });
        QObject::connect(&session, &st::domain::Session::handshakeCompleted,
                         [this](const QString&, std::uint16_t, std::uint32_t caps) {
                             handshake_count.fetch_add(1);
                             peer_caps.store(caps);
                         });
    }

    ~SessionHarness() {
        core.stop();
        worker.stop();
        writer.stop();
    }

    SessionHarness(const SessionHarness&) = delete;
    SessionHarness& operator=(const SessionHarness&) = delete;

    void start() {
        core.post([this]() { session.start(QStringLiteral("SimpleTouch.PC"), 0x1F); });
    }

    void feed(st::protocol::Message message) {
        core.post([this, message = std::move(message)]() mutable {
            session.handleFrame(ParsedFrame{0, std::move(message)});
        });
    }

    void disconnect(const QString& reason) {
        core.post([this, reason]() { session.handleDisconnected(reason); });
    }

    void drain() {
        // Write completions post the next clipboard frame back to core, so one pass of
        // (core -> writer -> worker) can end before the next frame is queued.
        for (int i = 0; i < 4; ++i) {
            CHECK(core.flush(2000ms));
            CHECK(writer.flush(2000ms));
            CHECK(worker.flush(2000ms));
        }
    }

    std::vector<RecordingSink::WrittenFrame> frames() { return sink.frames(); }
};

bool has_hello(const std::vector<RecordingSink::WrittenFrame>& frames, std::size_t index) {
    return index < frames.size() && frames[index].message.has_value() &&
           std::holds_alternative<Hello>(*frames[index].message);
}

bool has_ready(const std::vector<RecordingSink::WrittenFrame>& frames, std::size_t index) {
    return index < frames.size() && frames[index].message.has_value() &&
           std::holds_alternative<Ready>(*frames[index].message);
}

bool has_pong(const std::vector<RecordingSink::WrittenFrame>& frames, std::size_t index) {
    return index < frames.size() && frames[index].message.has_value() &&
           std::holds_alternative<Pong>(*frames[index].message);
}

}  // namespace

TEST_CASE("session: HELLO -> peer HELLO -> READY") {
    SessionHarness harness;
    harness.start();
    harness.drain();

    auto frames = harness.frames();
    REQUIRE(frames.size() == 1);
    CHECK(has_hello(frames, 0));
    const auto& hello = std::get<Hello>(*frames[0].message);
    CHECK(hello.version == st::protocol::kProtocolVersion);
    CHECK(hello.caps == 0x1F);

    harness.feed(Hello{st::protocol::kProtocolVersion, 0xFC20, "M2105K81AC"});
    harness.drain();

    frames = harness.frames();
    REQUIRE(frames.size() == 3);
    CHECK(has_ready(frames, 1));
    REQUIRE(frames[2].message.has_value());
    REQUIRE(std::holds_alternative<st::protocol::FolderSync>(*frames[2].message));
    CHECK(std::get<st::protocol::FolderSync>(*frames[2].message).roots.empty());
    CHECK(harness.handshake_count.load() == 1);
    CHECK(harness.peer_caps.load() == 0xFC20);
}

TEST_CASE("session: PING is answered on the control lane") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    harness.feed(Ping{123456});
    harness.drain();

    const auto frames = harness.frames();
    REQUIRE(frames.size() == 3);
    CHECK(has_pong(frames, 2));
    CHECK(std::get<Pong>(*frames[2].message).timestamp == 123456);
}

TEST_CASE("session: mouse move applies the configured scale") {
    SessionHarness harness;
    harness.core.post([&]() { harness.session.setMoveScale(2.0); });
    harness.start();
    harness.drain();
    harness.feed(MouseMove{5, -3});
    harness.feed(MouseMove{-32768, 32767});
    harness.drain();
    REQUIRE(harness.worker.flush(2000ms));

    const auto events = harness.injector.events();
    REQUIRE(events.size() == 2);
    CHECK(events[0].kind == RecordingInjector::Kind::MouseMove);
    CHECK(events[0].x == 10);
    CHECK(events[0].y == -6);
    CHECK(events[1].x == -32768);
    CHECK(events[1].y == 32767);
}

TEST_CASE("session: split UTF-8 TEXT frames are reassembled and injected once") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();

    // U+4E2D U+6587 split across frame and code-point boundaries.
    harness.feed(Text{false, {0xE4, 0xB8}});
    harness.feed(Text{false, {0xAD, 0xE6}});
    harness.feed(Text{true, {0x96, 0x87}});
    harness.drain();
    REQUIRE(harness.worker.flush(2000ms));

    CHECK(harness.injector.allText() == u"\u4E2D\u6587");
    CHECK(harness.injector.count(RecordingInjector::Kind::Text) == 1);
}

TEST_CASE("session: version mismatch sends BYE(VersionMismatch) and closes") {
    SessionHarness harness;
    harness.start();
    harness.drain();
    harness.feed(Hello{1, 0, "phone"});
    harness.drain();

    const auto frames = harness.frames();
    REQUIRE(frames.size() == 2);
    REQUIRE(frames[1].message.has_value());
    REQUIRE(std::holds_alternative<Bye>(*frames[1].message));
    CHECK(std::get<Bye>(*frames[1].message).reason ==
          st::protocol::bye_reason::VersionMismatch);
    CHECK(harness.closed_count.load() == 1);
    CHECK(harness.injector.count(RecordingInjector::Kind::ReleaseAll) >= 1);
}

TEST_CASE("session: peer BYE and transport disconnect both release held keys") {
    {
        SessionHarness harness;
        harness.start();
        harness.feed(Bye{st::protocol::bye_reason::Normal});
        harness.drain();
        CHECK(harness.closed_count.load() == 1);
        CHECK(harness.injector.count(RecordingInjector::Kind::ReleaseAll) >= 1);
    }
    {
        SessionHarness harness;
        harness.start();
        harness.feed(Key{0xE1, st::protocol::press_action::Down, 0});
        harness.drain();
        REQUIRE(harness.worker.flush(1000ms));
        CHECK(harness.injector.count(RecordingInjector::Kind::Key) == 1);

        harness.disconnect(QStringLiteral("test unplug"));
        harness.drain();
        CHECK(harness.closed_count.load() == 1);
        CHECK(harness.injector.count(RecordingInjector::Kind::ReleaseAll) >= 1);
    }
}

TEST_CASE("session: HOTKEY resolves preset id through hotkeys.json") {
    SessionHarness harness;
    harness.start();
    harness.drain();
    harness.feed(Hotkey{st::domain::hotkey_preset::VolumeUp});
    harness.feed(Hotkey{st::domain::hotkey_preset::WinD});
    harness.feed(Hotkey{0x7777});  // unknown id: compat ignore
    harness.drain();

    int taps = 0;
    std::vector<RecordingInjector::Event> tap_events;
    for (const auto& event : harness.injector.events()) {
        if (event.kind == RecordingInjector::Kind::TapKey) {
            ++taps;
            tap_events.push_back(event);
        }
    }
    REQUIRE(taps == 2);
    CHECK(tap_events[0].vk == 0xAF);
    CHECK(tap_events[0].mods == 0);
    CHECK(tap_events[1].vk == 0x44);
    CHECK(tap_events[1].mods == 0x08);
    CHECK(harness.worker.stats().tap_keys == 2);
}

TEST_CASE("session: HOTKEY_KEYS executes the step list in order") {
    SessionHarness harness;
    harness.start();
    harness.drain();
    HotkeyKeys keys;
    keys.steps.push_back(HotkeyStep{0x00, 0xAF});
    keys.steps.push_back(HotkeyStep{0x08, 0x45});
    harness.feed(keys);
    harness.drain();

    std::vector<RecordingInjector::Event> tap_events;
    for (const auto& event : harness.injector.events()) {
        if (event.kind == RecordingInjector::Kind::TapKey) tap_events.push_back(event);
    }
    REQUIRE(tap_events.size() == 2);
    CHECK(tap_events[0].vk == 0xAF);
    CHECK(tap_events[1].vk == 0x45);
    CHECK(tap_events[1].mods == 0x08);
    CHECK(harness.worker.stats().hotkey_steps == 2);
}

TEST_CASE("session: stop sends BYE(Normal) and is idempotent") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    harness.core.post([&]() { harness.session.stop(); });
    harness.core.post([&]() { harness.session.stop(); });
    harness.drain();

    const auto frames = harness.frames();
    REQUIRE(frames.size() == 3);
    REQUIRE(frames[2].message.has_value());
    REQUIRE(std::holds_alternative<Bye>(*frames[2].message));
    CHECK(std::get<Bye>(*frames[2].message).reason == st::protocol::bye_reason::Normal);
    CHECK(harness.closed_count.load() == 1);
}
namespace {

std::vector<ClipboardSet> clipboard_frames(
    const std::vector<RecordingSink::WrittenFrame>& frames) {
    std::vector<ClipboardSet> out;
    for (const auto& frame : frames) {
        if (frame.message.has_value() &&
            std::holds_alternative<ClipboardSet>(*frame.message)) {
            out.push_back(std::get<ClipboardSet>(*frame.message));
        }
    }
    return out;
}

}  // namespace

TEST_CASE("session: CLIPBOARD_SET is reassembled and written to the PC clipboard") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                       "phone"});
    harness.drain();

    harness.feed(ClipboardSet{false, {0xE4, 0xB8}});
    harness.feed(ClipboardSet{false, {0xAD, 0xE6}});
    harness.feed(ClipboardSet{true, {0x96, 0x87}});
    harness.drain();

    const auto writes = harness.clipboard.writes();
    REQUIRE(writes.size() == 1);
    CHECK(writes[0] == "\xE4\xB8\xAD\xE6\x96\x87");  // 中文
}

TEST_CASE("session: local clipboard text is pushed to the phone and echoes are suppressed") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                       "phone"});
    harness.drain();

    harness.clipboard.emitText("abc123");
    harness.drain();
    auto pushes = clipboard_frames(harness.frames());
    REQUIRE(pushes.size() == 1);
    CHECK(pushes[0].fin);
    CHECK(std::string(pushes[0].data.begin(), pushes[0].data.end()) == "abc123");

    // The monitor reporting the same text right after a phone push must not echo back.
    harness.feed(ClipboardSet{true, {0x68, 0x69}});  // "hi"
    harness.drain();
    const auto before = clipboard_frames(harness.frames()).size();
    harness.clipboard.emitText("hi");
    harness.drain();
    CHECK(clipboard_frames(harness.frames()).size() == before);
}

TEST_CASE("session: push-on-connect sends the current PC clipboard once") {
    SessionHarness harness;
    harness.clipboard.setReadValue(std::string("seed"));
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                       "phone"});
    harness.drain();

    const auto pushes = clipboard_frames(harness.frames());
    REQUIRE(pushes.size() == 1);
    CHECK(std::string(pushes[0].data.begin(), pushes[0].data.end()) == "seed");

    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                       "phone"});
    harness.drain();
    CHECK(clipboard_frames(harness.frames()).size() == 1);
}

TEST_CASE("session: text push does not require the peer clipboard caps bit") {
    // .NET 0.29+ semantics: text is gated by the PC setting only; old APKs ignore
    // CLIPBOARD_SET, while the phone caps bit is used for image sync.
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    harness.clipboard.emitText("abc");
    harness.drain();
    const auto pushes = clipboard_frames(harness.frames());
    REQUIRE(pushes.size() == 1);
    CHECK(std::string(pushes[0].data.begin(), pushes[0].data.end()) == "abc");
}

TEST_CASE("session: long clipboard text is split on code-point boundaries") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                       "phone"});
    harness.drain();

    harness.clipboard.emitText(std::string(5000, 'a'));
    harness.drain();
    const auto pushes = clipboard_frames(harness.frames());
    REQUIRE(pushes.size() == 2);
    CHECK(!pushes[0].fin);
    CHECK(pushes[0].data.size() == 4095);
    CHECK(pushes[1].fin);
    CHECK(pushes[1].data.size() == 905);
}


TEST_CASE("session: gamepad caps are advertised and frames are dispatched") {
    SessionHarness harness;
    harness.gamepad.setAvailable(true);
    harness.start();
    harness.drain();

    auto frames = harness.frames();
    REQUIRE(!frames.empty());
    REQUIRE(has_hello(frames, 0));
    const auto& hello = std::get<Hello>(*frames[0].message);
    const auto bits = st::protocol::caps::Gamepad | st::protocol::caps::GamepadBtn |
                      st::protocol::caps::GamepadAxis;
    CHECK((hello.caps & bits) == bits);

    harness.feed(GamepadTap{0x01});
    harness.feed(GamepadBtn{0x0B, true});
    harness.feed(GamepadAxis{123, -456});
    harness.drain();

    REQUIRE(harness.gamepad.taps().size() == 1);
    CHECK(harness.gamepad.taps()[0].button == 0x01);
    REQUIRE(harness.gamepad.buttons().size() == 1);
    CHECK(harness.gamepad.buttons()[0].button == 0x0B);
    CHECK(harness.gamepad.buttons()[0].down);
    REQUIRE(harness.gamepad.axes().size() == 1);
    CHECK(harness.gamepad.axes()[0].x == 123);
    CHECK(harness.gamepad.axes()[0].y == -456);
    CHECK(harness.worker.stats().gamepad_axis == 1);
}

TEST_CASE("session: disconnect releases held gamepad state") {
    SessionHarness harness;
    harness.gamepad.setAvailable(true);
    harness.start();
    harness.drain();
    harness.feed(GamepadBtn{0x01, true});
    harness.drain();
    REQUIRE(harness.gamepad.buttons().size() == 1);

    harness.disconnect(QStringLiteral("usb unplug"));
    harness.drain();
    CHECK(harness.gamepad.releaseCount() >= 1);
}

TEST_CASE("session: local clipboard image is pushed in CLIPBOARD_IMAGE chunks") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion,
                      st::protocol::caps::Clipboard | st::protocol::caps::ClipboardImage,
                      "Pad"});
    harness.drain();

    std::string png(9000, '\0');
    for (std::size_t i = 0; i < png.size(); ++i) {
        png[i] = static_cast<char>(i & 0xFF);
    }
    harness.clipboard.emitImage(png);
    for (int i = 0; i < 8; ++i) harness.drain();

    std::vector<ClipboardImage> images;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() &&
            std::holds_alternative<ClipboardImage>(*frame.message)) {
            images.push_back(std::get<ClipboardImage>(*frame.message));
        }
    }
    REQUIRE(images.size() == 3);
    CHECK(images[0].id == images[1].id);
    CHECK(images[1].id == images[2].id);
    CHECK(images[0].total == png.size());
    CHECK(!images[0].fin);
    CHECK(!images[1].fin);
    CHECK(images[2].fin);
    CHECK(images[0].data.size() == st::protocol::clipboard_image::MaxChunkDataBytes);
    CHECK(images[2].data.size() == 9000 - 2 * st::protocol::clipboard_image::MaxChunkDataBytes);

    harness.feed(ClipboardImageAck{images[0].id, st::protocol::clipboard_image::result::Ok});
    harness.drain();
    CHECK(harness.closed_count.load() == 0);
}

TEST_CASE("session: image push is gated by peer CLIPBOARD_IMAGE caps") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard, "OldPad"});
    harness.drain();

    harness.clipboard.emitImage(std::string(4096, 'x'));
    harness.drain();
    for (const auto& frame : harness.frames()) {
        const bool image =
            frame.message.has_value() &&
            std::holds_alternative<ClipboardImage>(*frame.message);
        CHECK(!image);
    }
}

TEST_CASE("session: CLIPBOARD_PASTE text writes clipboard, injects Ctrl+V and ACKs") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion,
                      st::protocol::caps::Clipboard | st::protocol::caps::ClipboardPaste,
                      "Pad"});
    harness.drain();

    const std::string text = "paste-me";
    harness.feed(ClipboardPaste{
        7, st::protocol::clipboard_paste::KindText,
        static_cast<std::uint32_t>(text.size()), true,
        std::vector<std::uint8_t>(text.begin(), text.end())});
    harness.drain();

    const auto writes = harness.clipboard.writes();
    REQUIRE(writes.size() == 1);
    CHECK(writes[0] == text);
    const auto events = harness.injector.events();
    bool injected = false;
    for (const auto& event : events) {
        if (event.kind == RecordingInjector::Kind::TapKey && event.vk == 0x56 &&
            event.mods == st::protocol::key_mods::Ctrl && event.hold_ms == 30) {
            injected = true;
        }
    }
    CHECK(injected);
    bool acked = false;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() &&
            std::holds_alternative<ClipboardPasteAck>(*frame.message)) {
            const auto& ack = std::get<ClipboardPasteAck>(*frame.message);
            CHECK(ack.id == 7);
            CHECK(ack.result == st::protocol::clipboard_paste::result::Ok);
            acked = true;
        }
    }
    CHECK(acked);
}

TEST_CASE("session: CLIPBOARD_PASTE image writes PNG and ACKs") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion,
                      st::protocol::caps::Clipboard | st::protocol::caps::ClipboardPaste,
                      "Pad"});
    harness.drain();

    const std::string png = "\x89PNG\r\n\x1a\nfake-image";
    harness.feed(ClipboardPaste{
        9, st::protocol::clipboard_paste::KindImage,
        static_cast<std::uint32_t>(png.size()), true,
        std::vector<std::uint8_t>(png.begin(), png.end())});
    harness.drain();
    const auto writes = harness.clipboard.imageWrites();
    REQUIRE(writes.size() == 1);
    CHECK(writes[0] == png);
    bool acked = false;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() &&
            std::holds_alternative<ClipboardPasteAck>(*frame.message)) {
            const auto& ack = std::get<ClipboardPasteAck>(*frame.message);
            if (ack.id == 9) {
                CHECK(ack.result == st::protocol::clipboard_paste::result::Ok);
                acked = true;
            }
        }
    }
    CHECK(acked);
}

TEST_CASE("session: incomplete CLIPBOARD_PASTE is superseded by a newer id") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::ClipboardPaste,
                      "Pad"});
    harness.drain();

    harness.feed(ClipboardPaste{1, st::protocol::clipboard_paste::KindText, 4, false,
                                {std::uint8_t('a'), std::uint8_t('b')}});
    harness.feed(ClipboardPaste{2, st::protocol::clipboard_paste::KindText, 3, true,
                                {std::uint8_t('x'), std::uint8_t('y'),
                                 std::uint8_t('z')}});
    harness.drain();
    const auto writes = harness.clipboard.writes();
    REQUIRE(writes.size() == 1);
    CHECK(writes[0] == "xyz");

    bool superseded = false;
    bool completed = false;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() &&
            std::holds_alternative<ClipboardPasteAck>(*frame.message)) {
            const auto& ack = std::get<ClipboardPasteAck>(*frame.message);
            if (ack.id == 1) {
                CHECK(ack.result == st::protocol::clipboard_paste::result::Superseded);
                superseded = true;
            }
            if (ack.id == 2) {
                CHECK(ack.result == st::protocol::clipboard_paste::result::Ok);
                completed = true;
            }
        }
    }
    CHECK(superseded);
    CHECK(completed);
}

TEST_CASE("session: taskbar snapshot/action/icon round-trip") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion,
                      st::protocol::caps::Taskbar | st::protocol::caps::Clipboard,
                      "Pad"});
    harness.drain();
    CHECK(harness.taskbar.active());

    st::domain::TaskbarItem first;
    first.id = 0x1234;
    first.state = st::protocol::taskbar::item_state::Foreground;
    first.icon_id = "00112233445566778899aabbccddeeff";
    first.title = "Notepad";
    st::domain::TaskbarItem second;
    second.id = 0x5678;
    second.state = st::protocol::taskbar::item_state::Minimized;
    second.icon_id = "ffeeddccbbaa99887766554433221100";
    second.title = "Explorer";
    harness.taskbar.emitSnapshot({first, second});
    harness.drain();

    bool synced = false;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() &&
            std::holds_alternative<TaskbarSync>(*frame.message)) {
            const auto& sync = std::get<TaskbarSync>(*frame.message);
            REQUIRE(sync.items.size() == 2);
            CHECK(sync.items[0].id == 0x1234);
            CHECK(sync.items[0].state == first.state);
            CHECK(sync.items[0].icon_id == first.icon_id);
            CHECK(sync.items[0].title == "Notepad");
            synced = true;
        }
    }
    CHECK(synced);

    harness.feed(TaskbarAction{0x1234, st::protocol::taskbar::action::Activate});
    harness.drain();
    const auto actions = harness.taskbar.actions();
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].id == 0x1234);
    CHECK(actions[0].action == st::protocol::taskbar::action::Activate);

    harness.taskbar.setIconResponse(std::string(5000, '\x42'));
    harness.feed(TaskbarIconRequest{first.icon_id});
    harness.drain();
    REQUIRE(harness.taskbar.requestedIcons().size() == 1);
    CHECK(harness.taskbar.requestedIcons()[0] == first.icon_id);
    int icon_frames = 0;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() &&
            std::holds_alternative<TaskbarIcon>(*frame.message)) {
            const auto& icon = std::get<TaskbarIcon>(*frame.message);
            CHECK(icon.icon_id == first.icon_id);
            icon_frames += 1;
            if (icon.fin) {
                CHECK(icon.data.size() ==
                      5000 - st::protocol::taskbar::MaxChunkDataBytes);
            }
        }
    }
    CHECK(icon_frames == 2);
}

TEST_CASE("session: LAN heartbeat sends PING and closes on timeout") {
    SessionHarness harness;
    harness.core.post([&harness]() {
        harness.session.setHeartbeat(true, std::chrono::milliseconds(30),
                                      std::chrono::milliseconds(120));
    });
    harness.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(320));
    harness.drain();

    CHECK(harness.closed_count.load() == 1);
    int pings = 0;
    for (const auto& frame : harness.frames()) {
        if (frame.message.has_value() && std::holds_alternative<Ping>(*frame.message)) {
            ++pings;
        }
    }
    CHECK(pings >= 2);
}

TEST_CASE("session: LAN heartbeat stays alive while inbound frames arrive") {
    SessionHarness harness;
    harness.core.post([&harness]() {
        harness.session.setHeartbeat(true, std::chrono::milliseconds(30),
                                      std::chrono::milliseconds(120));
    });
    harness.start();
    for (int i = 0; i < 6; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        harness.feed(Ping{i});
    }
    harness.drain();
    CHECK(harness.closed_count.load() == 0);
    harness.disconnect(QStringLiteral("test done"));
    harness.drain();
    CHECK(harness.closed_count.load() == 1);
}

TEST_CASE("session: LAN_INFO follows handshake, updates and LAN_INFO_REQ") {
    SessionHarness harness;
    harness.start();

    st::protocol::LanInfo info;
    info.flags = st::protocol::lan::FlagListening | st::protocol::lan::FlagPairingEnabled;
    info.port = 47821;
    info.pc_id = "00112233445566778899aabbccddeeff";
    info.name = "DESKTOP-TEST";
    info.addresses = {"192.168.1.10", "192.168.1.11"};
    harness.core.post([&harness, info]() { harness.session.updateLanInfo(info); });
    harness.drain();

    // Before the handshake no LAN endpoint is advertised.
    CHECK(harness.frames().size() == 1);

    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Lan, "Pad"});
    harness.drain();
    auto frames = harness.frames();
    REQUIRE(frames.size() >= 3);
    REQUIRE(has_ready(frames, 1));
    REQUIRE(frames[2].message.has_value());
    REQUIRE(std::holds_alternative<LanInfo>(*frames[2].message));
    CHECK(std::get<LanInfo>(*frames[2].message).port == 47821);

    st::protocol::LanInfo changed = info;
    changed.port = 50001;
    changed.addresses = {"10.0.0.2"};
    harness.core.post([&harness, changed]() { harness.session.updateLanInfo(changed); });
    harness.drain();
    frames = harness.frames();
    REQUIRE(std::holds_alternative<LanInfo>(*frames.back().message));
    CHECK(std::get<LanInfo>(*frames.back().message).port == 50001);

    harness.feed(LanInfoRequest{});
    harness.drain();
    frames = harness.frames();
    REQUIRE(std::holds_alternative<LanInfo>(*frames.back().message));
    CHECK(std::get<LanInfo>(*frames.back().message).port == 50001);

    // A peer without the LAN caps bit is not sent an unsolicited LAN_INFO.
    SessionHarness legacy;
    st::protocol::LanInfo disabled = info;
    disabled.flags = 0;
    disabled.port = 0;
    disabled.addresses.clear();
    legacy.start();
    legacy.core.post([&legacy, disabled]() { legacy.session.updateLanInfo(disabled); });
    legacy.feed(Hello{st::protocol::kProtocolVersion, 0, "Old Phone"});
    legacy.drain();
    auto legacy_frames = legacy.frames();
    REQUIRE(legacy_frames.size() >= 2);
    for (const auto& frame : legacy_frames) {
        const bool is_lan_info =
            frame.message.has_value() && std::holds_alternative<LanInfo>(*frame.message);
        CHECK(!is_lan_info);
    }
}

namespace {

template <typename T>
std::vector<T> collect_messages(const std::vector<RecordingSink::WrittenFrame>& frames) {
    std::vector<T> out;
    for (const auto& frame : frames) {
        if (frame.message.has_value() && std::holds_alternative<T>(*frame.message)) {
            out.push_back(std::get<T>(*frame.message));
        }
    }
    return out;
}

}  // namespace

TEST_CASE("session: AUDIO caps are advertised when an encoder is available") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.drain();

    auto frames = harness.frames();
    REQUIRE(!frames.empty());
    REQUIRE(has_hello(frames, 0));
    const auto caps = std::get<Hello>(*frames[0].message).caps;
    CHECK((caps & st::protocol::caps::Audio) != 0);
}

TEST_CASE("session: AUDIO_REQ starts the port, CFG precedes DATA and OFF sends no STOP") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    REQUIRE(harness.audio.startCount() == 0);

    harness.feed(st::protocol::AudioReq{true});
    harness.drain();
    CHECK(harness.audio.startCount() == 1);

    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();
    auto frames = harness.frames();
    const auto cfgs = collect_messages<st::protocol::AudioCfg>(frames);
    REQUIRE(cfgs.size() == 1);
    CHECK(cfgs[0].codec == st::protocol::audio::CodecAacLc);
    CHECK(cfgs[0].sample_rate == 48000);
    CHECK(cfgs[0].channels == 2);
    CHECK(cfgs[0].bitrate_kbps == 128);
    CHECK(cfgs[0].asc.size() == 2);

    harness.audio.emitFrame(std::string("aac-frame"));
    harness.drain();
    frames = harness.frames();
    const auto data = collect_messages<st::protocol::AudioData>(frames);
    REQUIRE(data.size() == 1);
    CHECK(std::string(data[0].data.begin(), data[0].data.end()) == "aac-frame");

    harness.feed(st::protocol::AudioReq{false});
    harness.drain();
    CHECK(harness.audio.stopCount() == 1);
    CHECK(collect_messages<st::protocol::AudioStop>(harness.frames()).empty());

    harness.audio.emitFrame(std::string("stale"));
    harness.drain();
    CHECK(collect_messages<st::protocol::AudioData>(harness.frames()).size() == 1);
}

TEST_CASE("session: audio failure reports AUDIO_STOP FAILED and clears the request") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    harness.feed(st::protocol::AudioReq{true});
    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();

    harness.audio.emitFailure("device removed");
    harness.drain();
    const auto stops = collect_messages<st::protocol::AudioStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == st::protocol::audio::stop_reason::Failed);

    // A later request can restart after the failure.
    harness.feed(st::protocol::AudioReq{true});
    harness.drain();
    CHECK(harness.audio.startCount() == 2);
}

TEST_CASE("session: clipboard image transfer suspends and resumes audio") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion,
                      st::protocol::caps::Clipboard | st::protocol::caps::ClipboardImage,
                      "phone"});
    harness.drain();
    harness.feed(st::protocol::AudioReq{true});
    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();
    REQUIRE(harness.audio.startCount() == 1);

    harness.clipboard.emitImage(std::string(5000, 'p'));
    harness.drain();

    const auto stops = collect_messages<st::protocol::AudioStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == st::protocol::audio::stop_reason::Suspended);
    CHECK(harness.audio.stopCount() == 1);
    CHECK(harness.audio.running());
    CHECK(harness.audio.startCount() == 2);

    // Resume requires a fresh CFG before data.
    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.audio.emitFrame(std::string("after-resume"));
    harness.drain();
    CHECK(collect_messages<st::protocol::AudioCfg>(harness.frames()).size() == 2);
    CHECK(collect_messages<st::protocol::AudioData>(harness.frames()).size() == 1);
}

TEST_CASE("session: MIC caps require decoder and endpoint pair") {
    SessionHarness harness;
    harness.mic.setAvailable(true);
    harness.start();
    harness.drain();

    const auto frames = harness.frames();
    REQUIRE(!frames.empty());
    REQUIRE(has_hello(frames, 0));
    CHECK((std::get<Hello>(*frames[0].message).caps & st::protocol::caps::Mic) != 0);
}

TEST_CASE("session: MIC_REQ/CFG/DATA drive the port and report STAT/STOP") {
    SessionHarness harness;
    harness.mic.setAvailable(true);
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Mic, "phone"});
    harness.drain();

    harness.feed(st::protocol::MicReq{true});
    harness.drain();
    CHECK(harness.mic.requestCount() == 1);
    CHECK(harness.mic.streaming());

    st::protocol::MicCfg cfg;
    cfg.codec = st::protocol::mic::CodecAacLc;
    cfg.sample_rate = 48000;
    cfg.channels = 1;
    cfg.bitrate_kbps = 48;
    cfg.asc = {0x11, 0x88};
    harness.feed(cfg);
    harness.drain();
    const auto captured = harness.mic.config();
    REQUIRE(captured.has_value());
    CHECK(captured->sample_rate == 48000);
    CHECK(captured->channels == 1);
    CHECK(captured->asc == cfg.asc);

    harness.feed(st::protocol::MicData{{1, 2, 3, 4}});
    harness.drain();
    CHECK(harness.mic.dataFrames() == 1);
    CHECK(harness.mic.bytes() == 4);

    harness.mic.emitStat(100, 2, 3);
    harness.drain();
    const auto stats = collect_messages<st::protocol::MicStat>(harness.frames());
    REQUIRE(stats.size() == 1);
    CHECK(stats[0].buffered_ms == 100);
    CHECK(stats[0].underrun_count == 2);
    CHECK(stats[0].dropped_frames == 3);

    harness.mic.emitStop(st::protocol::mic::stop_reason::Conflict, "busy");
    harness.drain();
    const auto stops = collect_messages<st::protocol::MicStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == st::protocol::mic::stop_reason::Conflict);

    harness.feed(st::protocol::MicReq{false});
    harness.drain();
    CHECK(harness.mic.stopCount() == 1);
    CHECK(collect_messages<st::protocol::MicStop>(harness.frames()).size() == 1);
}

TEST_CASE("session: MIC request without peer caps is rejected") {
    SessionHarness harness;
    harness.mic.setAvailable(true);
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, 0, "old phone"});
    harness.drain();

    harness.feed(st::protocol::MicReq{true});
    harness.drain();
    CHECK(harness.mic.requestCount() == 0);
    const auto stops = collect_messages<st::protocol::MicStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == st::protocol::mic::stop_reason::Failed);
}

TEST_CASE("session: file transfer suspends and resumes audio") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Attachment, "phone"});
    harness.drain();
    harness.feed(st::protocol::AudioReq{true});
    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();
    REQUIRE(harness.audio.startCount() == 1);

    const QString path = QDir::temp().filePath(QStringLiteral("st_m5_audio_suspend.txt"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QByteArray(4096, 'f'));
    file.close();

    std::atomic<bool> started{false};
    harness.core.post([&harness, &started, path]() {
        started.store(harness.session.sendFile(path));
    });
    REQUIRE(harness.core.flush(2000ms));
    REQUIRE(started.load());
    for (int i = 0; i < 20; ++i) {
        harness.drain();
        if (!collect_messages<st::protocol::MsgFileOffer>(harness.frames()).empty()) break;
        std::this_thread::sleep_for(20ms);
    }

    const auto offers = collect_messages<st::protocol::MsgFileOffer>(harness.frames());
    REQUIRE(offers.size() == 1);
    CHECK(offers[0].purpose == st::protocol::attachment::purpose::FolderDownload);
    CHECK(harness.audio.stopCount() == 1);
    const auto stops = collect_messages<st::protocol::AudioStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == st::protocol::audio::stop_reason::Suspended);

    harness.feed(st::protocol::MsgFileCancel{offers[0].transfer_id});
    harness.drain();
    CHECK(harness.audio.startCount() == 2);
    CHECK(harness.audio.running());
    QFile::remove(path);
}

TEST_CASE("session: clipboard text toggle suppresses PC pushes") {
    SessionHarness harness;
    harness.start();
    harness.core.post([&harness]() {
        harness.session.setClipboardSettings(false, true, true, 2048);
    });
    harness.drain();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                      "phone"});
    harness.clipboard.emitText("secret");
    harness.drain();
    CHECK(collect_messages<ClipboardSet>(harness.frames()).empty());
}

TEST_CASE("session: push-on-connect can be disabled") {
    SessionHarness harness;
    harness.clipboard.setReadValue(std::string("ConnectedText"));
    harness.start();
    harness.core.post([&harness]() {
        harness.session.setClipboardSettings(true, false, true, 2048);
    });
    harness.drain();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                      "phone"});
    harness.drain();
    CHECK(collect_messages<ClipboardSet>(harness.frames()).empty());
}

TEST_CASE("session: pushClipboardNow force-pushes the current clipboard") {
    SessionHarness harness;
    harness.clipboard.setReadValue(std::string("PushNow"));
    harness.start();
    harness.core.post([&harness]() {
        harness.session.setClipboardSettings(true, false, true, 2048);
    });
    harness.drain();
    harness.feed(Hello{st::protocol::kProtocolVersion, st::protocol::caps::Clipboard,
                      "phone"});
    harness.drain();
    CHECK(collect_messages<ClipboardSet>(harness.frames()).empty());

    harness.core.post([&harness]() { harness.session.pushClipboardNow(); });
    harness.drain();
    const auto pushes = collect_messages<ClipboardSet>(harness.frames());
    REQUIRE(pushes.size() == 1);
    const std::string text(pushes[0].data.begin(), pushes[0].data.end());
    CHECK(text == "PushNow");
    CHECK(pushes[0].fin);
}
