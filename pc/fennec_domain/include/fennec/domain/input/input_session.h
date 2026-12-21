// Input collaboration for Session: mouse/key/scroll, UTF-8 text accumulation,
// hotkey presets, gamepad tap/held/axis, and the release-all on disconnect.
// All methods run on the CoreExecutor thread.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/ports/i_gamepad.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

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

    void handleMouseMove(const fennec::protocol::MouseMove& move);
    void handleMouseButton(const fennec::protocol::MouseButton& button);
    void handleMouseScroll(const fennec::protocol::MouseScroll& scroll);
    void handleKey(const fennec::protocol::Key& key);
    void handleText(const fennec::protocol::Text& text);
    void handleHotkey(const fennec::protocol::Hotkey& hotkey);
    void handleHotkeyKeys(const fennec::protocol::HotkeyKeys& keys);
    void handleGamepadTap(const fennec::protocol::GamepadTap& tap);
    void handleGamepadButton(const fennec::protocol::GamepadBtn& button);
    void handleGamepadAxis(const fennec::protocol::GamepadAxis& axis);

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

}  // namespace fennec::domain