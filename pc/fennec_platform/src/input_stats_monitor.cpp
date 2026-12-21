#include "fennec/platform/input_stats_monitor.h"

#include <cstdlib>
#include <chrono>
#include <exception>
#include <utility>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::platform {
namespace {

// Coarse 128x72 cell over the virtual desktop; -1 when the point is outside.
int pointer_cell(const POINT& point) {
    return fennec::domain::screen_time_heat_cell(
        point.x, point.y, GetSystemMetrics(SM_XVIRTUALSCREEN),
        GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN),
        GetSystemMetrics(SM_CYVIRTUALSCREEN));
}

int key_heat_code(DWORD vk, bool extended) {
    const int code = static_cast<int>(vk);
    if (vk == VK_RETURN && extended) return fennec::domain::kScreenTimeNumpadEnterCode;
    return code;
}

}  // namespace

std::atomic<InputStatsMonitor*> InputStatsMonitor::instance_{nullptr};

InputStatsMonitor::InputStatsMonitor() = default;

InputStatsMonitor::~InputStatsMonitor() { stop(); }

bool InputStatsMonitor::start(QString* error) {
    if (error != nullptr) error->clear();
    if (running()) return true;
    if (hook_thread_.joinable()) stop();

    InputStatsMonitor* expected = nullptr;
    if (!instance_.compare_exchange_strong(expected, this,
                                           std::memory_order_acq_rel)) {
        if (error != nullptr) {
            *error = QStringLiteral("another input monitor is active");
        }
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(data_mutex_);
        reset_counters();
        key_down_.fill(false);
        has_last_mouse_ = false;
        pending_key_counts_.clear();
        pending_move_cells_.clear();
        pending_click_cells_.clear();
    }
    stop_requested_.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(start_mutex_);
        start_ready_ = false;
        start_ok_ = false;
        start_error_.clear();
    }

    try {
        hook_thread_ = std::thread(&InputStatsMonitor::hook_thread_main, this);
    } catch (const std::exception& exception) {
        InputStatsMonitor* self = this;
        instance_.compare_exchange_strong(self, nullptr,
                                          std::memory_order_acq_rel);
        if (error != nullptr) {
            *error = QStringLiteral("input monitor thread failed: %1")
                         .arg(QString::fromLocal8Bit(exception.what()));
        }
        return false;
    }

    bool ready = false;
    bool ok = false;
    QString worker_error;
    {
        std::unique_lock<std::mutex> lock(start_mutex_);
        ready = start_cv_.wait_for(
            lock, std::chrono::seconds(5),
            [this]() { return start_ready_; });
        if (ready) {
            ok = start_ok_;
            worker_error = start_error_;
        }
    }
    if (!ready) {
        stop();
        if (error != nullptr) {
            *error = QStringLiteral("input monitor thread did not start");
        }
        return false;
    }
    if (!ok) {
        stop();
        if (error != nullptr) *error = worker_error;
        return false;
    }
    return true;
}

void InputStatsMonitor::stop() {
    stop_requested_.store(true, std::memory_order_release);
    if (hook_thread_.joinable()) {
        const DWORD thread_id =
            hook_thread_id_.load(std::memory_order_acquire);
        if (thread_id != 0) {
            PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
        }
        hook_thread_.join();
    }
    running_.store(false, std::memory_order_release);
    InputStatsMonitor* expected = this;
    instance_.compare_exchange_strong(expected, nullptr,
                                      std::memory_order_acq_rel);
    hook_thread_id_.store(0, std::memory_order_release);
    keyboard_hook_ = nullptr;
    mouse_hook_ = nullptr;

    std::lock_guard<std::mutex> lock(data_mutex_);
    key_down_.fill(false);
    has_last_mouse_ = false;
    pending_key_counts_.clear();
    pending_move_cells_.clear();
    pending_click_cells_.clear();
}

