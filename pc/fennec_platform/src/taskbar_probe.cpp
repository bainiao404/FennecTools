#include "fennec/platform/taskbar_probe.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <dwmapi.h>
#include <propkey.h>
#include <propvarutil.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QSet>
#include <QStringList>

#include <cstring>
#include <iterator>

#include "fennec/platform/clipboard_image.h"

namespace fennec::platform {
namespace {

const QSet<QString>& excluded_classes() {
    static const QSet<QString> kExcluded = {
        QStringLiteral("Shell_TrayWnd"),
        QStringLiteral("Shell_SecondaryTrayWnd"),
        QStringLiteral("Progman"),
        QStringLiteral("WorkerW"),
        QStringLiteral("Windows.UI.Core.CoreWindow"),
        QStringLiteral("XamlExplorerHostIslandWindow"),
    };
    return kExcluded;
}

QString window_title(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0) return {};
    QString title(length + 1, Qt::Uninitialized);
    const int copied = GetWindowTextW(hwnd, reinterpret_cast<wchar_t*>(title.data()), length + 1);
    if (copied <= 0) return {};
    title.resize(copied);
    return title;
}

QString window_class(HWND hwnd) {
    wchar_t buffer[256]{};
    const int copied = GetClassNameW(hwnd, buffer, static_cast<int>(std::size(buffer)));
    return QString::fromWCharArray(buffer, copied);
}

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
    return out;
}

QString window_aumid(HWND hwnd) {
    IPropertyStore* store = nullptr;
    if (FAILED(SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&store))) || store == nullptr) {
        return {};
    }
    QString aumid;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &value))) {
        PWSTR text = nullptr;
        if (SUCCEEDED(PropVariantToStringAlloc(value, &text)) && text != nullptr) {
            aumid = QString::fromWCharArray(text);
            CoTaskMemFree(text);
        }
    }
    PropVariantClear(&value);
    store->Release();
    return aumid;
}

bool is_cloaked(HWND hwnd) {
    DWORD cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)))) return false;
    return cloaked != 0;
}

QByteArray hbitmap_to_png(HBITMAP bitmap) {
    if (bitmap == nullptr) return {};
    BITMAP bm{};
    if (GetObjectW(bitmap, sizeof(bm), &bm) == 0 || bm.bmWidth <= 0 || bm.bmHeight <= 0) {
        return {};
    }
    const int width = bm.bmWidth;
    const int height = bm.bmHeight;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    const std::size_t stride = static_cast<std::size_t>(width) * 4;
    const std::size_t pixels = stride * static_cast<std::size_t>(height);
    QByteArray dib(static_cast<int>(40 + pixels), '\0');
    auto* header = reinterpret_cast<BITMAPINFOHEADER*>(dib.data());
    *header = bmi.bmiHeader;

    HDC dc = CreateCompatibleDC(nullptr);
    if (dc == nullptr) return {};
    const int lines = GetDIBits(dc, bitmap, 0, static_cast<UINT>(height),
                                dib.data() + 40, &bmi, DIB_RGB_COLORS);
    DeleteDC(dc);
    if (lines == 0) return {};
    return encodePng(dibToImage(dib));
}

QByteArray normalize_identity(QString identity) {
    identity = identity.trimmed();
    if (identity.isEmpty()) return {};
    if (!identity.startsWith(QStringLiteral("aumid:"), Qt::CaseInsensitive)) {
        identity = QDir::toNativeSeparators(identity);
    }
    return identity.toUtf8();
}

QString parsing_name_for_identity(const QString& identity) {
    if (identity.startsWith(QStringLiteral("aumid:"), Qt::CaseInsensitive)) {
        return QStringLiteral("shell:AppsFolder\\") + identity.mid(6);
    }
    return QDir::toNativeSeparators(identity);
}

QString pinned_directory() {
    const auto appdata = qEnvironmentVariable("APPDATA");
    if (appdata.isEmpty()) return {};
    return QDir(appdata).filePath(
        QStringLiteral("Microsoft/Internet Explorer/Quick Launch/User Pinned/TaskBar"));
}

