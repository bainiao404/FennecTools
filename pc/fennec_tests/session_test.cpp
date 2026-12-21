#include "doctest/doctest.h"

#include <QDir>
#include <QFile>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <variant>

#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/session.h"
#include "fennec/host/connection/frame_writer_sender.h"
#include "fennec/transport/frame_writer.h"
#include "test_support.h"

using namespace std::chrono_literals;
using fennec::protocol::Bye;
using fennec::protocol::ClipboardImage;
using fennec::protocol::ClipboardImageAck;
using fennec::protocol::ClipboardPaste;
using fennec::protocol::ClipboardPasteAck;
using fennec::protocol::ClipboardSet;
using fennec::protocol::Hello;
using fennec::protocol::Hotkey;
using fennec::protocol::HotkeyKeys;
using fennec::protocol::HotkeyStep;
using fennec::protocol::GamepadAxis;
using fennec::protocol::GamepadBtn;
using fennec::protocol::GamepadTap;
using fennec::protocol::Key;
using fennec::protocol::LanInfo;
using fennec::protocol::LanInfoRequest;
using fennec::protocol::MouseMove;
using fennec::protocol::ParsedFrame;
using fennec::protocol::Ping;
using fennec::protocol::Pong;
using fennec::protocol::Ready;
using fennec::protocol::TaskbarAction;
using fennec::protocol::TaskbarIcon;
using fennec::protocol::TaskbarIconRequest;
using fennec::protocol::TaskbarSync;
using fennec::protocol::Text;
using fennec::test::FakeAudioStreamPort;
using fennec::test::FakeMicStreamPort;
using fennec::test::FakeClipboardPort;
using fennec::test::FakeGamepad;
using fennec::test::FakeTaskbarPort;
using fennec::test::RecordingInjector;
using fennec::test::RecordingSink;

namespace {

class SessionHarness {
public:
    RecordingSink sink;
    fennec::transport::FrameWriter writer;
    fennec::host::FrameWriterSender sender;
    RecordingInjector injector;
    FakeGamepad gamepad;
    fennec::domain::InjectWorker worker;
    fennec::domain::CoreExecutor core;
    fennec::domain::HotkeyMap hotkeys;
    FakeClipboardPort clipboard;
    FakeTaskbarPort taskbar;
    FakeAudioStreamPort audio;
    FakeMicStreamPort mic;
    fennec::domain::Session session;

    std::atomic<int> closed_count{0};
    std::atomic<int> handshake_count{0};
    std::atomic<std::uint32_t> peer_caps{0};

    SessionHarness()
        : writer(),
          sender(writer),
          worker(injector, &gamepad),
          core(),
          hotkeys(fennec::domain::HotkeyMap::loadOrCreate(QString())),
          clipboard(),
          taskbar(),
          session(core, sender, worker, &hotkeys, &clipboard, &gamepad, &taskbar, &audio,
                    &mic) {
        audio.setAvailable(false);
        mic.setAvailable(false);
        writer.start(sink);
        worker.start();
        core.start();
        QObject::connect(&session, &fennec::domain::Session::closed, [this](const QString&) {
            closed_count.fetch_add(1);
        });
        QObject::connect(&session, &fennec::domain::Session::handshakeCompleted,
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
        core.post([this]() { session.start(QStringLiteral("FennecTools.PC"), 0x1F); });
    }

    void feed(fennec::protocol::Message message) {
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
    CHECK(hello.version == fennec::protocol::kProtocolVersion);
    CHECK(hello.caps == 0x1F);

    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0xFC20, "M2105K81AC"});
    harness.drain();

    frames = harness.frames();
    REQUIRE(frames.size() == 3);
    CHECK(has_ready(frames, 1));
    REQUIRE(frames[2].message.has_value());
    REQUIRE(std::holds_alternative<fennec::protocol::FolderSync>(*frames[2].message));
    CHECK(std::get<fennec::protocol::FolderSync>(*frames[2].message).roots.empty());
    CHECK(harness.handshake_count.load() == 1);
    CHECK(harness.peer_caps.load() == 0xFC20);
}

TEST_CASE("session: PING is answered on the control lane") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0, "phone"});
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
    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0, "phone"});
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
          fennec::protocol::bye_reason::VersionMismatch);
    CHECK(harness.closed_count.load() == 1);
    CHECK(harness.injector.count(RecordingInjector::Kind::ReleaseAll) >= 1);
}

