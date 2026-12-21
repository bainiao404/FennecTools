// Virtual gamepad port (protocol v1.3–v1.5: GAMEPAD_TAP/BTN/AXIS).
// Implementations are expected to be called from a single injection thread.
#pragma once

#include <cstdint>

namespace fennec::domain {

class IGamepad {
public:
    virtual ~IGamepad() = default;

    [[nodiscard]] virtual bool available() const = 0;

    // down -> hold_ms -> up; the implementation serializes taps internally and must
    // restore the pressed state when the button is concurrently held via button().
    virtual void tap(std::uint8_t button, int hold_ms) = 0;

    virtual void button(std::uint8_t button, bool down) = 0;
    virtual void axis(std::int16_t x, std::int16_t y) = 0;

    // Releases every held button/trigger and centers the left stick (disconnect safety).
    virtual void releaseAll() = 0;
};

}  // namespace fennec::domain