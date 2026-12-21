#include "fennec/platform/desktop_monitor.h"

#include <QDebug>
#include <QFileInfo>
#include <QString>

#include <powersetting.h>
#include <wtsapi32.h>

#include <cwchar>
#include <vector>

namespace fennec::platform {
namespace {

constexpr wchar_t kWindowClass[] = L"FennecToolsScreenTimeMonitor";
constexpr qint64 kSessionPollMs = 30000;
constexpr qint64 kIdentityCacheMs = 10000;
constexpr int kMaxPathChars = 32768;

struct CoreWindowSearch {
    DWORD pid = 0;
};

BOOL CALLBACK find_core_window_proc(HWND child, LPARAM param) {
    auto* search = reinterpret_cast<CoreWindowSearch*>(param);
    wchar_t class_name[128] = {};
    if (GetClassNameW(child, class_name, 128) > 0 &&
        std::wcscmp(class_name, L"Windows.UI.Core.CoreWindow") == 0) {
        DWORD pid = 0;
        GetWindowThreadProcessId(child, &pid);
        if (pid != 0) {
            search->pid = pid;
            return FALSE;
        }
    }
    return TRUE;
}

bool is_desktop_class(const wchar_t* class_name) {
    return std::wcscmp(class_name, L"Progman") == 0 ||
           std::wcscmp(class_name, L"WorkerW") == 0 ||
           std::wcscmp(class_name, L"Shell_TrayWnd") == 0 ||
           std::wcscmp(class_name, L"Shell_SecondaryTrayWnd") == 0;
}

QString process_path(DWORD pid) {
    if (pid == 0) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) return {};
    wchar_t buffer[kMaxPathChars] = {};
    DWORD size = kMaxPathChars;
    QString path;
    if (QueryFullProcessImageNameW(process, 0, buffer, &size) != FALSE) {
        path = QString::fromWCharArray(buffer, static_cast<int>(size));
    }
    CloseHandle(process);
    return path;
}

QString version_string(const QString& path, const wchar_t* key) {
    const DWORD size = GetFileVersionInfoSizeW(
        reinterpret_cast<LPCWSTR>(path.utf16()), nullptr);
    if (size == 0) return {};
    std::vector<wchar_t> data(size);
    if (GetFileVersionInfoW(reinterpret_cast<LPCWSTR>(path.utf16()), 0, size,
                            data.data()) == FALSE) {
        return {};
    }
    struct Translation {
        WORD language;
        WORD code_page;
    };
    Translation* translations = nullptr;
    UINT translation_bytes = 0;
    if (VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation",
                       reinterpret_cast<LPVOID*>(&translations),
                       &translation_bytes) == FALSE ||
        translation_bytes < sizeof(Translation)) {
        return {};
    }
    const int count = static_cast<int>(translation_bytes / sizeof(Translation));
    for (int i = 0; i < count; ++i) {
        wchar_t query[128] = {};
        std::swprintf(query, 128, L"\\StringFileInfo\\%04x%04x\\%s",
                      translations[i].language, translations[i].code_page, key);
        wchar_t* value = nullptr;
        UINT value_chars = 0;
        if (VerQueryValueW(data.data(), query, reinterpret_cast<LPVOID*>(&value),
                           &value_chars) != FALSE &&
            value != nullptr && value_chars > 1) {
            const QString text = QString::fromWCharArray(value).trimmed();
            if (!text.isEmpty()) return text;
        }
    }
    return {};
}

}  // namespace

DesktopMonitor::DesktopMonitor() = default;

DesktopMonitor::~DesktopMonitor() { stop(); }

bool DesktopMonitor::start(QString* error) {
    if (hwnd_ != nullptr) return true;
    reset_state();

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class = {};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = &DesktopMonitor::static_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = kWindowClass;
    RegisterClassExW(&window_class);  // Already registered on restart is fine.

    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kWindowClass, L"",
                            WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (hwnd_ == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("CreateWindowExW failed: %1").arg(GetLastError());
        }
        return false;
    }

    monotonic_.start();
    last_session_query_ms_ = -kSessionPollMs;
    refresh_session_state();

    wts_registered_ =
        WTSRegisterSessionNotification(hwnd_, NOTIFY_FOR_THIS_SESSION) != FALSE;
    if (!wts_registered_) {
        qWarning("screen_time: WTSRegisterSessionNotification failed: %lu",
                 static_cast<unsigned long>(GetLastError()));
    }

    GUID display_state = GUID_SESSION_DISPLAY_STATUS;
    HPOWERNOTIFY notify = RegisterPowerSettingNotification(
        hwnd_, &display_state, DEVICE_NOTIFY_WINDOW_HANDLE);
    if (notify != nullptr) {
        power_notify_ = notify;
        power_registered_ = true;
    } else {
        qWarning("screen_time: RegisterPowerSettingNotification failed: %lu",
                 static_cast<unsigned long>(GetLastError()));
    }
    return true;
}

