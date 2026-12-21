// Dedicated injection thread (plan v2 §3.3/§5.4).
//
// RX/core never call SendInput directly: they enqueue commands here. The worker keeps
// the .NET behaviors that matter for correctness:
//   - mouse down→up for the same button is stretched to >= 55ms (TapGapMs in AgentHost);
//   - key/text/tap commands are serialized in one thread (no locks needed downstream);
//   - disconnect/close calls releaseAllNow(): stale commands are dropped first, then
//     ReleaseAllKeys runs, so a held key cannot survive a link failure.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "fennec/domain/ports/i_gamepad.h"
#include "fennec/domain/ports/i_input_injector.h"

namespace fennec::domain {

class InjectWorker {
public:
    struct Config {
        std::size_t max_queue = 4096;
        std::chrono::milliseconds tap_gap{55};
    };

    struct HotkeyStep {
        std::uint8_t mods = 0;
        std::uint16_t vk = 0;
    };

    struct Stats {
        std::uint64_t posted = 0;
        std::uint64_t executed = 0;
        std::uint64_t dropped = 0;
        std::uint64_t tap_gap_delays = 0;
        std::uint64_t tap_gap_ms_total = 0;
        std::uint64_t release_all = 0;
        std::uint64_t text_chunks = 0;
        std::uint64_t tap_keys = 0;
        std::uint64_t hotkey_steps = 0;
        std::uint64_t gamepad_taps = 0;
        std::uint64_t gamepad_buttons = 0;
        std::uint64_t gamepad_axis = 0;
        std::size_t max_depth = 0;
    };

    explicit InjectWorker(IInputInjector& injector, Config config = {});
    InjectWorker(IInputInjector& injector, IGamepad* gamepad, Config config = {});
    ~InjectWorker();

    InjectWorker(const InjectWorker&) = delete;
    InjectWorker& operator=(const InjectWorker&) = delete;

    void start();
    void stop();

    void setTapGap(std::chrono::milliseconds gap);

    bool mouseMove(int dx, int dy);
    bool mouseButton(std::uint8_t button, bool down);
    bool mouseScroll(int dx, int dy);
    bool keyPress(std::uint8_t hid_usage, bool down, std::uint8_t mods);
    bool text(std::u16string text);
    bool tapKey(std::uint16_t vk, std::uint8_t mods, int hold_ms);
    bool hotkeySequence(std::vector<HotkeyStep> steps, int hold_ms, int gap_ms);

    bool gamepadTap(std::uint8_t button, int hold_ms = 30);
    bool gamepadButton(std::uint8_t button, bool down);
    bool gamepadAxis(std::int16_t x, std::int16_t y);

    // Drops stale queued input and enqueues ReleaseAllKeys without waiting. Safe to call
    // from the core thread (never blocks); used on link-down/session close.
    bool releaseAllAsync();

    // Same as releaseAllAsync, then waits for ReleaseAllKeys to execute. Used by the
    // host's shutdown path; returns false when the worker is not running or timed out.
    bool releaseAllNow(std::chrono::milliseconds timeout = std::chrono::milliseconds(500));

    // Waits until all commands enqueued before this call have executed.
    bool flush(std::chrono::milliseconds timeout = std::chrono::milliseconds(1000));

    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] Stats stats() const;

private:
    enum class Kind {
        MouseMove,
        MouseButton,
        MouseScroll,
        Key,
        Text,
        TapKey,
        HotkeySequence,
        GamepadTap,
        GamepadBtn,
        GamepadAxis,
        ReleaseAll,
        Barrier
    };

    struct Sync {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        bool cancelled = false;
    };

    struct Command {
        Kind kind = Kind::Barrier;
        int dx = 0;
        int dy = 0;
        std::uint8_t button = 0;
        std::uint8_t hid = 0;
        std::uint8_t mods = 0;
        bool down = false;
        std::u16string text;
        std::uint16_t vk = 0;
        int hold_ms = 30;
        int gap_ms = 50;
        std::vector<HotkeyStep> steps;
        std::shared_ptr<Sync> sync;
    };

    bool enqueue(Command command);
    bool enqueueRelease(const std::shared_ptr<Sync>& sync);
    void loop();
    void execute(const Command& command);
    void signal(const std::shared_ptr<Sync>& sync, bool cancelled);
    void cancelQueued();

    IInputInjector& injector_;
    IGamepad* gamepad_ = nullptr;
    Config config_;
    std::atomic<std::int64_t> tap_gap_ms_{55};

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Command> queue_;
    std::thread thread_;
    bool started_ = false;
    bool running_ = false;
    bool stopping_ = false;
    std::atomic<bool> abort_current_{false};

    // Worker-thread-only tap-gap state.
    std::uint8_t last_down_button_ = 0xFF;
    std::chrono::steady_clock::time_point last_down_time_{};

    std::atomic<std::uint64_t> posted_{0};
    std::atomic<std::uint64_t> executed_{0};
    std::atomic<std::uint64_t> dropped_{0};
    std::atomic<std::uint64_t> tap_gap_delays_{0};
    std::atomic<std::uint64_t> tap_gap_ms_total_{0};
    std::atomic<std::uint64_t> release_all_{0};
    std::atomic<std::uint64_t> text_chunks_{0};
    std::atomic<std::uint64_t> tap_keys_{0};
    std::atomic<std::uint64_t> hotkey_steps_{0};
    std::atomic<std::uint64_t> gamepad_taps_{0};
    std::atomic<std::uint64_t> gamepad_buttons_{0};
    std::atomic<std::uint64_t> gamepad_axis_{0};
    std::atomic<std::size_t> max_depth_{0};
};

}  // namespace fennec::domain