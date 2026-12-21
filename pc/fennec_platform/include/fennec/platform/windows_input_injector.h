// Windows input injection factory (SendInput). The concrete class is private to the .cpp.
#pragma once

#include <memory>

#include "fennec/domain/ports/i_input_injector.h"

namespace fennec::platform {

std::unique_ptr<fennec::domain::IInputInjector> create_windows_input_injector();

}  // namespace fennec::platform