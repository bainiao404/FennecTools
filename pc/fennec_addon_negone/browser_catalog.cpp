#include "browser_catalog.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QPair>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QUrl>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <utility>

#include "web_search.h"

namespace fennec::negone {
namespace {

QString registry_string(HKEY key, LPCWSTR value_name) {
    DWORD type = 0;
    DWORD size = 0;
    LSTATUS status = RegQueryValueExW(key, value_name, nullptr, &type, nullptr, &size);
    if (status != ERROR_SUCCESS || size == 0 ||
        (type != REG_SZ && type != REG_EXPAND_SZ)) {
        return {};
    }
    QByteArray data(static_cast<int>(size) + 2, '\0');
    status = RegQueryValueExW(key, value_name, nullptr, &type,
                              reinterpret_cast<LPBYTE>(data.data()), &size);
    if (status != ERROR_SUCCESS) return {};
    QString value =
        QString::fromWCharArray(reinterpret_cast<const wchar_t*>(data.constData()));
    if (type == REG_EXPAND_SZ && !value.isEmpty()) {
        std::wstring expanded(32768, L'\0');
        const DWORD written = ExpandEnvironmentStringsW(
            reinterpret_cast<LPCWSTR>(value.utf16()), expanded.data(),
            static_cast<DWORD>(expanded.size()));
        if (written > 0 && written < expanded.size()) {
            value = QString::fromWCharArray(expanded.data());
        }
    }
    return value.trimmed();
}

QString registry_default_string(HKEY key) { return registry_string(key, nullptr); }

QString registry_subkey_default(HKEY parent, LPCWSTR subkey) {
    HKEY child = nullptr;
    if (RegOpenKeyExW(parent, subkey, 0, KEY_READ, &child) != ERROR_SUCCESS) {
        return {};
    }
    const QString value = registry_default_string(child);
    RegCloseKey(child);
    return value;
}

QString canonical_browser_path(const QString& path) {
    if (path.trimmed().isEmpty()) return {};
    QFileInfo info(path.trimmed());
    const QString absolute = info.canonicalFilePath();
    return QDir::cleanPath(absolute.isEmpty() ? info.absoluteFilePath() : absolute);
}

void append_browser(QVector<BrowserEntry>* out, QSet<QString>* seen,
                    const QString& name, const QString& exe,
                    const QString& registry_key = {}) {
    if (out == nullptr || seen == nullptr) return;
    const QString path = canonical_browser_path(exe);
    if (path.isEmpty()) return;
    QFileInfo info(path);
    if (!info.exists() || !info.isFile() ||
        info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) != 0) {
        return;
    }
    const QString key = path.toLower();
    if (seen->contains(key)) return;
    seen->insert(key);
    BrowserEntry entry;
    entry.name = name.trimmed();
    if (entry.name.isEmpty()) entry.name = info.completeBaseName();
    entry.exe = path;
    entry.registry_key = registry_key;
    out->push_back(std::move(entry));
}

void append_registry_browsers(HKEY root, const QString& relative_path,
                              QVector<BrowserEntry>* out, QSet<QString>* seen) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, reinterpret_cast<LPCWSTR>(relative_path.utf16()), 0,
                      KEY_READ, &key) != ERROR_SUCCESS) {
        return;
    }
    DWORD index = 0;
    for (;;) {
        wchar_t name[512] = {};
        DWORD name_length = 512;
        FILETIME write_time = {};
        const LSTATUS status =
            RegEnumKeyExW(key, index, name, &name_length, nullptr, nullptr, nullptr,
                          &write_time);
        if (status == ERROR_NO_MORE_ITEMS) break;
        if (status != ERROR_SUCCESS) break;
        ++index;

        HKEY child = nullptr;
        if (RegOpenKeyExW(key, name, 0, KEY_READ, &child) != ERROR_SUCCESS) continue;
        const QString registry_key =
            QString::fromWCharArray(name, static_cast<int>(name_length));
        QString display = registry_default_string(child);
        if (display.isEmpty()) display = registry_key;
        const QString command = registry_subkey_default(child, L"shell\\open\\command");
        append_browser(out, seen, display, browser_exe_from_command(command),
                       registry_key);
        RegCloseKey(child);
    }
    RegCloseKey(key);
}

