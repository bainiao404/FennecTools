// Windows input injection factory (SendInput). The concrete class is private to the .cpp.
#pragma once

#include <memory>

#include "st/domain/ports/i_input_injector.h"

namespace st::platform {

std::unique_ptr<st::domain::IInputInjector> create_windows_input_injector();

}  // namespace st::platform