bool looks_like_aumid(const QString& value) {
    // Real AUMIDs are PackageFamilyName!AppId. Some apps store an install path in
    // PKEY_AppUserModel_ID (e.g. Firefox); those must fall back to the exe path.
    return value.contains(QLatin1Char('!'));
}

}  // namespace

QList<TaskbarWindowInfo> enumerateTaskbarWindows() {
    QList<TaskbarWindowInfo> out;
    EnumWindows(
        [](HWND hwnd, LPARAM lparam) -> BOOL {
            auto* results = reinterpret_cast<QList<TaskbarWindowInfo>*>(lparam);
            if (!IsWindowVisible(hwnd)) return TRUE;
            if ((GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) return TRUE;
            if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
            if (is_cloaked(hwnd)) return TRUE;
            if (excluded_classes().contains(window_class(hwnd))) return TRUE;
            const QString title = window_title(hwnd);
            if (title.isEmpty()) return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            TaskbarWindowInfo info;
            info.hwnd = reinterpret_cast<quintptr>(hwnd);
            info.title = title;
            info.exe_path = process_exe(pid);
            info.aumid = window_aumid(hwnd);
            if (info.aumid.isEmpty() && window_class(hwnd) == QStringLiteral("ApplicationFrameWindow")) {
                if (HWND child = FindWindowExW(hwnd, nullptr, L"Windows.UI.Core.CoreWindow", nullptr)) {
                    DWORD child_pid = 0;
                    GetWindowThreadProcessId(child, &child_pid);
                    info.exe_path = process_exe(child_pid);
                }
            }
            info.identity = looks_like_aumid(info.aumid) ? QStringLiteral("aumid:") + info.aumid
                                                          : info.exe_path;
            results->append(info);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&out));
    return out;
}

QList<TaskbarPinInfo> enumeratePinnedItems() {
    QList<TaskbarPinInfo> out;
    const QString dir_path = pinned_directory();
    if (dir_path.isEmpty()) return out;
    const QDir dir(dir_path);
    const auto entries = dir.entryInfoList({QStringLiteral("*.lnk")}, QDir::Files, QDir::Name);
    for (const auto& entry : entries) {
        TaskbarPinInfo info;
        info.title = entry.completeBaseName();
        info.lnk_path = entry.absoluteFilePath();

        IShellLinkW* link = nullptr;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&link))) ||
            link == nullptr) {
            continue;
        }
        IPersistFile* persist = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&persist))) && persist != nullptr) {
            if (SUCCEEDED(persist->Load(reinterpret_cast<LPCOLESTR>(info.lnk_path.utf16()),
                                        STGM_READ))) {
                PIDLIST_ABSOLUTE pidl = nullptr;
                if (SUCCEEDED(link->GetIDList(&pidl)) && pidl != nullptr) {
                    wchar_t path[MAX_PATH * 4]{};
                    if (SHGetPathFromIDListW(pidl, path)) {
                        info.target_path = QString::fromWCharArray(path);
                    }
                    CoTaskMemFree(pidl);
                }
            }
            persist->Release();
        }
        link->Release();
        if (!info.target_path.isEmpty()) {
            info.identity = info.target_path;
            out.append(info);
        }
    }
    return out;
}

QByteArray shellIconPng(const QString& identity, int size) {
    if (identity.isEmpty() || size <= 0) return {};
    const QString parsing_name = parsing_name_for_identity(identity);
    IShellItemImageFactory* factory = nullptr;
    if (FAILED(SHCreateItemFromParsingName(
            reinterpret_cast<LPCWSTR>(parsing_name.utf16()), nullptr,
            IID_PPV_ARGS(&factory))) ||
        factory == nullptr) {
        return {};
    }
    SIZE requested{size, size};
    HBITMAP bitmap = nullptr;
    const HRESULT hr = factory->GetImage(requested, SIIGBF_ICONONLY, &bitmap);
    factory->Release();
    if (FAILED(hr) || bitmap == nullptr) return {};
    const QByteArray png = hbitmap_to_png(bitmap);
    DeleteObject(bitmap);
    return png;
}

}  // namespace fennec::platform