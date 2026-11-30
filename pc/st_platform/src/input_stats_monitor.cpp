#include "st/platform/input_stats_monitor.h"

#include <cstdlib>
#include <utility>

#include "st/domain/screen_time/screen_time_model.h"

namespace st::platform {
namespace {

// Coarse 128x72 cell over the virtual desktop; -1 when the point is outside.
int pointer_cell(const POINT& point) {
    return st::domain::screen_time_heat_cell(
        point.x, point.y, GetSystemMetrics(SM_XVIRTUALSCREEN),
        GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN),
        GetSystemMetrics(SM_CYVIRTUALSCREEN));
}

int key_heat_code(DWORD vk, bool extended) {
    const int code = static_cast<int>(vk);
    if (vk == VK_RETURN && extended) return st::domain::kScreenTimeNumpadEnterCode;
    return code;
}

}  // namespace

InputStatsMonitor* InputStatsMonitor::instance_ = nullptr;

InputStatsMonitor::InputStatsMonitor() = default;

InputStatsMonitor::~InputStatsMonitor() { stop(); }

bool InputStatsMonitor::start(QString* error) {
    if (running()) return true;
    if (instance_ != nullptr && instance_ != this) {
        if (error != nullptr) *error = QStringLiteral("another input monitor is active");
        return false;
    }
    reset_counters();
    key_down_.fill(false);
    has_last_mouse_ = false;
    pending_key_counts_.clear();
    pending_move_cells_.clear();
    pending_click_cells_.clear();
    instance_ = this;

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    keyboard_hook_ =
        SetWindowsHookExW(WH_KEYBOARD_LL, &InputStatsMonitor::keyboard_proc, instance, 0);
    if (keyboard_hook_ == nullptr) {
        const DWORD code = GetLastError();
        instance_ = nullptr;
        if (error != nullptr) {
            *error = QStringLiteral("SetWindowsHookEx(WH_KEYBOARD_LL) failed: %1")
                         .arg(code);
        }
        return false;
    }
    mouse_hook_ =
        SetWindowsHookExW(WH_MOUSE_LL, &InputStatsMonitor::mouse_proc, instance, 0);
    if (mouse_hook_ == nullptr) {
        const DWORD code = GetLastError();
        UnhookWindowsHookEx(keyboard_hook_);
        keyboard_hook_ = nullptr;
        instance_ = nullptr;
        if (error != nullptr) {
            *error = QStringLiteral("SetWindowsHookEx(WH_MOUSE_LL) failed: %1")
                         .arg(code);
        }
        return false;
    }
    return true;
}

void InputStatsMonitor::stop() {
    if (keyboard_hook_ != nullptr) {
        UnhookWindowsHookEx(keyboard_hook_);
        keyboard_hook_ = nullptr;
    }
    if (mouse_hook_ != nullptr) {
        UnhookWindowsHookEx(mouse_hook_);
        mouse_hook_ = nullptr;
    }
    if (instance_ == this) instance_ = nullptr;
    key_down_.fill(false);
    has_last_mouse_ = false;
    pending_key_counts_.clear();
    pending_move_cells_.clear();
    pending_click_cells_.clear();
}

void InputStatsMonitor::set_enabled(bool enabled) {
    enabled_ = enabled;
    key_down_.fill(false);
    has_last_mouse_ = false;
    pending_key_counts_.clear();
    pending_move_cells_.clear();
    pending_click_cells_.clear();
}

void InputStatsMonitor::set_include_injected(bool include) {
    include_injected_ = include;
    has_last_mouse_ = false;
}

void InputStatsMonitor::set_detailed_enabled(bool enabled) {
    detailed_enabled_ = enabled;
    if (!enabled) {
        pending_key_counts_.clear();
        pending_move_cells_.clear();
        pending_click_cells_.clear();
    }
}

void InputStatsMonitor::sample_pointer_cell() {
    if (!enabled_ || !detailed_enabled_) return;
    POINT point{};
    if (!GetCursorPos(&point)) return;
    const int cell = pointer_cell(point);
    if (cell >= 0) ++pending_move_cells_[cell];
}

double InputStatsMonitor::virtual_screen_aspect() {
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width <= 0 || height <= 0) return 16.0 / 9.0;
    return static_cast<double>(width) / static_cast<double>(height);
}

