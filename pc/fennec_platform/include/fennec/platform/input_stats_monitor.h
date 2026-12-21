// Aggregate low-level keyboard/mouse input counters (0.44.0 input stats).
//
// Uses WH_KEYBOARD_LL / WH_MOUSE_LL on a dedicated worker thread with its own
// message loop. Keeping the hooks off the Qt GUI thread is deliberate: Windows
// delivers low-level hook callbacks synchronously to the installing thread, so
// a GUI-thread stall (startup, database, COM, painting) would otherwise freeze
// system-wide mouse and keyboard input. Counts, per-key press totals and coarse
// (128x72) virtual-desktop cells are kept for the heatmaps; no text, key
// sequence, raw coordinates or window titles. Injected events are excluded by
// default.
#pragma once

#include <QHash>
#include <QString>

#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <windows.h>

namespace fennec::platform {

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

    // Spawns a dedicated hook thread, installs both hooks there, and waits until
    // the thread is ready. Never installs a hook on the calling thread.
    bool start(QString* error = nullptr);
    void stop();
    [[nodiscard]] bool running() const {
        return running_.load(std::memory_order_acquire);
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
    void hook_thread_main();

    static std::atomic<InputStatsMonitor*> instance_;

    std::thread hook_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<DWORD> hook_thread_id_{0};

    // Serializes counter/map access between the hook thread and the GUI thread.
    mutable std::mutex data_mutex_;
    // Handshake for start()/hook_thread_main().
    std::mutex start_mutex_;
    std::condition_variable start_cv_;
    bool start_ready_ = false;
    bool start_ok_ = false;
    QString start_error_;

    // Owned by the hook thread while running.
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

}  // namespace fennec::platform