void DesktopMonitor::stop() {
    if (power_registered_ && power_notify_ != nullptr) {
        UnregisterPowerSettingNotification(
            reinterpret_cast<HPOWERNOTIFY>(power_notify_));
    }
    power_notify_ = nullptr;
    power_registered_ = false;

    if (wts_registered_ && hwnd_ != nullptr) {
        WTSUnRegisterSessionNotification(hwnd_);
    }
    wts_registered_ = false;

    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    reset_state();
    identity_cache_.clear();
    name_cache_.clear();
}

fennec::domain::ScreenTimeSample DesktopMonitor::sample() {
    fennec::domain::ScreenTimeSample sample;
    sample.monotonic_ms = monotonic_.isValid() ? monotonic_.elapsed() : 0;
    sample.wall_ms = QDateTime::currentMSecsSinceEpoch();
    sample.day = QDate::currentDate().toString(Qt::ISODate);
    if (sample.monotonic_ms - last_session_query_ms_ >= kSessionPollMs) {
        refresh_session_state();
    }
    sample.session_active = session_active_ && !suspended_;
    sample.locked = locked_;
    sample.display_on = display_on_;
    sample.idle_ms = idle_ms();
    fill_foreground(GetForegroundWindow(), sample.monotonic_ms, &sample);
    return sample;
}

LRESULT CALLBACK DesktopMonitor::static_window_proc(HWND hwnd, UINT message,
                                                    WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    auto* self = reinterpret_cast<DesktopMonitor*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self != nullptr) return self->handle_message(hwnd, message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT DesktopMonitor::handle_message(HWND hwnd, UINT message, WPARAM wparam,
                                       LPARAM lparam) {
    switch (message) {
        case WM_WTSSESSION_CHANGE:
            switch (static_cast<int>(wparam)) {
                case WTS_SESSION_LOCK: locked_ = true; break;
                case WTS_SESSION_UNLOCK: locked_ = false; break;
                case WTS_CONSOLE_CONNECT:
                case WTS_REMOTE_CONNECT:
                case WTS_SESSION_LOGON:
                    session_active_ = true;
                    break;
                case WTS_CONSOLE_DISCONNECT:
                case WTS_REMOTE_DISCONNECT:
                case WTS_SESSION_LOGOFF:
                    session_active_ = false;
                    break;
                default: break;
            }
            return 0;
        case WM_POWERBROADCAST:
            if (wparam == PBT_POWERSETTINGCHANGE) {
                auto* setting = reinterpret_cast<POWERBROADCAST_SETTING*>(lparam);
                if (setting != nullptr && setting->DataLength >= sizeof(BYTE) &&
                    (IsEqualGUID(setting->PowerSetting, GUID_SESSION_DISPLAY_STATUS) ||
                     IsEqualGUID(setting->PowerSetting, GUID_CONSOLE_DISPLAY_STATE))) {
                    display_on_ = setting->Data[0] != 0;
                }
            } else if (wparam == PBT_APMSUSPEND) {
                suspended_ = true;
            } else if (wparam == PBT_APMRESUMEAUTOMATIC ||
                       wparam == PBT_APMRESUMESUSPEND) {
                suspended_ = false;
                refresh_session_state();
            }
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void DesktopMonitor::refresh_session_state() {
    if (monotonic_.isValid()) {
        last_session_query_ms_ = monotonic_.elapsed();
    }

    WTS_CONNECTSTATE_CLASS connect_state = WTSDisconnected;
    LPWSTR connect_buffer = nullptr;
    DWORD connect_bytes = 0;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION,
                                    WTSConnectState, &connect_buffer,
                                    &connect_bytes) != FALSE &&
        connect_buffer != nullptr &&
        connect_bytes >= sizeof(WTS_CONNECTSTATE_CLASS)) {
        connect_state =
            *reinterpret_cast<WTS_CONNECTSTATE_CLASS*>(connect_buffer);
        session_active_ = connect_state == WTSActive;
    }
    if (connect_buffer != nullptr) WTSFreeMemory(connect_buffer);

    PWTSINFOEXW info = nullptr;
    DWORD info_bytes = 0;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION,
                                    WTSSessionInfoEx,
                                    reinterpret_cast<LPWSTR*>(&info),
                                    &info_bytes) != FALSE &&
        info != nullptr && info_bytes >= sizeof(WTSINFOEXW)) {
        if (info->Level == 1) {
            locked_ = info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
        }
        WTSFreeMemory(info);
    }
}