void append_known_browser(QVector<BrowserEntry>* out, QSet<QString>* seen,
                          const QString& name, const QStringList& candidates) {
    for (const auto& candidate : candidates) {
        if (candidate.isEmpty()) continue;
        append_browser(out, seen, name, candidate);
        if (!out->isEmpty()) {
            bool already_present = false;
            for (const auto& entry : *out) {
                if (entry.name == name) {
                    already_present = true;
                    break;
                }
            }
            if (already_present) return;
        }
    }
}

QStringList env_paths(const QString& env_name, const QString& relative) {
    QStringList result;
    const QString root = qEnvironmentVariable(env_name.toUtf8().constData());
    if (!root.isEmpty()) result.push_back(QDir(root).filePath(relative));
    return result;
}

QString app_path_for_exe(const QString& exe_name) {
    struct Root {
        HKEY key;
        const wchar_t* prefix;
    };
    static const Root roots[] = {
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\"},
        {HKEY_LOCAL_MACHINE,
         L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\App Paths\\"},
        {HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\"},
    };
    for (const auto& root : roots) {
        const QString path = QString::fromWCharArray(root.prefix) + exe_name;
        HKEY key = nullptr;
        if (RegOpenKeyExW(root.key, reinterpret_cast<LPCWSTR>(path.utf16()), 0,
                          KEY_READ, &key) != ERROR_SUCCESS) {
            continue;
        }
        QString value = registry_default_string(key);
        RegCloseKey(key);
        value = value.trimmed();
        if (value.startsWith(QLatin1Char('"'))) value.remove(0, 1);
        if (value.endsWith(QLatin1Char('"'))) value.chop(1);
        if (!value.isEmpty()) return value;
    }
    return {};
}

void append_app_path_browsers(QVector<BrowserEntry>* out, QSet<QString>* seen) {
    static const QVector<QPair<QString, QString>> apps = {
        {QStringLiteral("chrome.exe"), QStringLiteral("Google Chrome")},
        {QStringLiteral("msedge.exe"), QStringLiteral("Microsoft Edge")},
        {QStringLiteral("firefox.exe"), QStringLiteral("Mozilla Firefox")},
        {QStringLiteral("iexplore.exe"), QStringLiteral("Internet Explorer")},
        {QStringLiteral("brave.exe"), QStringLiteral("Brave")},
        {QStringLiteral("opera.exe"), QStringLiteral("Opera")},
        {QStringLiteral("vivaldi.exe"), QStringLiteral("Vivaldi")},
        {QStringLiteral("TheWorld.exe"), QStringLiteral("世界之窗浏览器")},
        {QStringLiteral("360chrome.exe"), QStringLiteral("360 浏览器")},
        {QStringLiteral("360ChromeX.exe"), QStringLiteral("360 极速浏览器")},
        {QStringLiteral("360se.exe"), QStringLiteral("360 安全浏览器")},
        {QStringLiteral("QQBrowser.exe"), QStringLiteral("QQ 浏览器")},
        {QStringLiteral("SogouExplorer.exe"), QStringLiteral("搜狗浏览器")},
        {QStringLiteral("2345Explorer.exe"), QStringLiteral("2345 浏览器")},
        {QStringLiteral("maxthon.exe"), QStringLiteral("傲游浏览器")},
    };
    for (const auto& app : apps) {
        append_browser(out, seen, app.second, app_path_for_exe(app.first));
    }
}

}  // namespace

QVector<BrowserEntry> detect_browsers() {
    QVector<BrowserEntry> result;
    QSet<QString> seen;
    append_registry_browsers(HKEY_CURRENT_USER,
                             QStringLiteral("Software\\Clients\\StartMenuInternet"),
                             &result, &seen);
    append_registry_browsers(HKEY_LOCAL_MACHINE,
                             QStringLiteral("SOFTWARE\\Clients\\StartMenuInternet"),
                             &result, &seen);
    append_registry_browsers(
        HKEY_LOCAL_MACHINE,
        QStringLiteral("SOFTWARE\\WOW6432Node\\Clients\\StartMenuInternet"), &result,
        &seen);
    append_app_path_browsers(&result, &seen);

    append_known_browser(
        &result, &seen, QStringLiteral("Google Chrome"),
        env_paths(QStringLiteral("ProgramFiles"),
                  QStringLiteral("Google/Chrome/Application/chrome.exe")) +
            env_paths(QStringLiteral("ProgramFiles(x86)"),
                      QStringLiteral("Google/Chrome/Application/chrome.exe")) +
            env_paths(QStringLiteral("LOCALAPPDATA"),
                      QStringLiteral("Google/Chrome/Application/chrome.exe")));
    append_known_browser(
        &result, &seen, QStringLiteral("Microsoft Edge"),
        env_paths(QStringLiteral("ProgramFiles(x86)"),
                  QStringLiteral("Microsoft/Edge/Application/msedge.exe")) +
            env_paths(QStringLiteral("ProgramFiles"),
                      QStringLiteral("Microsoft/Edge/Application/msedge.exe")));
    append_known_browser(
        &result, &seen, QStringLiteral("Mozilla Firefox"),
        env_paths(QStringLiteral("ProgramFiles"),
                  QStringLiteral("Mozilla Firefox/firefox.exe")) +
            env_paths(QStringLiteral("ProgramFiles(x86)"),
                      QStringLiteral("Mozilla Firefox/firefox.exe")));
    append_known_browser(
        &result, &seen, QStringLiteral("Firefox Nightly"),
        env_paths(QStringLiteral("ProgramFiles"),
                  QStringLiteral("Firefox Nightly/firefox.exe")) +
            env_paths(QStringLiteral("ProgramFiles(x86)"),
                      QStringLiteral("Firefox Nightly/firefox.exe")));
    append_known_browser(
        &result, &seen, QStringLiteral("Internet Explorer"),
        env_paths(QStringLiteral("ProgramFiles"),
                  QStringLiteral("Internet Explorer/iexplore.exe")) +
            env_paths(QStringLiteral("ProgramFiles(x86)"),
                      QStringLiteral("Internet Explorer/iexplore.exe")));
    append_known_browser(
        &result, &seen, QStringLiteral("Brave"),
        env_paths(QStringLiteral("ProgramFiles"),
                  QStringLiteral("BraveSoftware/Brave-Browser/Application/brave.exe")) +
            env_paths(QStringLiteral("LOCALAPPDATA"),
                      QStringLiteral("BraveSoftware/Brave-Browser/Application/brave.exe")));
    append_known_browser(
        &result, &seen, QStringLiteral("Vivaldi"),
        env_paths(QStringLiteral("LOCALAPPDATA"),
                  QStringLiteral("Vivaldi/Application/vivaldi.exe")) +
            env_paths(QStringLiteral("ProgramFiles"),
                      QStringLiteral("Vivaldi/Application/vivaldi.exe")));
    return result;
}

QIcon browser_icon(const QString& exe) {
    if (exe.isEmpty()) return {};
    QFileIconProvider provider;
    return provider.icon(QFileInfo(exe));
}

bool browser_paths_equal(const QString& left, const QString& right) {
    const QString a = canonical_browser_path(left).toLower();
    const QString b = canonical_browser_path(right).toLower();
    return !a.isEmpty() && a == b;
}

OpenExternalResult open_external_url(const QString& url,
                                     const QString& browser_exe) {
    OpenExternalResult result;
    const QUrl parsed(url, QUrl::TolerantMode);
    if (!parsed.isValid() || parsed.host().isEmpty()) {
        result.error = QStringLiteral("链接无效");
        return result;
    }
    const QString scheme = parsed.scheme().toLower();
    if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
        result.error = QStringLiteral("此书签协议暂不支持打开");
        return result;
    }

    const auto open_system = [&parsed]() {
        return QDesktopServices::openUrl(parsed);
    };

    if (!browser_exe.trimmed().isEmpty()) {
        const QFileInfo info(browser_exe.trimmed());
        if (!info.exists() || !info.isFile() ||
            info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) != 0) {
            result.fell_back = true;
            result.warning = QStringLiteral("指定的浏览器不可用，已使用系统默认");
        } else if (QProcess::startDetached(info.absoluteFilePath(),
                                           QStringList{parsed.toString()})) {
            result.ok = true;
            return result;
        } else {
            result.fell_back = true;
            result.warning = QStringLiteral("指定的浏览器启动失败，已使用系统默认");
        }
    }
    if (open_system()) {
        result.ok = true;
        return result;
    }
    result.error = result.warning.isEmpty()
                       ? QStringLiteral("无法打开链接（系统默认浏览器不可用）")
                       : result.warning;
    return result;
}

}  // namespace fennec::negone