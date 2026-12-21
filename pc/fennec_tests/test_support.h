// Shared fakes for M1 architecture tests (no Windows, no Bluetooth).
#pragma once

#include <atomic>
#include <chrono>
#include <thread>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "fennec/domain/ports/i_audio_stream_port.h"
#include "fennec/domain/ports/i_clipboard_port.h"
#include "fennec/domain/ports/i_gamepad.h"
#include "fennec/domain/ports/i_input_injector.h"
#include "fennec/domain/ports/i_mic_stream_port.h"
#include "fennec/domain/ports/i_taskbar_port.h"
#include "fennec/protocol/codec.h"
#include "fennec/protocol/messages.h"
#include "fennec/transport/frame_writer.h"

namespace fennec::test {

class RecordingSink final : public fennec::transport::IFrameSink {
public:
    struct WrittenFrame {
        std::vector<std::uint8_t> frame;
        std::optional<fennec::protocol::Message> message;
    };

    void writeFrame(std::vector<std::uint8_t> frame,
                    fennec::transport::WriteCompletion completion) override {
        {
            std::unique_lock lock(mutex_);
            if (gate_first_) {
                gate_first_ = false;
                gate_entered_ = true;
                cv_.notify_all();
                cv_.wait(lock, [&]() { return released_; });
            }
            if (!open_) {
                lock.unlock();
                if (completion) completion(fennec::transport::WriteStatus::LinkDown);
                return;
            }
            WrittenFrame written;
            written.frame = std::move(frame);
            auto decoded = fennec::protocol::decode(written.frame);
            if (decoded.ok()) written.message = std::move(decoded.value().message);
            frames_.push_back(std::move(written));
            ++write_calls_;
            cv_.notify_all();
        }
        if (completion) completion(fennec::transport::WriteStatus::Ok);
    }

    [[nodiscard]] bool isOpen() const override {
        std::lock_guard lock(mutex_);
        return open_;
    }

    void setOpen(bool open) {
        std::lock_guard lock(mutex_);
        open_ = open;
    }

    void gateFirstWrite() {
        std::lock_guard lock(mutex_);
        gate_first_ = true;
        gate_entered_ = false;
        released_ = false;
    }

    bool waitGateEntered(std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&]() { return gate_entered_; });
    }

    void releaseGate() {
        std::lock_guard lock(mutex_);
        released_ = true;
        cv_.notify_all();
    }

    std::vector<WrittenFrame> frames() const {
        std::lock_guard lock(mutex_);
        return frames_;
    }

    std::size_t writeCalls() const {
        std::lock_guard lock(mutex_);
        return write_calls_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<WrittenFrame> frames_;
    std::size_t write_calls_ = 0;
    bool open_ = true;
    bool gate_first_ = false;
    bool gate_entered_ = false;
    bool released_ = false;
};

class RecordingInjector final : public fennec::domain::IInputInjector {
public:
    enum class Kind { MouseMove, MouseButton, MouseScroll, Key, Text, TapKey, ReleaseAll };

    struct Event {
        Kind kind = Kind::MouseMove;
        int x = 0;
        int y = 0;
        std::uint8_t button = 0;
        bool down = false;
        std::uint8_t hid = 0;
        std::uint8_t mods = 0;
        std::uint16_t vk = 0;
        int hold_ms = 0;
        std::u16string text;
        std::chrono::steady_clock::time_point at;
    };

