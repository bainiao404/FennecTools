#include "fennec/domain/inject_worker.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace fennec::domain {
namespace {

constexpr std::size_t kTextChunkUnits = 4096;

}  // namespace

InjectWorker::InjectWorker(IInputInjector& injector, Config config)
    : injector_(injector), config_(config) {
    tap_gap_ms_.store(config.tap_gap.count(), std::memory_order_relaxed);
}

InjectWorker::InjectWorker(IInputInjector& injector, IGamepad* gamepad, Config config)
    : InjectWorker(injector, config) {
    gamepad_ = gamepad;
}

InjectWorker::~InjectWorker() { stop(); }

void InjectWorker::start() {
    std::lock_guard lock(mutex_);
    if (started_) return;
    started_ = true;
    running_ = true;
    stopping_ = false;
    thread_ = std::thread([this]() { loop(); });
}

void InjectWorker::stop() {
    std::thread to_join;
    std::shared_ptr<Sync> sync;
    {
        std::lock_guard lock(mutex_);
        if (!started_) return;
        if (stopping_ || !thread_.joinable()) return;
        if (thread_.get_id() == std::this_thread::get_id()) {
            // Called from the worker itself: stop after the current command.
            stopping_ = true;
            abort_current_ = true;
            cancelQueued();
            cv_.notify_one();
            return;
        }
        stopping_ = true;
        abort_current_ = true;
        cancelQueued();
        sync = std::make_shared<Sync>();
        Command release;
        release.kind = Kind::ReleaseAll;
        release.sync = sync;
        queue_.push_back(std::move(release));
        posted_.fetch_add(1, std::memory_order_relaxed);
        cv_.notify_one();
        if (thread_.get_id() != std::this_thread::get_id()) to_join = std::move(thread_);
    }
    if (sync) {
        std::unique_lock lock(sync->mutex);
        sync->cv.wait_for(lock, std::chrono::milliseconds(500), [&]() { return sync->done; });
    }
    if (to_join.joinable()) to_join.join();
}

void InjectWorker::setTapGap(std::chrono::milliseconds gap) {
    std::int64_t value = gap.count();
    if (value < 0) value = 0;
    tap_gap_ms_.store(value, std::memory_order_relaxed);
}

bool InjectWorker::mouseMove(int dx, int dy) {
    Command command;
    command.kind = Kind::MouseMove;
    command.dx = dx;
    command.dy = dy;
    return enqueue(std::move(command));
}

bool InjectWorker::mouseButton(std::uint8_t button, bool down) {
    Command command;
    command.kind = Kind::MouseButton;
    command.button = button;
    command.down = down;
    return enqueue(std::move(command));
}

bool InjectWorker::mouseScroll(int dx, int dy) {
    Command command;
    command.kind = Kind::MouseScroll;
    command.dx = dx;
    command.dy = dy;
    return enqueue(std::move(command));
}

bool InjectWorker::keyPress(std::uint8_t hid_usage, bool down, std::uint8_t mods) {
    Command command;
    command.kind = Kind::Key;
    command.hid = hid_usage;
    command.down = down;
    command.mods = mods;
    return enqueue(std::move(command));
}

bool InjectWorker::text(std::u16string text) {
    Command command;
    command.kind = Kind::Text;
    command.text = std::move(text);
    return enqueue(std::move(command));
}

bool InjectWorker::tapKey(std::uint16_t vk, std::uint8_t mods, int hold_ms) {
    Command command;
    command.kind = Kind::TapKey;
    command.vk = vk;
    command.mods = mods;
    command.hold_ms = std::clamp(hold_ms, 10, 200);
    return enqueue(std::move(command));
}

bool InjectWorker::hotkeySequence(std::vector<HotkeyStep> steps, int hold_ms, int gap_ms) {
    Command command;
    command.kind = Kind::HotkeySequence;
    command.steps = std::move(steps);
    command.hold_ms = std::clamp(hold_ms, 10, 200);
    command.gap_ms = std::clamp(gap_ms, 0, 1000);
    return enqueue(std::move(command));
}

bool InjectWorker::gamepadTap(std::uint8_t button, int hold_ms) {
    Command command;
    command.kind = Kind::GamepadTap;
    command.button = button;
    command.hold_ms = std::clamp(hold_ms, 10, 200);
    return enqueue(std::move(command));
}

