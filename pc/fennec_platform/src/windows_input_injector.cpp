#include "fennec/platform/windows_input_injector.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "fennec/protocol/constants.h"

namespace fennec::platform {
namespace {

class WindowsInputInjector final : public fennec::domain::IInputInjector {
public:
    WindowsInputInjector() = default;
    ~WindowsInputInjector() override = default;

    void mouseMove(int dx, int dy) override {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dx = dx;
        input.mi.dy = dy;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        send_one(input);
    }

    void mouseButton(std::uint8_t button, bool down) override {
        DWORD flag = 0;
        if (button == fennec::protocol::mouse_button::Left) {
            flag = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
        } else if (button == fennec::protocol::mouse_button::Right) {
            flag = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
        } else if (button == fennec::protocol::mouse_button::Middle) {
            flag = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
        } else {
            std::fprintf(stderr, "[inject] unknown mouse button %u\n",
                         static_cast<unsigned>(button));
            return;
        }
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = flag;
        send_one(input);
    }

    void mouseScroll(int dx, int dy) override {
        if (dy != 0) {
            INPUT input{};
            input.type = INPUT_MOUSE;
            input.mi.mouseData = static_cast<DWORD>(dy * WHEEL_DELTA);
            input.mi.dwFlags = MOUSEEVENTF_WHEEL;
            send_one(input);
        }
        if (dx != 0) {
            INPUT input{};
            input.type = INPUT_MOUSE;
            input.mi.mouseData = static_cast<DWORD>(dx * WHEEL_DELTA);
            input.mi.dwFlags = MOUSEEVENTF_HWHEEL;
            send_one(input);
        }
    }

    void keyPress(std::uint8_t hid_usage, bool down, std::uint8_t mods) override {
        const auto vk = hid_to_vk(hid_usage);
        if (!vk.has_value()) {
            std::fprintf(stderr, "[inject] unmapped HID usage 0x%02X\n",
                         static_cast<unsigned>(hid_usage));
            return;
        }
        std::lock_guard lock(vks_mutex_);
        if (down) {
            for (const auto mod : mods_to_vks(mods)) {
                if (vks_down_.insert(mod).second) send_vk(mod, true);
            }
            if (vks_down_.insert(*vk).second) send_vk(*vk, true);
        } else {
            if (vks_down_.erase(*vk) > 0) send_vk(*vk, false);
            for (const auto mod : mods_to_vks(mods)) {
                if (vks_down_.erase(mod) > 0) send_vk(mod, false);
            }
        }
    }

    void tapKey(std::uint16_t vk, std::uint8_t mods, int hold_ms) override {
        const auto mod_vks = mods_to_vks(mods);
        const auto scan = extended_key_scans().find(vk);
        const bool scan_routed = scan != extended_key_scans().end();

        for (const auto mod : mod_vks) send_vk(mod, true);
        if (scan_routed) {
            send_scan(scan->second, true);
        } else {
            send_vk(vk, true);
        }

        const int hold = std::clamp(hold_ms, 10, 200);
        ::Sleep(static_cast<DWORD>(hold));

        if (scan_routed) {
            send_scan(scan->second, false);
        } else {
            send_vk(vk, false);
        }
        for (const auto mod : mod_vks) send_vk(mod, false);
    }

    void text(std::u16string_view text) override {
        constexpr std::size_t kChunkUnits = 512;
        std::vector<INPUT> inputs;
        inputs.reserve(kChunkUnits * 2);
        for (std::size_t offset = 0; offset < text.size(); offset += kChunkUnits) {
            const auto count = std::min(kChunkUnits, text.size() - offset);
            inputs.clear();
            for (std::size_t i = 0; i < count; ++i) {
                const auto unit = text[offset + i];
                inputs.push_back(unicode_input(unit, false));
                inputs.push_back(unicode_input(unit, true));
            }
            send_many(inputs);
        }
    }

    void releaseAllKeys() override {
        std::lock_guard lock(vks_mutex_);
        for (const auto vk : vks_down_) send_vk(vk, false);
        vks_down_.clear();
    }

private:
    static INPUT unicode_input(char16_t unit, bool up) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wScan = static_cast<WORD>(unit);
        input.ki.dwFlags = KEYEVENTF_UNICODE | (up ? KEYEVENTF_KEYUP : 0);
        return input;
    }

    static void send_vk(std::uint16_t vk, bool down) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = vk;
        input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
        send_one(input);
    }