void DesktopMonitor::reset_state() {
    session_active_ = true;
    locked_ = false;
    display_on_ = true;
    suspended_ = false;
    last_session_query_ms_ = -kSessionPollMs;
}

qint64 DesktopMonitor::idle_ms() const {
    LASTINPUTINFO info = {};
    info.cbSize = sizeof(info);
    if (GetLastInputInfo(&info) == FALSE) return 0;
    const DWORD elapsed = GetTickCount() - info.dwTime;
    return static_cast<qint64>(elapsed);
}

void DesktopMonitor::fill_foreground(HWND hwnd, qint64 now_ms,
                                     fennec::domain::ScreenTimeSample* sample) const {
    if (sample == nullptr) return;
    if (hwnd == nullptr) {
        sample->app_key = QStringLiteral("shell:desktop");
        sample->display_name = QStringLiteral("桌面");
        return;
    }

    wchar_t class_name[256] = {};
    if (GetClassNameW(hwnd, class_name, 256) > 0 && is_desktop_class(class_name)) {
        sample->app_key = QStringLiteral("shell:desktop");
        sample->display_name = QStringLiteral("桌面");
        return;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) {
        sample->app_key = QStringLiteral("self");
        sample->display_name = QStringLiteral("FennecTools");
        return;
    }

    const CachedIdentity identity = resolve_identity(pid, hwnd, now_ms);
    sample->app_key = identity.app_key;
    sample->display_name = identity.display_name;
    sample->exe_path = identity.exe_path;
}

DesktopMonitor::CachedIdentity DesktopMonitor::resolve_identity(
    DWORD pid, HWND hwnd, qint64 now_ms) const {
    const auto cached = identity_cache_.constFind(pid);
    if (cached != identity_cache_.cend() &&
        now_ms - cached->cached_at_ms < kIdentityCacheMs) {
        return cached.value();
    }

    QString path = process_path(pid);
    if (!path.isEmpty() &&
        QFileInfo(path).fileName().compare(QStringLiteral("ApplicationFrameHost.exe"),
                                           Qt::CaseInsensitive) == 0) {
        CoreWindowSearch search;
        EnumChildWindows(hwnd, find_core_window_proc,
                         reinterpret_cast<LPARAM>(&search));
        if (search.pid != 0) {
            const QString child_path = process_path(search.pid);
            if (!child_path.isEmpty()) path = child_path;
        }
    }

    CachedIdentity identity;
    if (path.isEmpty()) {
        identity.app_key = QStringLiteral("protected");
        identity.display_name = QStringLiteral("受保护的应用");
    } else {
        identity.app_key = fennec::domain::normalize_screen_time_app_key(path);
        identity.display_name = display_name_for_path(path);
        identity.exe_path = path;
    }
    identity.cached_at_ms = now_ms;
    identity_cache_.insert(pid, identity);
    return identity;
}

QString DesktopMonitor::display_name_for_path(const QString& path) const {
    const auto cached = name_cache_.constFind(path);
    if (cached != name_cache_.cend()) return cached.value();
    QString name = version_string(path, L"FileDescription");
    if (name.isEmpty()) name = version_string(path, L"ProductName");
    if (name.isEmpty()) name = QFileInfo(path).completeBaseName();
    if (name.isEmpty()) name = QFileInfo(path).fileName();
    name_cache_.insert(path, name);
    return name;
}

}  // namespace fennec::platform