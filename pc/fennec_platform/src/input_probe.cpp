#include "fennec/platform/input_probe.h"

#include <vector>

namespace fennec::platform {
namespace {

constexpr wchar_t kProbeClass[] = L"FennecToolsInputProbe";
constexpr int kEditId = 1001;

bool ensure_class_registered() {
    static bool registered = []() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &InputProbeWindow::windowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = kProbeClass;
        const auto atom = RegisterClassExW(&wc);
        return atom != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }();
    return registered;
}

}  // namespace

InputProbeWindow::~InputProbeWindow() { destroy(); }

bool InputProbeWindow::create(const wchar_t* title) {
    if (hwnd_ != nullptr) return true;
    if (!ensure_class_registered()) return false;

    hwnd_ = CreateWindowExW(WS_EX_TOPMOST, kProbeClass, title ? title : L"FennecTools",
                            WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 460, 180,
                            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (hwnd_ == nullptr) return false;
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    edit_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL,
                            10, 10, 430, 120, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditId)),
                            GetModuleHandleW(nullptr), nullptr);
    if (edit_ == nullptr) {
        destroy();
        return false;
    }
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),
                 TRUE);
    return true;
}

void InputProbeWindow::destroy() {
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        pump();
    }
    hwnd_ = nullptr;
    edit_ = nullptr;
}

bool InputProbeWindow::activate() {
    if (hwnd_ == nullptr) return false;
    ShowWindow(hwnd_, SW_SHOW);
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    pump();
    SetForegroundWindow(hwnd_);
    SetActiveWindow(hwnd_);
    pump();
    SetFocus(edit_);
    pump();
    return GetForegroundWindow() == hwnd_;
}

void InputProbeWindow::pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void InputProbeWindow::clearText() {
    if (edit_ != nullptr) SetWindowTextW(edit_, L"");
}

std::wstring InputProbeWindow::text() const {
    if (edit_ == nullptr) return {};
    const int length = GetWindowTextLengthW(edit_);
    if (length <= 0) return {};
    std::vector<wchar_t> buffer(static_cast<std::size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(edit_, buffer.data(), length + 1);
    if (copied <= 0) return {};
    return std::wstring(buffer.data(), static_cast<std::size_t>(copied));
}

void InputProbeWindow::moveCursorToCenter() {
    if (hwnd_ == nullptr) return;
    RECT rect{};
    if (!GetWindowRect(hwnd_, &rect)) return;
    SetCursorPos(rect.left + (rect.right - rect.left) / 2,
                 rect.top + (rect.bottom - rect.top) / 2);
}

LRESULT CALLBACK InputProbeWindow::windowProc(HWND hwnd, UINT message, WPARAM wparam,
                                              LPARAM lparam) {
    switch (message) {
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY: {
            auto* self = reinterpret_cast<InputProbeWindow*>(
                GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (self != nullptr) {
                self->hwnd_ = nullptr;
                self->edit_ = nullptr;
            }
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

}  // namespace fennec::platform