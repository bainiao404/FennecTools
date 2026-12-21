// Input injection port (Windows implementation lives in fennec_platform).
// Mirrors the subset of pc/FennecTools.Agent.Core/IInputInjector.cs needed by the M1
// vertical slice; hotkey/gamepad methods are added in M2.
#pragma once

#include <cstdint>
#include <string_view>

namespace fennec::domain {

class IInputInjector {
public:
    virtual ~IInputInjector() = default;

    // Relative mouse movement in the protocol's delta units (already scaled by moveScale).
    virtual void mouseMove(int dx, int dy) = 0;
    virtual void mouseButton(std::uint8_t button, bool down) = 0;
    virtual void mouseScroll(int dx, int dy) = 0;

    // HID usage id (Keyboard page 0x07) -> Windows VK inside the implementation.
    virtual void keyPress(std::uint8_t hid_usage, bool down, std::uint8_t mods) = 0;

    // UTF-16 text injection (surrogate pairs preserved), KEYEVENTF_UNICODE.
    virtual void text(std::u16string_view text) = 0;

    // HOTKEY/HOTKEY_KEYS: VK + protocol mods, down -> hold_ms -> up. Extended/media
    // keys must use scan-code routing (Windows ignores wVk for volume-down etc.).
    virtual void tapKey(std::uint16_t vk, std::uint8_t mods, int hold_ms) = 0;

    // Release every key still held (disconnect safety).
    virtual void releaseAllKeys() = 0;
};

}  // namespace fennec::domain