InputStatsSnapshot InputStatsMonitor::take_delta() {
    InputStatsSnapshot delta;
    delta.key_presses = key_presses_ - last_key_presses_;
    delta.mouse_clicks = mouse_clicks_ - last_mouse_clicks_;
    delta.wheel_notches = wheel_notches_ - last_wheel_notches_;
    delta.mouse_move_px = mouse_move_px_ - last_mouse_move_px_;
    last_key_presses_ = key_presses_;
    last_mouse_clicks_ = mouse_clicks_;
    last_wheel_notches_ = wheel_notches_;
    last_mouse_move_px_ = mouse_move_px_;
    if (detailed_enabled_) {
        delta.key_counts = std::move(pending_key_counts_);
        delta.move_cells = std::move(pending_move_cells_);
        delta.click_cells = std::move(pending_click_cells_);
    }
    pending_key_counts_.clear();
    pending_move_cells_.clear();
    pending_click_cells_.clear();
    return delta;
}

LRESULT CALLBACK InputStatsMonitor::keyboard_proc(int n_code, WPARAM w_param,
                                                  LPARAM l_param) {
    InputStatsMonitor* self = instance_;
    if (self != nullptr && n_code == HC_ACTION) {
        const auto* info = reinterpret_cast<KBDLLHOOKSTRUCT*>(l_param);
        if (info != nullptr) self->on_keyboard(w_param, *info);
    }
    return CallNextHookEx(nullptr, n_code, w_param, l_param);
}

LRESULT CALLBACK InputStatsMonitor::mouse_proc(int n_code, WPARAM w_param,
                                               LPARAM l_param) {
    InputStatsMonitor* self = instance_;
    if (self != nullptr && n_code == HC_ACTION) {
        const auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(l_param);
        if (info != nullptr) self->on_mouse(w_param, *info);
    }
    return CallNextHookEx(nullptr, n_code, w_param, l_param);
}

void InputStatsMonitor::on_keyboard(WPARAM w_param, const KBDLLHOOKSTRUCT& info) {
    const bool injected =
        (info.flags & (LLKHF_INJECTED | LLKHF_LOWER_IL_INJECTED)) != 0;
    if (injected && !include_injected_) return;
    if (!enabled_) return;

    const DWORD vk = info.vkCode;
    if (w_param == WM_KEYDOWN || w_param == WM_SYSKEYDOWN) {
        if (vk < key_down_.size() && !key_down_[vk]) {
            key_down_[vk] = true;
            ++key_presses_;
            if (detailed_enabled_) {
                const bool extended = (info.flags & LLKHF_EXTENDED) != 0;
                ++pending_key_counts_[key_heat_code(vk, extended)];
            }
        }
        return;
    }
    if (w_param == WM_KEYUP || w_param == WM_SYSKEYUP) {
        if (vk < key_down_.size()) key_down_[vk] = false;
    }
}

void InputStatsMonitor::on_mouse(WPARAM w_param, const MSLLHOOKSTRUCT& info) {
    const bool injected =
        (info.flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) != 0;

    if (w_param == WM_MOUSEMOVE) {
        if (has_last_mouse_) {
            const LONG dx = info.pt.x - last_mouse_.x;
            const LONG dy = info.pt.y - last_mouse_.y;
            if (enabled_ && (!injected || include_injected_)) {
                mouse_move_px_ += static_cast<quint64>(std::abs(dx) + std::abs(dy));
            }
        }
        last_mouse_ = info.pt;
        has_last_mouse_ = true;
        return;
    }
    if (injected && !include_injected_) return;
    if (!enabled_) return;

    switch (w_param) {
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN: {
            ++mouse_clicks_;
            if (detailed_enabled_) {
                const int cell = pointer_cell(info.pt);
                if (cell >= 0) ++pending_click_cells_[cell];
            }
            break;
        }
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            const short delta = static_cast<short>(HIWORD(info.mouseData));
            int notches = std::abs(static_cast<int>(delta)) / WHEEL_DELTA;
            if (notches == 0 && delta != 0) notches = 1;
            wheel_notches_ += static_cast<quint64>(notches);
            break;
        }
        default: break;
    }
}

void InputStatsMonitor::reset_counters() {
    key_presses_ = 0;
    mouse_clicks_ = 0;
    wheel_notches_ = 0;
    mouse_move_px_ = 0;
    last_key_presses_ = 0;
    last_mouse_clicks_ = 0;
    last_wheel_notches_ = 0;
    last_mouse_move_px_ = 0;
}

}  // namespace st::platform