    void mouseMove(int dx, int dy) override {
        Event event;
        event.kind = Kind::MouseMove;
        event.x = dx;
        event.y = dy;
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    void mouseButton(std::uint8_t button, bool down) override {
        Event event;
        event.kind = Kind::MouseButton;
        event.button = button;
        event.down = down;
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    void mouseScroll(int dx, int dy) override {
        Event event;
        event.kind = Kind::MouseScroll;
        event.x = dx;
        event.y = dy;
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    void keyPress(std::uint8_t hid_usage, bool down, std::uint8_t mods) override {
        Event event;
        event.kind = Kind::Key;
        event.hid = hid_usage;
        event.down = down;
        event.mods = mods;
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    void text(std::u16string_view text) override {
        text_started_.fetch_add(1);
        const int delay = text_delay_ms_.load();
        if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        Event event;
        event.kind = Kind::Text;
        event.text = std::u16string(text);
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    void tapKey(std::uint16_t vk, std::uint8_t mods, int hold_ms) override {
        Event event;
        event.kind = Kind::TapKey;
        event.vk = vk;
        event.mods = mods;
        event.hold_ms = hold_ms;
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    void releaseAllKeys() override {
        Event event;
        event.kind = Kind::ReleaseAll;
        event.at = std::chrono::steady_clock::now();
        push(std::move(event));
    }

    std::vector<Event> events() const {
        std::lock_guard lock(mutex_);
        return events_;
    }

    std::size_t count(Kind kind) const {
        std::lock_guard lock(mutex_);
        std::size_t total = 0;
        for (const auto& event : events_) {
            if (event.kind == kind) ++total;
        }
        return total;
    }

    std::u16string allText() const {
        std::lock_guard lock(mutex_);
        std::u16string out;
        for (const auto& event : events_) {
            if (event.kind == Kind::Text) out += event.text;
        }
        return out;
    }

void setTextDelayMs(int delay) { text_delay_ms_.store(delay); }
    int textStarted() const { return text_started_.load(); }

private:
    void push(Event event) {
        std::lock_guard lock(mutex_);
        events_.push_back(std::move(event));
    }

    mutable std::mutex mutex_;
    std::vector<Event> events_;
    std::atomic<int> text_delay_ms_{0};
    std::atomic<int> text_started_{0};
};

class FakeGamepad final : public fennec::domain::IGamepad {
public:
    struct TapEvent {
        std::uint8_t button = 0;
        int hold_ms = 0;
    };
    struct ButtonEvent {
        std::uint8_t button = 0;
        bool down = false;
    };
    struct AxisEvent {
        std::int16_t x = 0;
        std::int16_t y = 0;
    };

    void setAvailable(bool available) { available_ = available; }
    [[nodiscard]] bool available() const override { return available_; }

    void tap(std::uint8_t button, int hold_ms) override {
        std::lock_guard lock(mutex_);
        taps_.push_back(TapEvent{button, hold_ms});
    }

    void button(std::uint8_t button, bool down) override {
        std::lock_guard lock(mutex_);
        buttons_.push_back(ButtonEvent{button, down});
    }

    void axis(std::int16_t x, std::int16_t y) override {
        std::lock_guard lock(mutex_);
        axes_.push_back(AxisEvent{x, y});
    }

    void releaseAll() override {
        std::lock_guard lock(mutex_);
        ++release_count_;
    }

    std::vector<TapEvent> taps() const {
        std::lock_guard lock(mutex_);
        return taps_;
    }
    std::vector<ButtonEvent> buttons() const {
        std::lock_guard lock(mutex_);
        return buttons_;
    }
    std::vector<AxisEvent> axes() const {
        std::lock_guard lock(mutex_);
        return axes_;
    }
    int releaseCount() const {
        std::lock_guard lock(mutex_);
        return release_count_;
    }

private:
    std::atomic<bool> available_{false};
    mutable std::mutex mutex_;
    std::vector<TapEvent> taps_;
    std::vector<ButtonEvent> buttons_;
    std::vector<AxisEvent> axes_;
    int release_count_ = 0;
};

class FakeTaskbarPort final : public fennec::domain::ITaskbarPort {
public:
    void setSnapshotCallback(SnapshotCallback callback) override {
        std::lock_guard lock(mutex_);
        snapshot_callback_ = std::move(callback);
    }

    void setIconCallback(IconCallback callback) override {
        std::lock_guard lock(mutex_);
        icon_callback_ = std::move(callback);
    }

    void start() override {}
    void stop() override {}

    void setSessionActive(bool active) override { active_ = active; }

    void requestIcon(std::string icon_id) override {
        {
            std::lock_guard lock(mutex_);
            requested_icons_.push_back(icon_id);
        }
        IconCallback callback;
        std::optional<std::string> png;
        {
            std::lock_guard lock(mutex_);
            callback = icon_callback_;
            png = icon_response_;
        }
        if (callback) callback(std::move(icon_id), std::move(png));
    }

    void performAction(std::int64_t id, std::uint8_t action) override {
        std::lock_guard lock(mutex_);
        actions_.push_back({id, action});
    }

    void emitSnapshot(std::vector<fennec::domain::TaskbarItem> items) {
        SnapshotCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = snapshot_callback_;
        }
        if (callback) callback(std::move(items));
    }

    void setIconResponse(std::optional<std::string> png) {
        std::lock_guard lock(mutex_);
        icon_response_ = std::move(png);
    }

    bool active() const { return active_; }

    std::vector<std::string> requestedIcons() const {
        std::lock_guard lock(mutex_);
        return requested_icons_;
    }

    struct Action {
        std::int64_t id;
        std::uint8_t action;
    };
    std::vector<Action> actions() const {
        std::lock_guard lock(mutex_);
        return actions_;
    }

private:
    mutable std::mutex mutex_;
    SnapshotCallback snapshot_callback_;
    IconCallback icon_callback_;
    std::optional<std::string> icon_response_;
    std::vector<std::string> requested_icons_;
    std::vector<Action> actions_;
    std::atomic<bool> active_{false};
};

class FakeAudioStreamPort final : public fennec::domain::IAudioStreamPort {
public:
    void setConfigCallback(ConfigCallback callback) override {
        std::lock_guard lock(mutex_);
        config_callback_ = std::move(callback);
    }

    void setFrameCallback(FrameCallback callback) override {
        std::lock_guard lock(mutex_);
        frame_callback_ = std::move(callback);
    }

    void setFailedCallback(FailedCallback callback) override {
        std::lock_guard lock(mutex_);
        failed_callback_ = std::move(callback);
    }

    [[nodiscard]] bool available() const override { return available_; }
    void setAvailable(bool available) { available_ = available; }

    void setBitrate(int kbps) override { bitrate_ = kbps; }
    [[nodiscard]] int bitrate() const override { return bitrate_; }

    void start() override {
        ++start_count_;
        running_ = true;
    }

    void stop(bool restore_route = true) override {
        (void)restore_route;
        ++stop_count_;
        running_ = false;
    }

    void emitConfig(fennec::domain::AudioStreamInfo info) {
        ConfigCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = config_callback_;
        }
        if (callback) callback(std::move(info));
    }

    void emitFrame(std::string aac) {
        FrameCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = frame_callback_;
        }
        if (callback) callback(std::move(aac));
    }

    void emitFailure(std::string error) {
        FailedCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = failed_callback_;
        }
        if (callback) callback(std::move(error));
    }

    [[nodiscard]] int startCount() const { return start_count_.load(); }
    [[nodiscard]] int stopCount() const { return stop_count_.load(); }
    [[nodiscard]] bool running() const { return running_.load(); }

    static fennec::domain::AudioStreamInfo testInfo() {
        fennec::domain::AudioStreamInfo info;
        info.sample_rate = 48000;
        info.channels = 2;
        info.bitrate_kbps = 128;
        info.asc = std::string("\x11\x90", 2);
        return info;
    }

private:
    mutable std::mutex mutex_;
    ConfigCallback config_callback_;
    FrameCallback frame_callback_;
    FailedCallback failed_callback_;
    std::atomic<bool> available_{true};
    std::atomic<bool> running_{false};
    std::atomic<int> bitrate_{128};
    std::atomic<int> start_count_{0};
    std::atomic<int> stop_count_{0};
};

class FakeMicStreamPort final : public fennec::domain::IMicStreamPort {
public:
    void setStatCallback(StatCallback callback) override {
        std::lock_guard lock(mutex_);
        stat_callback_ = std::move(callback);
    }

    void setStopCallback(StopCallback callback) override {
        std::lock_guard lock(mutex_);
        stop_callback_ = std::move(callback);
    }

    void setConflictProbe(ConflictProbe probe) override {
        std::lock_guard lock(mutex_);
        conflict_probe_ = std::move(probe);
    }

    [[nodiscard]] bool available() const override { return available_.load(); }
    void setAvailable(bool available) { available_ = available; }
    [[nodiscard]] bool streaming() const override { return streaming_.load(); }
    [[nodiscard]] std::string renderEndpointId() const override { return "fake-render"; }

    void request(bool on) override {
        streaming_.store(on);
        request_on_ = on;
        ++request_count_;
    }

    void configure(const fennec::domain::MicStreamConfig& config) override {
        std::lock_guard lock(mutex_);
        config_ = config;
    }

    void data(std::vector<std::uint8_t> aac) override {
        std::lock_guard lock(mutex_);
        ++data_frames_;
        bytes_ += aac.size();
    }

    void stop() override {
        streaming_.store(false);
        ++stop_count_;
    }

    void emitStop(std::uint8_t reason, std::string error) {
        StopCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = stop_callback_;
        }
        if (callback) callback(reason, std::move(error));
    }

    void emitStat(std::uint16_t buffered, std::uint16_t underruns, std::uint16_t dropped) {
        StatCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = stat_callback_;
        }
        if (callback) callback(buffered, underruns, dropped);
    }

