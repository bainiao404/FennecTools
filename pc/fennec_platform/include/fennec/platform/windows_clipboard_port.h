// Windows clipboard port: owns a QThread with a WindowsClipboard worker so receive-side
// writes never block the core thread (OpenClipboard retries can spin ~200ms).
#pragma once

#include <memory>

#include "fennec/domain/ports/i_clipboard_port.h"

namespace fennec::platform {

std::unique_ptr<fennec::domain::IClipboardPort> create_windows_clipboard_port();

}  // namespace fennec::platform