    static void send_scan(std::uint16_t scan, bool down) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = 0;
        input.ki.wScan = scan;
        input.ki.dwFlags =
            KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY | (down ? 0 : KEYEVENTF_KEYUP);
        send_one(input);
    }

    // Mirror of WindowsInputInjector.cs ExtendedKeyScans: media/volume keys are consumed
    // through the AppCommand path and only accept Set-1 E0-prefixed scan codes
    // (experience #41: wVk VK_VOLUME_DOWN is silently ignored).
    static const std::unordered_map<std::uint16_t, std::uint16_t>& extended_key_scans() {
        static const std::unordered_map<std::uint16_t, std::uint16_t> scans{
            {0xAD, 0x20},  // VK_VOLUME_MUTE
            {0xAF, 0x30},  // VK_VOLUME_UP
            {0xB0, 0x2E},  // VK_VOLUME_DOWN
            {0xB1, 0x10},  // VK_MEDIA_PREV_TRACK
            {0xB2, 0x19},  // VK_MEDIA_NEXT_TRACK
            {0xB3, 0x22},  // VK_MEDIA_PLAY_PAUSE
            {0xB4, 0x24},  // VK_MEDIA_STOP
        };
        return scans;
    }

    static void send_one(const INPUT& input) {
        const auto sent = SendInput(1, const_cast<INPUT*>(&input), sizeof(INPUT));
        if (sent != 1) {
            std::fprintf(stderr, "[inject] SendInput failed: %lu\n", GetLastError());
        }
    }

    static void send_many(const std::vector<INPUT>& inputs) {
        if (inputs.empty()) return;
        const auto sent = SendInput(static_cast<UINT>(inputs.size()),
                                    const_cast<INPUT*>(inputs.data()), sizeof(INPUT));
        if (sent != inputs.size()) {
            std::fprintf(stderr, "[inject] SendInput partial: %lu/%zu (err=%lu)\n",
                         static_cast<unsigned long>(sent), inputs.size(), GetLastError());
        }
    }

    static std::vector<std::uint16_t> mods_to_vks(std::uint8_t mods) {
        std::vector<std::uint16_t> out;
        if (mods & fennec::protocol::key_mods::Ctrl) out.push_back(0x11);   // VK_CONTROL
        if (mods & fennec::protocol::key_mods::Shift) out.push_back(0x10);  // VK_SHIFT
        if (mods & fennec::protocol::key_mods::Alt) out.push_back(0x12);    // VK_MENU
        if (mods & fennec::protocol::key_mods::Meta) out.push_back(0x5B);   // VK_LWIN
        return out;
    }

    // USB HID Usage (Keyboard page) -> Windows VK. Same table as WindowsInputInjector.cs.
    static std::optional<std::uint16_t> hid_to_vk(std::uint8_t usage) {
        if (usage >= 0x04 && usage <= 0x1D) return static_cast<std::uint16_t>('A' + usage - 0x04);
        if (usage >= 0x1E && usage <= 0x26) return static_cast<std::uint16_t>('1' + usage - 0x1E);
        if (usage >= 0x3A && usage <= 0x45) return static_cast<std::uint16_t>(0x70 + usage - 0x3A);
        switch (usage) {
            case 0x27: return 0x30;  // 0
            case 0x28: return 0x0D;  // Enter
            case 0x29: return 0x1B;  // Escape
            case 0x2A: return 0x08;  // Backspace
            case 0x2B: return 0x09;  // Tab
            case 0x2C: return 0x20;  // Space
            case 0x39: return 0x14;  // CapsLock
            case 0x4B: return 0x21;  // PageUp
            case 0x4C: return 0x2E;  // Delete
            case 0x4E: return 0x22;  // PageDown
            case 0x4F: return 0x27;  // Right
            case 0x50: return 0x25;  // Left
            case 0x51: return 0x28;  // Down
            case 0x52: return 0x26;  // Up
            case 0xE0: return 0x11;  // LCtrl
            case 0xE1: return 0x10;  // LShift
            case 0xE2: return 0x12;  // LAlt
            case 0xE3: return 0x5B;  // LMeta
            default: return std::nullopt;
        }
    }

    std::mutex vks_mutex_;
    std::unordered_set<std::uint16_t> vks_down_;
};

}  // namespace

std::unique_ptr<fennec::domain::IInputInjector> create_windows_input_injector() {
    return std::make_unique<WindowsInputInjector>();
}

}  // namespace fennec::platform