bool InjectWorker::gamepadButton(std::uint8_t button, bool down) {
    Command command;
    command.kind = Kind::GamepadBtn;
    command.button = button;
    command.down = down;
    return enqueue(std::move(command));
}

bool InjectWorker::gamepadAxis(std::int16_t x, std::int16_t y) {
    Command command;
    command.kind = Kind::GamepadAxis;
    command.dx = x;
    command.dy = y;
    return enqueue(std::move(command));
}

bool InjectWorker::releaseAllAsync() {
    return enqueueRelease(std::make_shared<Sync>());
}

bool InjectWorker::releaseAllNow(std::chrono::milliseconds timeout) {
    auto sync = std::make_shared<Sync>();
    if (!enqueueRelease(sync)) return false;
    std::unique_lock lock(sync->mutex);
    return sync->cv.wait_for(lock, timeout, [&]() { return sync->done; }) && !sync->cancelled;
}

bool InjectWorker::enqueueRelease(const std::shared_ptr<Sync>& sync) {
    std::lock_guard lock(mutex_);
    if (!running_ || stopping_) return false;
    abort_current_ = true;
    cancelQueued();
    Command release;
    release.kind = Kind::ReleaseAll;
    release.sync = sync;
    queue_.push_back(std::move(release));
    posted_.fetch_add(1, std::memory_order_relaxed);
    cv_.notify_one();
    return true;
}

bool InjectWorker::flush(std::chrono::milliseconds timeout) {
    auto sync = std::make_shared<Sync>();
    {
        std::lock_guard lock(mutex_);
        if (!running_) return false;
        Command barrier;
        barrier.kind = Kind::Barrier;
        barrier.sync = sync;
        queue_.push_back(std::move(barrier));
        if (queue_.size() > max_depth_.load(std::memory_order_relaxed)) {
            max_depth_.store(queue_.size(), std::memory_order_relaxed);
        }
        cv_.notify_one();
    }
    std::unique_lock lock(sync->mutex);
    return sync->cv.wait_for(lock, timeout, [&]() { return sync->done; }) && !sync->cancelled;
}

bool InjectWorker::isRunning() const {
    std::lock_guard lock(mutex_);
    return running_;
}

InjectWorker::Stats InjectWorker::stats() const {
    Stats stats;
    stats.posted = posted_.load(std::memory_order_relaxed);
    stats.executed = executed_.load(std::memory_order_relaxed);
    stats.dropped = dropped_.load(std::memory_order_relaxed);
    stats.tap_gap_delays = tap_gap_delays_.load(std::memory_order_relaxed);
    stats.tap_gap_ms_total = tap_gap_ms_total_.load(std::memory_order_relaxed);
    stats.release_all = release_all_.load(std::memory_order_relaxed);
    stats.text_chunks = text_chunks_.load(std::memory_order_relaxed);
    stats.tap_keys = tap_keys_.load(std::memory_order_relaxed);
    stats.hotkey_steps = hotkey_steps_.load(std::memory_order_relaxed);
    stats.gamepad_taps = gamepad_taps_.load(std::memory_order_relaxed);
    stats.gamepad_buttons = gamepad_buttons_.load(std::memory_order_relaxed);
    stats.gamepad_axis = gamepad_axis_.load(std::memory_order_relaxed);
    stats.max_depth = max_depth_.load(std::memory_order_relaxed);
    return stats;
}

bool InjectWorker::enqueue(Command command) {
    posted_.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard lock(mutex_);
        if (!running_ || stopping_) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        if (queue_.size() >= config_.max_queue) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        queue_.push_back(std::move(command));
        const auto depth = queue_.size();
        if (depth > max_depth_.load(std::memory_order_relaxed)) {
            max_depth_.store(depth, std::memory_order_relaxed);
        }
        cv_.notify_one();
    }
    return true;
}

void InjectWorker::loop() {
    std::unique_lock lock(mutex_);
    for (;;) {
        cv_.wait(lock, [&]() { return !queue_.empty() || stopping_; });
        if (queue_.empty()) {
            if (stopping_) break;
            continue;
        }
        Command command = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();

        execute(command);
        executed_.fetch_add(1, std::memory_order_relaxed);

        lock.lock();
        if (stopping_ && queue_.empty()) break;
    }
    running_ = false;
}

