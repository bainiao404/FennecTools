#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_mouse_move(const MouseMove& m) {
    Writer w;
    w.i16(m.dx);
    w.i16(m.dy);
    return std::move(w).take();
}

Bytes encode_mouse_button(const MouseButton& m) {
    Writer w;
    w.u8(m.button);
    w.u8(m.action);
    return std::move(w).take();
}

Bytes encode_mouse_scroll(const MouseScroll& m) {
    Writer w;
    w.u8(static_cast<std::uint8_t>(m.dx));
    w.u8(static_cast<std::uint8_t>(m.dy));
    return std::move(w).take();
}

Bytes encode_key(const Key& m) {
    Writer w;
    w.u8(m.code);
    w.u8(m.action);
    w.u8(m.mods);
    return std::move(w).take();
}

Bytes encode_text(const Text& m) { return encode_fragment(m.fin, m.data); }

Bytes encode_hotkey(const Hotkey& m) {
    Writer w;
    w.u16(m.preset_id);
    return std::move(w).take();
}

Bytes encode_hotkey_keys(const HotkeyKeys& m) {
    const auto count = m.steps.size();
    if (count < 1 || count > kMaxHotkeyKeysSteps) {
        throw EncodeError("HOTKEY_KEYS step count " + std::to_string(count) +
                          " out of range [1..8]");
    }
    Writer w;
    w.u8(static_cast<std::uint8_t>(count));
    for (const auto& step : m.steps) {
        if (step.vk > 0xFF) throw EncodeError("HOTKEY_KEYS vk exceeds u8");
        w.u8(step.mods);
        w.u8(static_cast<std::uint8_t>(step.vk));
    }
    return std::move(w).take();
}

Bytes encode_gamepad_tap(const GamepadTap& m) {
    require_range(m.button, gamepad_button::Min, gamepad_button::Max, "GAMEPAD_TAP button");
    Writer w;
    w.u8(m.button);
    return std::move(w).take();
}

Bytes encode_gamepad_btn(const GamepadBtn& m) {
    require_range(m.button, gamepad_button::Min, gamepad_button::Max, "GAMEPAD_BTN button");
    Writer w;
    w.u8(m.button);
    w.u8(m.down ? 0x01 : 0x00);
    return std::move(w).take();
}

Bytes encode_gamepad_axis(const GamepadAxis& m) {
    Writer w;
    w.i16(m.x);
    w.i16(m.y);
    return std::move(w).take();
}

MouseMove decode_mouse_move(Reader& r) {
    r.expect_size(4, "MOUSE_MOVE");
    MouseMove m;
    m.dx = r.i16();
    m.dy = r.i16();
    return m;
}

MouseButton decode_mouse_button(Reader& r) {
    r.expect_size(2, "MOUSE_BUTTON");
    return MouseButton{r.u8(), r.u8()};
}

MouseScroll decode_mouse_scroll(Reader& r) {
    r.expect_size(2, "MOUSE_SCROLL");
    return MouseScroll{static_cast<std::int8_t>(r.u8()), static_cast<std::int8_t>(r.u8())};
}

Key decode_key(Reader& r) {
    r.expect_size(3, "KEY");
    return Key{r.u8(), r.u8(), r.u8()};
}

Hotkey decode_hotkey(Reader& r) {
    r.expect_size(2, "HOTKEY");
    return Hotkey{r.u16()};
}

HotkeyKeys decode_hotkey_keys(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("HOTKEY_KEYS missing count");
    const auto count = r.u8();
    if (count < 1 || count > kMaxHotkeyKeysSteps) throw DecodeError("HOTKEY_KEYS count out of range");
    if (r.remaining() != static_cast<std::size_t>(count) * 2) {
        throw DecodeError("HOTKEY_KEYS length mismatch");
    }
    HotkeyKeys m;
    m.steps.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) m.steps.push_back(HotkeyStep{r.u8(), r.u8()});
    return m;
}

GamepadTap decode_gamepad_tap(Reader& r) {
    r.expect_size(1, "GAMEPAD_TAP");
    const auto button = r.u8();
    if (!gamepad_button::is_valid(button)) throw DecodeError("GAMEPAD_TAP button out of range");
    return GamepadTap{button};
}

GamepadBtn decode_gamepad_btn(Reader& r) {
    r.expect_size(2, "GAMEPAD_BTN");
    const auto button = r.u8();
    if (!gamepad_button::is_valid(button)) throw DecodeError("GAMEPAD_BTN button out of range");
    const auto down = r.u8();
    if (down > 1) throw DecodeError("GAMEPAD_BTN down must be 0/1");
    return GamepadBtn{button, down == 1};
}

GamepadAxis decode_gamepad_axis(Reader& r) {
    r.expect_size(4, "GAMEPAD_AXIS");
    return GamepadAxis{r.i16(), r.i16()};
}


}  // namespace fennec::protocol::codec_detail
