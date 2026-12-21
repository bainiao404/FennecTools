// hotkeys.json compatibility table (ported from FennecTools.Core/Config/HotkeyMap.cs).
//
// HOTKEY carries only a preset id; the PC-side JSON maps it to VK + mods + hold.
// Missing file -> default file; unreadable/invalid entries -> defaults with a warning
// (the .NET host throws during startup; being tolerant keeps a broken user file from
// bricking the agent, while unknown ids are still ignored per protocol compatibility).
#pragma once

#include <QString>

#include <cstdint>
#include <string>
#include <unordered_map>

#include "fennec/result.h"

namespace fennec::domain {

struct HotkeyPreset {
    std::string name;
    std::uint16_t vk = 0;
    std::uint8_t mods = 0;
    int hold_ms = 30;
};

class HotkeyMap {
public:
    static HotkeyMap loadOrCreate(const QString& path, QString* error = nullptr);

    [[nodiscard]] const HotkeyPreset* find(std::uint16_t preset_id) const;
    [[nodiscard]] std::size_t size() const noexcept { return presets_.size(); }
    [[nodiscard]] static QString defaultJson();

private:
    std::unordered_map<std::uint16_t, HotkeyPreset> presets_;
};

// Preset ids from protocol.md §4 HOTKEY (mirrors ProtocolConsts.HotkeyPreset).
namespace hotkey_preset {
inline constexpr std::uint16_t VolumeUp = 0x0001;
inline constexpr std::uint16_t VolumeDown = 0x0002;
inline constexpr std::uint16_t VolumeMute = 0x0003;
inline constexpr std::uint16_t PlayPause = 0x0004;
inline constexpr std::uint16_t MediaPrev = 0x0005;
inline constexpr std::uint16_t MediaNext = 0x0006;
inline constexpr std::uint16_t PageUp = 0x0007;
inline constexpr std::uint16_t PageDown = 0x0008;
inline constexpr std::uint16_t F5 = 0x0009;
inline constexpr std::uint16_t Esc = 0x000A;
inline constexpr std::uint16_t WinD = 0x000B;
}  // namespace hotkey_preset

// HOTKEY_KEYS execution constants (AgentHost.HotkeyKeysHoldMs / StepGapMs).
inline constexpr int kHotkeyKeysHoldMs = 30;
inline constexpr int kHotkeyKeysStepGapMs = 50;

}  // namespace fennec::domain