    [[nodiscard]] int requestCount() const { return request_count_.load(); }
    [[nodiscard]] int stopCount() const { return stop_count_.load(); }
    [[nodiscard]] bool lastRequest() const { return request_on_.load(); }
    [[nodiscard]] int dataFrames() const {
        std::lock_guard lock(mutex_);
        return data_frames_;
    }
    [[nodiscard]] std::size_t bytes() const {
        std::lock_guard lock(mutex_);
        return bytes_;
    }
    [[nodiscard]] std::optional<fennec::domain::MicStreamConfig> config() const {
        std::lock_guard lock(mutex_);
        return config_;
    }

private:
    mutable std::mutex mutex_;
    StatCallback stat_callback_;
    StopCallback stop_callback_;
    ConflictProbe conflict_probe_;
    std::optional<fennec::domain::MicStreamConfig> config_;
    std::atomic<bool> available_{true};
    std::atomic<bool> streaming_{false};
    std::atomic<bool> request_on_{false};
    std::atomic<int> request_count_{0};
    std::atomic<int> stop_count_{0};
    int data_frames_ = 0;
    std::size_t bytes_ = 0;
};

class FakeClipboardPort final : public fennec::domain::IClipboardPort {
public:
    void setTextChangedCallback(TextCallback callback) override {
        std::lock_guard lock(mutex_);
        text_callback_ = std::move(callback);
    }

