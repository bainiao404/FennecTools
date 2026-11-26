// Windows clipboard port: owns a QThread with a WindowsClipboard worker so receive-side
// writes never block the core thread (OpenClipboard retries can spin ~200ms).
#pragma once

#include <memory>

#include "st/domain/ports/i_clipboard_port.h"

namespace st::platform {

std::unique_ptr<st::domain::IClipboardPort> create_windows_clipboard_port();

}  // namespace st::platform