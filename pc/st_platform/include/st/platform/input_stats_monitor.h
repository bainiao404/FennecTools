// Aggregate low-level keyboard/mouse input counters (0.44.0 input stats).
//
// Uses WH_KEYBOARD_LL / WH_MOUSE_LL on the installing thread. Counts, per-key press
// totals and coarse (128x72) virtual-desktop cells are kept for the heatmaps; no
// text, key sequence, raw coordinates or window titles. Injected events
// (SimpleTouch's own phone-driven input, automation) are excluded by default.
#pragma once

#include <QHash>
#include <QString>

#include <array>
#include <windows.h>

namespace st::platform {

struct InputStatsSnapshot {
    quint64 key_presses = 0;
    quint64 mouse_clicks = 0;
    quint64 wheel_notches = 0;
    quint64 mouse_move_px = 0;
    // Deltas since the previous call; empty when detailed capture is disabled.
    QHash<int, quint64> key_counts;
    QHash<int, quint64> move_cells;
    QHash<int, quint64> click_cells;
};

class InputStatsMonitor {
public:
    InputStatsMonitor();
    ~InputStatsMonitor();

    InputStatsMonitor(const InputStatsMonitor&) = delete;
    InputStatsMonitor& operator=(const InputStatsMonitor&) = delete;

    // Installs both hooks on the current (message-pumping) thread.
    bool start(QString* error = nullptr);
    void stop();
    [[nodiscard]] bool running() const {
        return keyboard_hook_ != nullptr || mouse_hook_ != nullptr;
    }

    // Disabled hooks keep receiving events but do not count them.
    void set_enabled(bool enabled);
    // Diagnostics only; production keeps injected events excluded.
    void set_include_injected(bool include);
    // Per-key and per-cell heatmap capture; independent of the aggregate counters.
    void set_detailed_enabled(bool enabled);

    // Samples the cursor position into the movement heat grid (1 Hz caller). Only
    // valid while enabled + detailed capture; no-op otherwise.
    void sample_pointer_cell();

    // Width/height of the virtual desktop; 16:9 fallback for headless sessions.
    [[nodiscard]] static double virtual_screen_aspect();

    // Returns counts since the previous call (deltas), then resets the baseline.
    [[nodiscard]] InputStatsSnapshot take_delta();

private:
    static LRESULT CALLBACK keyboard_proc(int n_code, WPARAM w_param, LPARAM l_param);
    static LRESULT CALLBACK mouse_proc(int n_code, WPARAM w_param, LPARAM l_param);
    void on_keyboard(WPARAM w_param, const KBDLLHOOKSTRUCT& info);
    void on_mouse(WPARAM w_param, const MSLLHOOKSTRUCT& info);
    void reset_counters();

    static InputStatsMonitor* instance_;

    HHOOK keyboard_hook_ = nullptr;
    HHOOK mouse_hook_ = nullptr;
    bool enabled_ = true;
    bool include_injected_ = false;
    bool detailed_enabled_ = true;

    quint64 key_presses_ = 0;
    quint64 mouse_clicks_ = 0;
    quint64 wheel_notches_ = 0;
    quint64 mouse_move_px_ = 0;
    quint64 last_key_presses_ = 0;
    quint64 last_mouse_clicks_ = 0;
    quint64 last_wheel_notches_ = 0;
    quint64 last_mouse_move_px_ = 0;

    QHash<int, quint64> pending_key_counts_;
    QHash<int, quint64> pending_move_cells_;
    QHash<int, quint64> pending_click_cells_;

    std::array<bool, 256> key_down_{};
    POINT last_mouse_{};
    bool has_last_mouse_ = false;
};

}  // namespace st::platform