    void setImageChangedCallback(ImageCallback callback) override {
        std::lock_guard lock(mutex_);
        image_callback_ = std::move(callback);
    }

    void setReadyCallback(ReadyCallback callback) override {
        std::lock_guard lock(mutex_);
        ready_callback_ = std::move(callback);
    }

    void start() override {}
    void stop() override {}

    void writeText(std::string utf8, WriteCallback done = {}) override {
        {
            std::lock_guard lock(mutex_);
            writes_.push_back(std::move(utf8));
        }
        if (done) done(true);
    }

    void writeImage(std::string png, WriteCallback done = {}) override {
        {
            std::lock_guard lock(mutex_);
            image_writes_.push_back(std::move(png));
        }
        if (done) done(true);
    }

    void readText(ReadCallback callback) override {
        std::optional<std::string> value;
        {
            std::lock_guard lock(mutex_);
            value = read_value_;
        }
        if (callback) callback(std::move(value));
    }

    void readImage(ReadImageCallback callback) override {
        std::optional<std::string> value;
        {
            std::lock_guard lock(mutex_);
            value = read_image_;
        }
        if (callback) callback(std::move(value));
    }

    void setReadValue(std::optional<std::string> value) {
        std::lock_guard lock(mutex_);
        read_value_ = std::move(value);
    }

    void setReadImage(std::optional<std::string> value) {
        std::lock_guard lock(mutex_);
        read_image_ = std::move(value);
    }

    void emitText(std::string text) {
        TextCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = text_callback_;
        }
        if (callback) callback(std::move(text));
    }

    void emitImage(std::string png) {
        ImageCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = image_callback_;
        }
        if (callback) callback(std::move(png));
    }

    void emitReady(bool ok, std::string error = {}) {
        ReadyCallback callback;
        {
            std::lock_guard lock(mutex_);
            callback = ready_callback_;
        }
        if (callback) callback(ok, std::move(error));
    }

    std::vector<std::string> writes() const {
        std::lock_guard lock(mutex_);
        return writes_;
    }

    std::vector<std::string> imageWrites() const {
        std::lock_guard lock(mutex_);
        return image_writes_;
    }

private:
    mutable std::mutex mutex_;
    std::vector<std::string> writes_;
    std::vector<std::string> image_writes_;
    std::optional<std::string> read_value_;
    std::optional<std::string> read_image_;
    TextCallback text_callback_;
    ImageCallback image_callback_;
    ReadyCallback ready_callback_;
};

}  // namespace fennec::test