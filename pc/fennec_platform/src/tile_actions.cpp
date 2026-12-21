#include "fennec/platform/tile_actions.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <shellapi.h>

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QUrl>
#include <QVector>

#include <cstddef>

#include "fennec/protocol/constants.h"

namespace fennec::platform {
namespace {

QString process_exe(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) return {};
    wchar_t buffer[MAX_PATH * 4]{};
    DWORD size = static_cast<DWORD>(std::size(buffer));
    QString out;
    if (QueryFullProcessImageNameW(process, 0, buffer, &size)) {
        out = QString::fromWCharArray(buffer, static_cast<int>(size));
    }
    CloseHandle(process);
    return QDir::toNativeSeparators(out);
}

QString normalized_path(const QString& path) {
    return QDir::cleanPath(QDir::toNativeSeparators(path)).toLower();
}

QVector<HWND> find_windows_for_exe(const QString& exe) {
    struct Context {
        QString wanted;
        QVector<HWND>* results = nullptr;
    };
    QVector<HWND> out;
    Context context{normalized_path(exe), &out};
    if (context.wanted.isEmpty()) return out;
    EnumWindows(
        [](HWND hwnd, LPARAM lparam) -> BOOL {
            auto* ctx = reinterpret_cast<Context*>(lparam);
            if (!IsWindowVisible(hwnd)) return TRUE;
            if ((GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) return TRUE;
            if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
            if (GetWindowTextLengthW(hwnd) <= 0) return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            const auto current = process_exe(pid);
            if (current.isEmpty()) return TRUE;
            if (normalized_path(current) == ctx->wanted) ctx->results->push_back(hwnd);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&context));
    return out;
}

void activate_window(HWND hwnd) {
    if (GetForegroundWindow() == hwnd) {
        ShowWindow(hwnd, SW_MINIMIZE);
        return;
    }
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    const HWND foreground = GetForegroundWindow();
    DWORD foreground_thread = 0;
    if (foreground != nullptr) {
        foreground_thread = GetWindowThreadProcessId(foreground, nullptr);
    }
    const DWORD this_thread = GetCurrentThreadId();
    const bool attached =
        foreground_thread != 0 && foreground_thread != this_thread &&
        AttachThreadInput(this_thread, foreground_thread, TRUE);
    ShowWindow(hwnd, SW_SHOW);
    BringWindowToTop(hwnd);
    if (!SetForegroundWindow(hwnd)) {
        qWarning() << "[tile] SetForegroundWindow failed; window raised only";
    }
    if (attached) AttachThreadInput(this_thread, foreground_thread, FALSE);
}

bool shell_open(const QString& target, const QString& args = {}) {
    const HINSTANCE result = ShellExecuteW(
        nullptr, L"open", reinterpret_cast<LPCWSTR>(target.utf16()),
        args.isEmpty() ? nullptr : reinterpret_cast<LPCWSTR>(args.utf16()), nullptr,
        SW_SHOWNORMAL);
    return reinterpret_cast<std::intptr_t>(result) > 32;
}

bool is_executable_file(const QString& path) {
    static const QSet<QString> kExecutableSuffixes = {
        QStringLiteral("exe"),   QStringLiteral("msi"),  QStringLiteral("bat"),
        QStringLiteral("cmd"),   QStringLiteral("ps1"),  QStringLiteral("vbs"),
        QStringLiteral("js"),    QStringLiteral("lnk"),  QStringLiteral("reg"),
        QStringLiteral("jar"),   QStringLiteral("scr"),  QStringLiteral("com"),
    };
    const auto suffix = QFileInfo(path).suffix().toLower();
    return kExecutableSuffixes.contains(suffix);
}

std::uint8_t perform_app(const fennec::domain::TileAction& action) {
    const auto target = action.target.trimmed();
    if (target.isEmpty()) return fennec::protocol::tile::result::NotFound;
    if (target.startsWith(QStringLiteral("aumid:"), Qt::CaseInsensitive)) {
        const auto aumid = target.mid(6).trimmed();
        if (aumid.isEmpty()) return fennec::protocol::tile::result::NotFound;
        return shell_open(QStringLiteral("shell:AppsFolder\\") + aumid)
                   ? fennec::protocol::tile::result::Ok
                   : fennec::protocol::tile::result::Failed;
    }
    const QFileInfo info(target);
    if (!info.exists()) {
        qWarning().noquote() << "[tile] app target missing:" << target
                             << "abs=" << info.absoluteFilePath();
        return fennec::protocol::tile::result::NotFound;
    }
    if (info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0) {
        const auto windows = find_windows_for_exe(info.absoluteFilePath());
        if (!windows.isEmpty()) {
            HWND foreground = nullptr;
            for (const auto window : windows) {
                if (GetForegroundWindow() == window) {
                    foreground = window;
                    break;
                }
            }
            activate_window(foreground != nullptr ? foreground : windows.first());
            return fennec::protocol::tile::result::Ok;
        }
    }
    return shell_open(info.absoluteFilePath(), action.args)
               ? fennec::protocol::tile::result::Ok
               : fennec::protocol::tile::result::Failed;
}

std::uint8_t perform_path(const fennec::domain::TileAction& action) {
    const auto target = action.target.trimmed();
    if (target.isEmpty()) return fennec::protocol::tile::result::NotFound;
    const QFileInfo info(target);
    if (!info.exists()) return fennec::protocol::tile::result::NotFound;
    if (info.isFile() && is_executable_file(target)) {
        return fennec::protocol::tile::result::Denied;
    }
    return shell_open(info.absoluteFilePath())
               ? fennec::protocol::tile::result::Ok
               : fennec::protocol::tile::result::Failed;
}

std::uint8_t perform_url(const fennec::domain::TileAction& action) {
    const QUrl url(action.target.trimmed());
    if (!url.isValid() || url.host().isEmpty()) return fennec::protocol::tile::result::NotFound;
    const auto scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")) {
        return fennec::protocol::tile::result::Denied;
    }
    return shell_open(url.toString())
               ? fennec::protocol::tile::result::Ok
               : fennec::protocol::tile::result::Failed;
}

}  // namespace

std::uint8_t perform_tile_action(const fennec::domain::TileAction& action) {
    const auto kind = action.kind.trimmed().toLower();
    qInfo().noquote() << "[tile] action kind=" << kind;
    if (kind.isEmpty() || kind == QLatin1String("none")) {
        return fennec::protocol::tile::result::Ok;
    }
    if (kind == QLatin1String("app")) return perform_app(action);
    if (kind == QLatin1String("path")) return perform_path(action);
    if (kind == QLatin1String("url")) return perform_url(action);
    return fennec::protocol::tile::result::NotFound;
}

}  // namespace fennec::platform