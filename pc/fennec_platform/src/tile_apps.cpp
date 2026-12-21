#include "fennec/platform/tile_apps.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <cstddef>

namespace fennec::platform {
namespace {

QString start_menu_dir(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &path)) || path == nullptr) return {};
    QString out = QString::fromWCharArray(path);
    CoTaskMemFree(path);
    return out;
}

QString link_target(const QString& lnk, QString* args) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))) ||
        link == nullptr) {
        return {};
    }
    QString target;
    IPersistFile* persist = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&persist))) && persist != nullptr) {
        if (SUCCEEDED(persist->Load(reinterpret_cast<LPCOLESTR>(lnk.utf16()), STGM_READ))) {
            wchar_t path[MAX_PATH * 4]{};
            if (SUCCEEDED(link->GetPath(path, static_cast<int>(std::size(path)), nullptr,
                                        SLGP_RAWPATH)) &&
                path[0] != L'\0') {
                target = QString::fromWCharArray(path);
            }
            wchar_t arguments[1024]{};
            link->GetArguments(arguments, static_cast<int>(std::size(arguments)));
            if (args != nullptr) *args = QString::fromWCharArray(arguments);
        }
        persist->Release();
    }
    link->Release();
    return target;
}

}  // namespace

QVector<TileAppEntry> scan_tile_apps() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_initialized = SUCCEEDED(com);
    QVector<TileAppEntry> out;
    QSet<QString> seen;
    const QStringList roots = {
        QDir(qEnvironmentVariable("APPDATA")).filePath(
            QStringLiteral("Microsoft/Windows/Start Menu/Programs")),
        start_menu_dir(FOLDERID_Programs),
    };
    for (const auto& root : roots) {
        if (root.isEmpty()) continue;
        QDirIterator it(root, {QStringLiteral("*.lnk")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const auto path = it.next();
            QString args;
            const auto target = link_target(path, &args);
            if (target.isEmpty() || !QFileInfo::exists(target)) continue;
            const auto identity = QDir::toNativeSeparators(target);
            const auto key = identity.toLower();
            if (seen.contains(key)) continue;
            seen.insert(key);
            TileAppEntry entry;
            entry.name = QFileInfo(path).completeBaseName();
            entry.identity = identity;
            entry.args = args;
            out.push_back(std::move(entry));
        }
    }
    std::sort(out.begin(), out.end(), [](const TileAppEntry& a, const TileAppEntry& b) {
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    if (com_initialized) CoUninitialize();
    return out;
}

}  // namespace fennec::platform