void InputStatsMonitor::hook_thread_main() {
    hook_thread_id_.store(GetCurrentThreadId(), std::memory_order_release);
    // Create this thread's message queue before installing the hooks.
    MSG message = {};
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);

    QString hook_error;
    keyboard_hook_ =
        SetWindowsHookExW(WH_KEYBOARD_LL, &InputStatsMonitor::keyboard_proc,
                          GetModuleHandleW(nullptr), 0);
    if (keyboard_hook_ == nullptr) {
        hook_error = QStringLiteral("SetWindowsHookEx(WH_KEYBOARD_LL) failed: %1")
                         .arg(GetLastError());
    } else {
        mouse_hook_ =
            SetWindowsHookExW(WH_MOUSE_LL, &InputStatsMonitor::mouse_proc,
                              GetModuleHandleW(nullptr), 0);
        if (mouse_hook_ == nullptr) {
            hook_error =
                QStringLiteral("SetWindowsHookEx(WH_MOUSE_LL) failed: %1")
                    .arg(GetLastError());
            UnhookWindowsHookEx(keyboard_hook_);
            keyboard_hook_ = nullptr;
        }
    }

    if (!hook_error.isEmpty()) {
        {
            std::lock_guard<std::mutex> lock(start_mutex_);
            start_ok_ = false;
            start_error_ = hook_error;
            start_ready_ = true;
        }
        start_cv_.notify_all();
        InputStatsMonitor* self = this;
        instance_.compare_exchange_strong(self, nullptr,
                                          std::memory_order_acq_rel);
        return;
    }

    running_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(start_mutex_);
        start_ok_ = true;
        start_ready_ = true;
    }
    start_cv_.notify_all();

    while (!stop_requested_.load(std::memory_order_acquire) &&
           GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (mouse_hook_ != nullptr) {
        UnhookWindowsHookEx(mouse_hook_);
        mouse_hook_ = nullptr;
    }
    if (keyboard_hook_ != nullptr) {
        UnhookWindowsHookEx(keyboard_hook_);
        keyboard_hook_ = nullptr;
    }
    running_.store(false, std::memory_order_release);
    InputStatsMonitor* self = this;
    instance_.compare_exchange_strong(self, nullptr,
                                      std::memory_order_acq_rel);
}

void InputStatsMonitor::set_enabled(bool enabled) {
    std::lock_guard<std::mutex> lock(data_mutex_);
    enabled_ = enabled;
    key_down_.fill(false);
    has_last_mouse_ = false;
    pending_key_counts_.clear();
    pending_move_cells_.clear();
    pending_click_cells_.clear();
}

void InputStatsMonitor::set_include_injected(bool include) {
    std::lock_guard<std::mutex> lock(data_mutex_);
    include_injected_ = include;
    has_last_mouse_ = false;
}

void InputStatsMonitor::set_detailed_enabled(bool enabled) {
    std::lock_guard<std::mutex> lock(data_mutex_);
    detailed_enabled_ = enabled;
    if (!enabled) {
        pending_key_counts_.clear();
        pending_move_cells_.clear();
        pending_click_cells_.clear();
    }
}

void InputStatsMonitor::sample_pointer_cell() {
    {
        std::lock_guard<std::mutex> lock(data_mutex_);
        if (!enabled_ || !detailed_enabled_) return;
    }
    POINT point{};
    if (!GetCursorPos(&point)) return;
    const int cell = pointer_cell(point);
    if (cell < 0) return;
    std::lock_guard<std::mutex> lock(data_mutex_);
    if (!enabled_ || !detailed_enabled_) return;
    ++pending_move_cells_[cell];
}

double InputStatsMonitor::virtual_screen_aspect() {
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width <= 0 || height <= 0) return 16.0 / 9.0;
    return static_cast<double>(width) / static_cast<double>(height);
}

InputStatsSnapshot InputStatsMonitor::take_delta() {
    InputStatsSnapshot delta;
    std::lock_guard<std::mutex> lock(data_mutex_);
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
    InputStatsMonitor* self = instance_.load(std::memory_order_acquire);
    if (self != nullptr && n_code == HC_ACTION) {
        const auto* info = reinterpret_cast<KBDLLHOOKSTRUCT*>(l_param);
        if (info != nullptr) self->on_keyboard(w_param, *info);
    }
    return CallNextHookEx(nullptr, n_code, w_param, l_param);
}

LRESULT CALLBACK InputStatsMonitor::mouse_proc(int n_code, WPARAM w_param,
                                               LPARAM l_param) {
    InputStatsMonitor* self = instance_.load(std::memory_order_acquire);
    if (self != nullptr && n_code == HC_ACTION) {
        const auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(l_param);
        if (info != nullptr) self->on_mouse(w_param, *info);
    }
    return CallNextHookEx(nullptr, n_code, w_param, l_param);
}

void InputStatsMonitor::on_keyboard(WPARAM w_param,
                                    const KBDLLHOOKSTRUCT& info) {
    std::lock_guard<std::mutex> lock(data_mutex_);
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
    std::lock_guard<std::mutex> lock(data_mutex_);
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
    // Caller must hold data_mutex_;
    key_presses_ = 0;
    mouse_clicks_ = 0;
    wheel_notches_ = 0;
    mouse_move_px_ = 0;
    last_key_presses_ = 0;
    last_mouse_clicks_ = 0;
    last_wheel_notches_ = 0;
    last_mouse_move_px_ = 0;
}

}  // namespace fennec::platform