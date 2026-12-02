// Input collaboration for Session: mouse/key/scroll, UTF-8 text accumulation,
// hotkey presets, gamepad tap/held/axis, and the release-all on disconnect.
// All methods run on the CoreExecutor thread.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "st/domain/config/hotkey_map.h"
#include "st/domain/inject_worker.h"
#include "st/domain/ports/i_gamepad.h"
#include "st/protocol/messages.h"

namespace st::domain {

class InputSession {
public:
    InputSession(InjectWorker& injector, const HotkeyMap* hotkeys, const IGamepad* gamepad);

    void setMoveScale(double scale);
    [[nodiscard]] double moveScale() const noexcept { return move_scale_; }
    [[nodiscard]] bool gamepadAvailable() const;

    // Session start: drops partial text and per-link counters.
    void reset();
    // Session finish: releases held keys/buttons and logs totals.
    void releaseAll();

    void handleMouseMove(const st::protocol::MouseMove& move);
    void handleMouseButton(const st::protocol::MouseButton& button);
    void handleMouseScroll(const st::protocol::MouseScroll& scroll);
    void handleKey(const st::protocol::Key& key);
    void handleText(const st::protocol::Text& text);
    void handleHotkey(const st::protocol::Hotkey& hotkey);
    void handleHotkeyKeys(const st::protocol::HotkeyKeys& keys);
    void handleGamepadTap(const st::protocol::GamepadTap& tap);
    void handleGamepadButton(const st::protocol::GamepadBtn& button);
    void handleGamepadAxis(const st::protocol::GamepadAxis& axis);

private:
    InjectWorker& injector_;
    const HotkeyMap* hotkeys_ = nullptr;
    const IGamepad* gamepad_ = nullptr;
    std::vector<std::uint8_t> pending_text_;
    double move_scale_ = 1.0;
    std::uint64_t moves_ = 0;
    std::uint64_t buttons_ = 0;
    std::uint64_t keys_ = 0;
    std::uint64_t gamepad_axes_ = 0;
};

}  // namespace st::domain