TEST_CASE("session: peer BYE and transport disconnect both release held keys") {
    {
        SessionHarness harness;
        harness.start();
        harness.feed(Bye{fennec::protocol::bye_reason::Normal});
        harness.drain();
        CHECK(harness.closed_count.load() == 1);
        CHECK(harness.injector.count(RecordingInjector::Kind::ReleaseAll) >= 1);
    }
    {
        SessionHarness harness;
        harness.start();
        harness.feed(Key{0xE1, fennec::protocol::press_action::Down, 0});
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
    harness.feed(Hotkey{fennec::domain::hotkey_preset::VolumeUp});
    harness.feed(Hotkey{fennec::domain::hotkey_preset::WinD});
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
    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    harness.core.post([&]() { harness.session.stop(); });
    harness.core.post([&]() { harness.session.stop(); });
    harness.drain();

    const auto frames = harness.frames();
    REQUIRE(frames.size() == 3);
    REQUIRE(frames[2].message.has_value());
    REQUIRE(std::holds_alternative<Bye>(*frames[2].message));
    CHECK(std::get<Bye>(*frames[2].message).reason == fennec::protocol::bye_reason::Normal);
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


TEST_CASE("session: gamepad caps are advertised and frames are dispatched") {
    SessionHarness harness;
    harness.gamepad.setAvailable(true);
    harness.start();
    harness.drain();

    auto frames = harness.frames();
    REQUIRE(!frames.empty());
    REQUIRE(has_hello(frames, 0));
    const auto& hello = std::get<Hello>(*frames[0].message);
    const auto bits = fennec::protocol::caps::Gamepad | fennec::protocol::caps::GamepadBtn |
                      fennec::protocol::caps::GamepadAxis;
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


TEST_CASE("session: taskbar snapshot/action/icon round-trip") {
    SessionHarness harness;
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion,
                      fennec::protocol::caps::Taskbar | fennec::protocol::caps::Clipboard,
                      "Pad"});
    harness.drain();
    CHECK(harness.taskbar.active());

    fennec::domain::TaskbarItem first;
    first.id = 0x1234;
    first.state = fennec::protocol::taskbar::item_state::Foreground;
    first.icon_id = "00112233445566778899aabbccddeeff";
    first.title = "Notepad";
    fennec::domain::TaskbarItem second;
    second.id = 0x5678;
    second.state = fennec::protocol::taskbar::item_state::Minimized;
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

    harness.feed(TaskbarAction{0x1234, fennec::protocol::taskbar::action::Activate});
    harness.drain();
    const auto actions = harness.taskbar.actions();
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].id == 0x1234);
    CHECK(actions[0].action == fennec::protocol::taskbar::action::Activate);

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
                      5000 - fennec::protocol::taskbar::MaxChunkDataBytes);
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

    fennec::protocol::LanInfo info;
    info.flags = fennec::protocol::lan::FlagListening | fennec::protocol::lan::FlagPairingEnabled;
    info.port = 47821;
    info.pc_id = "00112233445566778899aabbccddeeff";
    info.name = "DESKTOP-TEST";
    info.addresses = {"192.168.1.10", "192.168.1.11"};
    harness.core.post([&harness, info]() { harness.session.updateLanInfo(info); });
    harness.drain();

    // Before the handshake no LAN endpoint is advertised.
    CHECK(harness.frames().size() == 1);

    harness.feed(Hello{fennec::protocol::kProtocolVersion, fennec::protocol::caps::Lan, "Pad"});
    harness.drain();
    auto frames = harness.frames();
    REQUIRE(frames.size() >= 3);
    REQUIRE(has_ready(frames, 1));
    REQUIRE(frames[2].message.has_value());
    REQUIRE(std::holds_alternative<LanInfo>(*frames[2].message));
    CHECK(std::get<LanInfo>(*frames[2].message).port == 47821);

    fennec::protocol::LanInfo changed = info;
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
    fennec::protocol::LanInfo disabled = info;
    disabled.flags = 0;
    disabled.port = 0;
    disabled.addresses.clear();
    legacy.start();
    legacy.core.post([&legacy, disabled]() { legacy.session.updateLanInfo(disabled); });
    legacy.feed(Hello{fennec::protocol::kProtocolVersion, 0, "Old Phone"});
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
    CHECK((caps & fennec::protocol::caps::Audio) != 0);
}

TEST_CASE("session: AUDIO_REQ starts the port, CFG precedes DATA and OFF sends no STOP") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    REQUIRE(harness.audio.startCount() == 0);

    harness.feed(fennec::protocol::AudioReq{true});
    harness.drain();
    CHECK(harness.audio.startCount() == 1);

    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();
    auto frames = harness.frames();
    const auto cfgs = collect_messages<fennec::protocol::AudioCfg>(frames);
    REQUIRE(cfgs.size() == 1);
    CHECK(cfgs[0].codec == fennec::protocol::audio::CodecAacLc);
    CHECK(cfgs[0].sample_rate == 48000);
    CHECK(cfgs[0].channels == 2);
    CHECK(cfgs[0].bitrate_kbps == 128);
    CHECK(cfgs[0].asc.size() == 2);

    harness.audio.emitFrame(std::string("aac-frame"));
    harness.drain();
    frames = harness.frames();
    const auto data = collect_messages<fennec::protocol::AudioData>(frames);
    REQUIRE(data.size() == 1);
    CHECK(std::string(data[0].data.begin(), data[0].data.end()) == "aac-frame");

    harness.feed(fennec::protocol::AudioReq{false});
    harness.drain();
    CHECK(harness.audio.stopCount() == 1);
    CHECK(collect_messages<fennec::protocol::AudioStop>(harness.frames()).empty());

    harness.audio.emitFrame(std::string("stale"));
    harness.drain();
    CHECK(collect_messages<fennec::protocol::AudioData>(harness.frames()).size() == 1);
}

