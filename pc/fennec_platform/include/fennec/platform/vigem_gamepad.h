// ViGEmClient-backed virtual Xbox 360 gamepad (GAMEPAD_TAP/BTN/AXIS).
// The native ViGEmClient.dll is loaded dynamically so a missing driver/DLL degrades to
// available()=false (handshake caps omit the gamepad bits) instead of failing startup.
#pragma once

#include <memory>

#include "fennec/domain/ports/i_gamepad.h"

namespace fennec::platform {

std::unique_ptr<fennec::domain::IGamepad> create_vigem_gamepad();

}  // namespace fennec::platform