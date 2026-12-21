// Win32 desktop sampler for screen-time tracking (0.44.0, PC-only).
//
// A 0x0 hidden top-level window receives WM_WTSSESSION_CHANGE and
// WM_POWERBROADCAST notifications; the host's 1 Hz QTimer calls sample(). All methods
// run on the Qt main thread (the hidden window's message pump is Qt's event loop).
#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QString>

#include <windows.h>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::platform {

class DesktopMonitor {
public:
    DesktopMonitor();
    ~DesktopMonitor();

    DesktopMonitor(const DesktopMonitor&) = delete;
    DesktopMonitor& operator=(const DesktopMonitor&) = delete;

    // Creates the hidden window and registers WTS/power notifications. WTS/power
    // registration failures are non-fatal: sampling falls back to 30 s polling and
    // an assumed display-on state.
    bool start(QString* error = nullptr);
    void stop();
    [[nodiscard]] bool running() const { return hwnd_ != nullptr; }

    // Foreground app + session/display/idle state at this instant.
    [[nodiscard]] fennec::domain::ScreenTimeSample sample();

private:
    struct CachedIdentity {
        QString app_key;
        QString display_name;
        QString exe_path;
        qint64 cached_at_ms = 0;
    };

    static LRESULT CALLBACK static_window_proc(HWND hwnd, UINT message, WPARAM wparam,
                                               LPARAM lparam);
    LRESULT handle_message(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    void refresh_session_state();
    void reset_state();
    [[nodiscard]] qint64 idle_ms() const;
    [[nodiscard]] CachedIdentity resolve_identity(DWORD pid, HWND hwnd,
                                                  qint64 now_ms) const;
    [[nodiscard]] QString display_name_for_path(const QString& path) const;
    void fill_foreground(HWND hwnd, qint64 now_ms,
                         fennec::domain::ScreenTimeSample* sample) const;

    HWND hwnd_ = nullptr;
    void* power_notify_ = nullptr;
    bool wts_registered_ = false;
    bool power_registered_ = false;

    bool session_active_ = true;
    bool locked_ = false;
    bool display_on_ = true;
    bool suspended_ = false;

    QElapsedTimer monotonic_;
    qint64 last_session_query_ms_ = -30000;
    mutable QHash<DWORD, CachedIdentity> identity_cache_;
    mutable QHash<QString, QString> name_cache_;
};

}  // namespace fennec::platform