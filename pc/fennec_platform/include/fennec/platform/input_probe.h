// Diagnostic-only Win32 window with an EDIT control, used by `--probe input` to verify
// SendInput Unicode/tap behavior on a real desktop without typing into an unknown app.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace fennec::platform {

class InputProbeWindow {
public:
    InputProbeWindow() = default;
    ~InputProbeWindow();

    InputProbeWindow(const InputProbeWindow&) = delete;
    InputProbeWindow& operator=(const InputProbeWindow&) = delete;

    bool create(const wchar_t* title);
    void destroy();

    // Shows/raises/focuses the window; returns true when it is the foreground window.
    bool activate();

    // Dispatches pending Win32 messages (call from the owner's poll loop).
    void pump();

    void clearText();
    [[nodiscard]] std::wstring text() const;

    // Moves the cursor to the center of the window (safe click target).
    void moveCursorToCenter();

    // Public only because the window class registration needs its address.
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

private:
    HWND hwnd_ = nullptr;
    HWND edit_ = nullptr;
};

}  // namespace fennec::platform