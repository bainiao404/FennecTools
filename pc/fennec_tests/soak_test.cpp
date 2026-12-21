#include "doctest/doctest.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

#include <QtGlobal>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/session.h"
#include "fennec/host/connection/frame_writer_sender.h"
#include "fennec/transport/frame_writer.h"
#include "test_support.h"

using namespace std::chrono_literals;

namespace {

struct ProcessUsage {
    std::size_t private_bytes = 0;
    DWORD handles = 0;
};

ProcessUsage process_usage() {
    ProcessUsage usage;
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                             sizeof(counters))) {
        usage.private_bytes = counters.PrivateUsage;
    }
    DWORD handles = 0;
    if (GetProcessHandleCount(GetCurrentProcess(), &handles)) usage.handles = handles;
    return usage;
}

}  // namespace

TEST_CASE("soak: optional session endurance run") {
    const int seconds = [] {
        bool ok = false;
        const int value = qEnvironmentVariableIntValue("FENNEC_SOAK_SECONDS", &ok);
        return ok ? value : 0;
    }();
    if (seconds <= 0) {
        std::printf("[soak] skipped (set FENNEC_SOAK_SECONDS to run)\n");
        return;
    }

    fennec::test::RecordingSink sink;
    fennec::transport::FrameWriter writer;
    fennec::host::FrameWriterSender sender(writer);
    fennec::test::RecordingInjector injector;
    fennec::test::FakeGamepad gamepad;
    fennec::domain::InjectWorker worker(injector, &gamepad);
    fennec::domain::CoreExecutor core;
    const auto hotkeys = fennec::domain::HotkeyMap::loadOrCreate(QString());
    fennec::test::FakeClipboardPort clipboard;
    fennec::test::FakeTaskbarPort taskbar;
    fennec::test::FakeAudioStreamPort audio;
    fennec::test::FakeMicStreamPort mic;
    audio.setAvailable(true);
    fennec::domain::Session session(core, sender, worker, &hotkeys, &clipboard, &gamepad,
                                &taskbar, &audio, &mic);
    writer.start(sink);
    worker.start();
    core.start();

    core.post([&session]() { session.start(QStringLiteral("FennecTools.PC"), 0x1F); });
    core.post([&session]() {
        session.handleFrame(fennec::protocol::ParsedFrame{
            0, fennec::protocol::Hello{fennec::protocol::kProtocolVersion,
                                   fennec::protocol::caps::Audio,
                                   "soak-phone"}});
    });
    core.post([&session]() {
        session.handleFrame(fennec::protocol::ParsedFrame{
            0, fennec::protocol::AudioReq{true}});
    });
    audio.emitConfig(fennec::test::FakeAudioStreamPort::testInfo());
    for (int i = 0; i < 10; ++i) {
        core.flush(20ms);
        writer.flush(20ms);
    }
    const auto before = process_usage();
    const auto started = std::chrono::steady_clock::now();

    const auto frame = std::string(200, 'a');
    std::uint64_t frames = 0;
    std::uint64_t moves = 0;
    std::uint64_t pings = 0;
    auto next_frame = started;
    auto next_move = started;
    auto next_ping = started;
    auto next_flush = started;
    while (std::chrono::steady_clock::now() - started < std::chrono::seconds(seconds)) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= next_frame) {
            audio.emitFrame(frame);
            ++frames;
            next_frame += 21ms;
        }
        if (now >= next_move) {
            core.post([&session]() {
                session.handleFrame(fennec::protocol::ParsedFrame{
                    0, fennec::protocol::MouseMove{1, 0}});
            });
            ++moves;
            next_move += 100ms;
        }
        if (now >= next_ping) {
            core.post([&session]() {
                session.handleFrame(fennec::protocol::ParsedFrame{
                    0, fennec::protocol::Ping{1}});
            });
            ++pings;
            next_ping += 1s;
        }
        if (now >= next_flush) {
            core.flush(10ms);
            writer.flush(10ms);
            next_flush += 100ms;
        }
        std::this_thread::sleep_for(5ms);
    }
    core.post([&session]() { session.stop(); });
    core.flush(500ms);
    writer.flush(500ms);
    const auto after = process_usage();

    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::steady_clock::now() - started)
                             .count();
    std::printf("[soak] %llds frames=%llu moves=%llu pings=%llu "
                "memory=%zu->%zu handles=%lu->%lu\n",
                static_cast<long long>(elapsed),
                static_cast<unsigned long long>(frames),
                static_cast<unsigned long long>(moves),
                static_cast<unsigned long long>(pings), before.private_bytes,
                after.private_bytes, static_cast<unsigned long>(before.handles),
                static_cast<unsigned long>(after.handles));
    CHECK(frames > static_cast<std::uint64_t>(seconds) * 40);
    CHECK(after.private_bytes <= before.private_bytes + 32u * 1024u * 1024u);
    CHECK(after.handles <= before.handles + 10);

    worker.stop();
    core.stop();
    writer.stop();
}