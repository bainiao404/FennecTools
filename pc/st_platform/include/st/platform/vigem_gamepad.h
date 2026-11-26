// ViGEmClient-backed virtual Xbox 360 gamepad (GAMEPAD_TAP/BTN/AXIS).
// The native ViGEmClient.dll is loaded dynamically so a missing driver/DLL degrades to
// available()=false (handshake caps omit the gamepad bits) instead of failing startup.
#pragma once

#include <memory>

#include "st/domain/ports/i_gamepad.h"

namespace st::platform {

std::unique_ptr<st::domain::IGamepad> create_vigem_gamepad();

}  // namespace st::platform