void InjectWorker::execute(const Command& command) {
    switch (command.kind) {
        case Kind::MouseMove:
            injector_.mouseMove(command.dx, command.dy);
            break;
        case Kind::MouseScroll:
            injector_.mouseScroll(command.dx, command.dy);
            break;
        case Kind::MouseButton: {
            const auto now = std::chrono::steady_clock::now();
            if (command.down) {
                last_down_button_ = command.button;
                last_down_time_ = now;
            } else if (command.button == last_down_button_ &&
                       last_down_time_ != std::chrono::steady_clock::time_point{}) {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - last_down_time_);
                const auto gap = std::chrono::milliseconds(
                    tap_gap_ms_.load(std::memory_order_relaxed));
                if (elapsed < gap) {
                    const auto delay = gap - elapsed;
                    if (delay.count() > 0) {
                        std::this_thread::sleep_for(delay);
                        tap_gap_delays_.fetch_add(1, std::memory_order_relaxed);
                        tap_gap_ms_total_.fetch_add(static_cast<std::uint64_t>(delay.count()),
                                                    std::memory_order_relaxed);
                    }
                }
                last_down_time_ = {};
            }
            last_down_button_ = command.down ? command.button : 0xFF;
            injector_.mouseButton(command.button, command.down);
            break;
        }
        case Kind::Key:
            injector_.keyPress(command.hid, command.down, command.mods);
            break;
        case Kind::Text: {
            const std::u16string_view view(command.text);
            for (std::size_t offset = 0; offset < view.size(); offset += kTextChunkUnits) {
                if (abort_current_.load(std::memory_order_relaxed)) break;
                const auto count = std::min(kTextChunkUnits, view.size() - offset);
                injector_.text(view.substr(offset, count));
                text_chunks_.fetch_add(1, std::memory_order_relaxed);
            }
            break;
        }
        case Kind::TapKey:
            injector_.tapKey(command.vk, command.mods, command.hold_ms);
            tap_keys_.fetch_add(1, std::memory_order_relaxed);
            break;
        case Kind::HotkeySequence:
            for (std::size_t i = 0; i < command.steps.size(); ++i) {
                if (abort_current_.load(std::memory_order_relaxed)) break;
                injector_.tapKey(command.steps[i].vk, command.steps[i].mods,
                                 command.hold_ms);
                tap_keys_.fetch_add(1, std::memory_order_relaxed);
                hotkey_steps_.fetch_add(1, std::memory_order_relaxed);
                if (i + 1 < command.steps.size() && command.gap_ms > 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(command.gap_ms));
                }
            }
            break;
        case Kind::GamepadTap:
            if (gamepad_ != nullptr) {
                gamepad_->tap(command.button, command.hold_ms);
                gamepad_taps_.fetch_add(1, std::memory_order_relaxed);
            }
            break;
        case Kind::GamepadBtn:
            if (gamepad_ != nullptr) {
                gamepad_->button(command.button, command.down);
                gamepad_buttons_.fetch_add(1, std::memory_order_relaxed);
            }
            break;
        case Kind::GamepadAxis:
            if (gamepad_ != nullptr) {
                gamepad_->axis(static_cast<std::int16_t>(command.dx),
                               static_cast<std::int16_t>(command.dy));
                gamepad_axis_.fetch_add(1, std::memory_order_relaxed);
            }
            break;
        case Kind::ReleaseAll:
            abort_current_ = false;
            injector_.releaseAllKeys();
            if (gamepad_ != nullptr) gamepad_->releaseAll();
            release_all_.fetch_add(1, std::memory_order_relaxed);
            break;
        case Kind::Barrier:
            break;
    }
    if (command.sync) signal(command.sync, false);
}

void InjectWorker::signal(const std::shared_ptr<Sync>& sync, bool cancelled) {
    if (!sync) return;
    {
        std::lock_guard lock(sync->mutex);
        if (sync->done) return;
        sync->done = true;
        sync->cancelled = cancelled;
    }
    sync->cv.notify_all();
}

void InjectWorker::cancelQueued() {
    std::deque<Command> dropped;
    dropped.swap(queue_);
    for (auto& command : dropped) {
        if (command.kind != Kind::Barrier && command.kind != Kind::ReleaseAll) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
        }
        if (command.sync) signal(command.sync, true);
    }
}

}  // namespace fennec::domain