TEST_CASE("session: audio failure reports AUDIO_STOP FAILED and clears the request") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0, "phone"});
    harness.drain();
    harness.feed(fennec::protocol::AudioReq{true});
    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();

    harness.audio.emitFailure("device removed");
    harness.drain();
    const auto stops = collect_messages<fennec::protocol::AudioStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == fennec::protocol::audio::stop_reason::Failed);

    // A later request can restart after the failure.
    harness.feed(fennec::protocol::AudioReq{true});
    harness.drain();
    CHECK(harness.audio.startCount() == 2);
}


TEST_CASE("session: MIC caps require decoder and endpoint pair") {
    SessionHarness harness;
    harness.mic.setAvailable(true);
    harness.start();
    harness.drain();

    const auto frames = harness.frames();
    REQUIRE(!frames.empty());
    REQUIRE(has_hello(frames, 0));
    CHECK((std::get<Hello>(*frames[0].message).caps & fennec::protocol::caps::Mic) != 0);
}

TEST_CASE("session: MIC_REQ/CFG/DATA drive the port and report STAT/STOP") {
    SessionHarness harness;
    harness.mic.setAvailable(true);
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion, fennec::protocol::caps::Mic, "phone"});
    harness.drain();

    harness.feed(fennec::protocol::MicReq{true});
    harness.drain();
    CHECK(harness.mic.requestCount() == 1);
    CHECK(harness.mic.streaming());

    fennec::protocol::MicCfg cfg;
    cfg.codec = fennec::protocol::mic::CodecAacLc;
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

    harness.feed(fennec::protocol::MicData{{1, 2, 3, 4}});
    harness.drain();
    CHECK(harness.mic.dataFrames() == 1);
    CHECK(harness.mic.bytes() == 4);

    harness.mic.emitStat(100, 2, 3);
    harness.drain();
    const auto stats = collect_messages<fennec::protocol::MicStat>(harness.frames());
    REQUIRE(stats.size() == 1);
    CHECK(stats[0].buffered_ms == 100);
    CHECK(stats[0].underrun_count == 2);
    CHECK(stats[0].dropped_frames == 3);

    harness.mic.emitStop(fennec::protocol::mic::stop_reason::Conflict, "busy");
    harness.drain();
    const auto stops = collect_messages<fennec::protocol::MicStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == fennec::protocol::mic::stop_reason::Conflict);

    harness.feed(fennec::protocol::MicReq{false});
    harness.drain();
    CHECK(harness.mic.stopCount() == 1);
    CHECK(collect_messages<fennec::protocol::MicStop>(harness.frames()).size() == 1);
}

TEST_CASE("session: MIC request without peer caps is rejected") {
    SessionHarness harness;
    harness.mic.setAvailable(true);
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion, 0, "old phone"});
    harness.drain();

    harness.feed(fennec::protocol::MicReq{true});
    harness.drain();
    CHECK(harness.mic.requestCount() == 0);
    const auto stops = collect_messages<fennec::protocol::MicStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == fennec::protocol::mic::stop_reason::Failed);
}

TEST_CASE("session: file transfer suspends and resumes audio") {
    SessionHarness harness;
    harness.audio.setAvailable(true);
    harness.start();
    harness.feed(Hello{fennec::protocol::kProtocolVersion, fennec::protocol::caps::Attachment, "phone"});
    harness.drain();
    harness.feed(fennec::protocol::AudioReq{true});
    harness.audio.emitConfig(FakeAudioStreamPort::testInfo());
    harness.drain();
    REQUIRE(harness.audio.startCount() == 1);

    const QString path = QDir::temp().filePath(QStringLiteral("fennec_m5_audio_suspend.txt"));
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
        if (!collect_messages<fennec::protocol::MsgFileOffer>(harness.frames()).empty()) break;
        std::this_thread::sleep_for(20ms);
    }

    const auto offers = collect_messages<fennec::protocol::MsgFileOffer>(harness.frames());
    REQUIRE(offers.size() == 1);
    CHECK(offers[0].purpose == fennec::protocol::attachment::purpose::FolderDownload);
    CHECK(harness.audio.stopCount() == 1);
    const auto stops = collect_messages<fennec::protocol::AudioStop>(harness.frames());
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].reason == fennec::protocol::audio::stop_reason::Suspended);

    harness.feed(fennec::protocol::MsgFileCancel{offers[0].transfer_id});
    harness.drain();
    CHECK(harness.audio.startCount() == 2);
    CHECK(harness.audio.running());
    QFile::remove(path);
}

