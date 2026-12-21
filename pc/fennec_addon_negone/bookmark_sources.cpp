#include "bookmark_sources.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <optional>
#include <utility>

namespace fennec::negone {
namespace {

struct ChromiumRoot {
    QString group_id;
    QString fallback_name;
    QString exe_name;
    QString root_path;
};

QString normalized_path(const QString& path) {
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical);
}

void add_root(QVector<ChromiumRoot>* roots, const QString& group_id,
              const QString& fallback_name, const QString& exe_name,
              const QString& path) {
    if (roots == nullptr || path.isEmpty()) return;
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir()) return;
    for (const auto& root : *roots) {
        if (normalized_path(root.root_path) == normalized_path(path)) return;
    }
    ChromiumRoot root;
    root.group_id = group_id;
    root.fallback_name = fallback_name;
    root.exe_name = exe_name;
    root.root_path = path;
    roots->push_back(std::move(root));
}

const BrowserEntry* find_browser(const QVector<BrowserEntry>& browsers,
                                 const QString& exe_name) {
    for (const auto& browser : browsers) {
        if (QFileInfo(browser.exe).fileName().compare(exe_name,
                                                      Qt::CaseInsensitive) == 0) {
            return &browser;
        }
    }
    return nullptr;
}

QString firefox_install_hash(const BrowserEntry& browser) {
    const QString key = browser.registry_key;
    if (!key.startsWith(QStringLiteral("Firefox-"), Qt::CaseInsensitive)) return {};
    const QString hash = key.mid(8).trimmed();
    if (hash.size() != 16) return {};
    for (const QChar ch : hash) {
        if (!ch.isDigit() && (ch.toLower() < QLatin1Char('a') ||
                              ch.toLower() > QLatin1Char('f'))) {
            return {};
        }
    }
    return hash.toUpper();
}

QString profile_display_name(const QString& path) {
    QString name = QFileInfo(path).fileName();
    const int dot = name.indexOf(QLatin1Char('.'));
    if (dot >= 0 && dot + 1 < name.size()) name = name.mid(dot + 1);
    return name.isEmpty() ? QFileInfo(path).fileName() : name;
}

void parse_chromium_state(const QString& root_path, QHash<QString, QString>* names,
                          QStringList* order, QString* active) {
    if (names == nullptr || order == nullptr || active == nullptr) return;
    QFile file(QDir(root_path).filePath(QStringLiteral("Local State")));
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) return;
    const QJsonObject profile =
        document.object().value(QStringLiteral("profile")).toObject();
    if (profile.isEmpty()) return;

    const QJsonObject info_cache =
        profile.value(QStringLiteral("info_cache")).toObject();
    for (auto it = info_cache.begin(); it != info_cache.end(); ++it) {
        const QString name = it.value().toObject()
                                 .value(QStringLiteral("name"))
                                 .toString()
                                 .trimmed();
        if (!name.isEmpty()) names->insert(it.key(), name);
    }

    QSet<QString> seen;
    const auto append_order = [order, &seen](const QString& value) {
        if (value.isEmpty() || seen.contains(value)) return;
        seen.insert(value);
        order->push_back(value);
    };
    const QString last_used =
        profile.value(QStringLiteral("last_used")).toString().trimmed();
    if (!last_used.isEmpty()) {
        *active = last_used;
        append_order(last_used);
    }
    for (const auto& value :
         profile.value(QStringLiteral("last_active_profiles")).toArray()) {
        const QString key = value.toString().trimmed();
        if (!key.isEmpty() && active->isEmpty()) *active = key;
        append_order(key);
    }
    for (const auto& value :
         profile.value(QStringLiteral("profiles_order")).toArray()) {
        append_order(value.toString().trimmed());
    }
}

void append_chromium_group(const ChromiumRoot& root,
                           const QVector<BrowserEntry>& browsers,
                           QVector<BookmarkBrowserGroup>* groups) {
    QDir user_data(root.root_path);
    if (!user_data.exists()) return;
    QHash<QString, QString> names;
    QStringList order;
    QString active;
    parse_chromium_state(root.root_path, &names, &order, &active);

    QVector<BookmarkProfileSource> profiles;
    const auto dirs = user_data.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
    for (const auto& dir : dirs) {
        const QString profile_name = dir.fileName();
        if (profile_name.compare(QStringLiteral("Guest Profile"),
                                 Qt::CaseInsensitive) == 0 ||
            profile_name.compare(QStringLiteral("System Profile"),
                                 Qt::CaseInsensitive) == 0) {
            continue;
        }
        const QString bookmarks =
            QDir(dir.absoluteFilePath()).filePath(QStringLiteral("Bookmarks"));
        if (!QFileInfo::exists(bookmarks)) continue;
        BookmarkProfileSource source;
        source.id = root.group_id + QLatin1Char('.') + profile_name;
        source.browser_id = root.group_id;
        source.browser_name = root.fallback_name;
        source.profile_name = names.value(profile_name, profile_name);
        source.path = bookmarks;
        source.kind = BookmarkSourceKind::Chromium;
        source.registered = true;
        source.active = !active.isEmpty()
                            ? profile_name == active
                            : order.isEmpty() ? false : profile_name == order.first();
        profiles.push_back(std::move(source));
    }
    if (profiles.isEmpty()) return;

    const BrowserEntry* browser = find_browser(browsers, root.exe_name);
    BookmarkBrowserGroup group;
    group.id = root.group_id;
    group.name = browser != nullptr && !browser->name.isEmpty()
                     ? browser->name
                     : root.fallback_name;
    group.exe = browser != nullptr ? browser->exe : QString();
    for (auto& source : profiles) {
        source.browser_name = group.name;
        source.browser_exe = group.exe;
        source.icon_exe = group.exe;
    }
    std::stable_sort(
        profiles.begin(), profiles.end(),
        [](const BookmarkProfileSource& a, const BookmarkProfileSource& b) {
            if (a.active != b.active) return a.active;
            return false;
        });
    group.profiles = std::move(profiles);
    groups->push_back(std::move(group));
}

QString profile_path_from_ini(const QString& profile_value, bool relative,
                              const QString& root_path) {
    QString path = profile_value.trimmed();
    if (path.isEmpty()) return {};
    if (relative || !QFileInfo(path).isAbsolute()) {
        path = QDir(root_path).filePath(path);
    }
    return normalized_path(path);
}

void append_firefox_group(const QVector<BrowserEntry>& browsers,
                          QVector<BookmarkBrowserGroup>* groups) {
    const QString app_data = qEnvironmentVariable("APPDATA");
    if (app_data.isEmpty()) return;
    const QString firefox_root =
        QDir(app_data).filePath(QStringLiteral("Mozilla/Firefox"));
    const QString profiles_root =
        QDir(firefox_root).filePath(QStringLiteral("Profiles"));
    if (!QFileInfo::exists(profiles_root)) return;

    QHash<QString, QString> profile_names;
    QSet<QString> registered_profiles;
    QStringList default_profiles;
    QHash<QString, QString> install_defaults;
    QSettings profiles_ini(QDir(firefox_root).filePath(QStringLiteral("profiles.ini")),
                          QSettings::IniFormat);
    for (const auto& group : profiles_ini.childGroups()) {
        if (!group.startsWith(QStringLiteral("Profile"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString path = profile_path_from_ini(
            profiles_ini.value(group + QStringLiteral("/Path")).toString(),
            profiles_ini.value(group + QStringLiteral("/IsRelative"), true).toBool(),
            firefox_root);
        if (path.isEmpty()) continue;
        const QString name =
            profiles_ini.value(group + QStringLiteral("/Name")).toString().trimmed();
        if (!name.isEmpty()) profile_names.insert(path, name);
        registered_profiles.insert(path);
        if (profiles_ini.value(group + QStringLiteral("/Default"), false).toBool() &&
            QFileInfo::exists(QDir(path).filePath(QStringLiteral("places.sqlite")))) {
            default_profiles.push_back(path);
        }
    }

    QSettings installs_ini(QDir(firefox_root).filePath(QStringLiteral("installs.ini")),
                          QSettings::IniFormat);
    for (const auto& group : installs_ini.childGroups()) {
        if (!group.startsWith(QStringLiteral("Install"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString hash = group.mid(7).toUpper();
        const QString path = profile_path_from_ini(
            installs_ini.value(group + QStringLiteral("/Default")).toString(), true,
            firefox_root);
        if (path.isEmpty()) continue;
        install_defaults.insert(hash, path);
    }

    const BrowserEntry* chosen_browser = nullptr;
    QSet<QString> active_profiles;
    for (const auto& browser : browsers) {
        const QString hash = firefox_install_hash(browser);
        if (hash.isEmpty()) continue;
        const QString path = install_defaults.value(hash);
        if (path.isEmpty() ||
            !QFileInfo::exists(QDir(path).filePath(QStringLiteral("places.sqlite")))) {
            continue;
        }
        if (chosen_browser == nullptr) chosen_browser = &browser;
        active_profiles.insert(path);
    }
    for (const auto& path : default_profiles) active_profiles.insert(path);

    QVector<BookmarkProfileSource> sources;
    const QDir profiles_dir(profiles_root);
    const auto dirs = profiles_dir.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
    for (const auto& dir : dirs) {
        const QString places =
            QDir(dir.absoluteFilePath()).filePath(QStringLiteral("places.sqlite"));
        if (!QFileInfo::exists(places)) continue;
        const QString path = normalized_path(dir.absoluteFilePath());
        BookmarkProfileSource source;
        source.id = QStringLiteral("firefox.") + dir.fileName();
        source.browser_id = QStringLiteral("firefox");
        source.browser_name = QStringLiteral("Firefox");
        source.profile_name =
            profile_names.value(path, profile_display_name(path));
        source.path = places;
        source.kind = BookmarkSourceKind::Firefox;
        source.registered = registered_profiles.contains(path);
        source.active = active_profiles.contains(path);
        sources.push_back(std::move(source));
    }
    if (sources.isEmpty()) return;

    if (chosen_browser == nullptr) {
        for (const auto& browser : browsers) {
            if (QFileInfo(browser.exe).fileName().compare(
                    QStringLiteral("firefox.exe"), Qt::CaseInsensitive) == 0 ||
                browser.name.contains(QStringLiteral("Firefox"),
                                       Qt::CaseInsensitive)) {
                chosen_browser = &browser;
                break;
            }
        }
    }
    const QString group_name =
        chosen_browser != nullptr && !chosen_browser->name.isEmpty()
            ? chosen_browser->name
            : QStringLiteral("Firefox");
    const QString group_exe = chosen_browser != nullptr ? chosen_browser->exe
                                                        : QString();
    for (auto& source : sources) {
        source.browser_name = group_name;
        source.browser_exe = group_exe;
        source.icon_exe = group_exe;
    }
    std::stable_sort(
        sources.begin(), sources.end(),
        [](const BookmarkProfileSource& a, const BookmarkProfileSource& b) {
            if (a.active != b.active) return a.active;
            if (a.registered != b.registered) return a.registered;
            return a.profile_name < b.profile_name;
        });
    BookmarkBrowserGroup group;
    group.id = QStringLiteral("firefox");
    group.name = group_name;
    group.exe = group_exe;
    group.profiles = std::move(sources);
    groups->push_back(std::move(group));
}

QString favorites_directory() {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Favorites, 0, nullptr, &path)) &&
        path != nullptr) {
        const QString result = QString::fromWCharArray(path);
        CoTaskMemFree(path);
        return result;
    }
    const QString home = qEnvironmentVariable("USERPROFILE");
    if (!home.isEmpty()) return QDir(home).filePath(QStringLiteral("Favorites"));
    return {};
}

bool has_url_files(const QString& directory, int depth) {
    if (depth > 8) return false;
    QDir dir(directory);
    const auto entries = dir.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks,
        QDir::DirsFirst | QDir::Name);
    for (const auto& info : entries) {
        if (info.isSymLink()) continue;
        if (info.isDir()) {
            if (has_url_files(info.absoluteFilePath(), depth + 1)) return true;
        } else if (info.suffix().compare(QStringLiteral("url"),
                                         Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void append_favorites_group(const QVector<BrowserEntry>& browsers,
                            QVector<BookmarkBrowserGroup>* groups) {
    const QString directory = favorites_directory();
    if (directory.isEmpty() || !has_url_files(directory, 0)) return;
    const BrowserEntry* ie =
        find_browser(browsers, QStringLiteral("iexplore.exe"));
    BookmarkProfileSource source;
    source.id = QStringLiteral("ie.favorites");
    source.browser_id = QStringLiteral("ie");
    source.browser_name = ie != nullptr ? ie->name : QStringLiteral("Windows 收藏夹");
    source.profile_name = QStringLiteral("收藏夹");
    source.path = directory;
    source.kind = BookmarkSourceKind::Favorites;
    source.active = true;
    source.browser_exe = ie != nullptr ? ie->exe : QString();
    source.icon_exe = source.browser_exe;
    BookmarkBrowserGroup group;
    group.id = QStringLiteral("ie");
    group.name = ie != nullptr ? ie->name : QStringLiteral("Internet Explorer");
    group.exe = source.browser_exe;
    group.profiles.push_back(std::move(source));
    groups->push_back(std::move(group));
}

bool copy_file(const QString& source, const QString& destination) {
    if (!QFileInfo::exists(source)) return true;
    QFile::remove(destination);
    return QFile::copy(source, destination);
}

bool load_firefox_snapshot(const QString& path, const QString& cache_dir,
                           BookmarkTree* out, QString* error) {
    QString cache_root = cache_dir;
    if (cache_root.isEmpty()) {
        cache_root = QDir::tempPath() + QStringLiteral("/negone-bookmarks");
    }
    QDir().mkpath(cache_root);
    QTemporaryDir temporary(QDir(cache_root).filePath(QStringLiteral("snapshot-XXXXXX")));
    if (!temporary.isValid()) {
        if (error != nullptr) *error = QStringLiteral("无法创建 Firefox 书签快照目录");
        return false;
    }
    const QString target =
        QDir(temporary.path()).filePath(QStringLiteral("places.sqlite"));
    if (!copy_file(path, target) ||
        !copy_file(path + QStringLiteral("-wal"),
                   target + QStringLiteral("-wal")) ||
        !copy_file(path + QStringLiteral("-shm"),
                   target + QStringLiteral("-shm"))) {
        if (error != nullptr) *error = QStringLiteral("无法复制 Firefox 书签数据库");
        return false;
    }
    return load_firefox_places_file(target, out, error);
}

}  // namespace

BookmarkSourceCatalog discover_bookmark_sources(
    const QVector<BrowserEntry>& browsers) {
    BookmarkSourceCatalog catalog;
    const QString local_app_data = qEnvironmentVariable("LOCALAPPDATA");
    if (!local_app_data.isEmpty()) {
        QVector<ChromiumRoot> roots;
        add_root(&roots, QStringLiteral("chromium.chrome"),
                 QStringLiteral("Google Chrome"), QStringLiteral("chrome.exe"),
                 QDir(local_app_data).filePath(
                     QStringLiteral("Google/Chrome/User Data")));
        add_root(&roots, QStringLiteral("chromium.chrome-beta"),
                 QStringLiteral("Google Chrome Beta"), QStringLiteral("chrome.exe"),
                 QDir(local_app_data).filePath(
                     QStringLiteral("Google/Chrome Beta/User Data")));
        add_root(&roots, QStringLiteral("chromium.edge"),
                 QStringLiteral("Microsoft Edge"), QStringLiteral("msedge.exe"),
                 QDir(local_app_data).filePath(
                     QStringLiteral("Microsoft/Edge/User Data")));
        add_root(&roots, QStringLiteral("chromium.brave"),
                 QStringLiteral("Brave"), QStringLiteral("brave.exe"),
                 QDir(local_app_data).filePath(
                     QStringLiteral("BraveSoftware/Brave-Browser/User Data")));
        add_root(&roots, QStringLiteral("chromium.vivaldi"),
                 QStringLiteral("Vivaldi"), QStringLiteral("vivaldi.exe"),
                 QDir(local_app_data).filePath(
                     QStringLiteral("Vivaldi/User Data")));
        add_root(&roots, QStringLiteral("chromium.chromium"),
                 QStringLiteral("Chromium"), QStringLiteral("chrome.exe"),
                 QDir(local_app_data).filePath(
                     QStringLiteral("Chromium/User Data")));
        add_root(&roots, QStringLiteral("chromium.theworld"),
                 QStringLiteral("世界之窗浏览器"), QStringLiteral("TheWorld.exe"),
                 QDir(local_app_data).filePath(QStringLiteral("TheWorld/User Data")));
        for (const auto& browser : browsers) {
            if (QFileInfo(browser.exe).fileName().compare(
                    QStringLiteral("TheWorld.exe"), Qt::CaseInsensitive) != 0) {
                continue;
            }
            const QDir application(QFileInfo(browser.exe).absolutePath());
            add_root(&roots, QStringLiteral("chromium.theworld"),
                     browser.name, QStringLiteral("TheWorld.exe"),
                     application.filePath(QStringLiteral("User Data")));
            add_root(&roots, QStringLiteral("chromium.theworld"),
                     browser.name, QStringLiteral("TheWorld.exe"),
                     application.filePath(QStringLiteral("../User Data")));
        }
        for (const auto& root : roots) {
            append_chromium_group(root, browsers, &catalog.groups);
        }
    }
    append_firefox_group(browsers, &catalog.groups);
    append_favorites_group(browsers, &catalog.groups);
    if (catalog.groups.isEmpty()) {
        catalog.error = QStringLiteral("未找到可读取的浏览器书签");
    }
    return catalog;
}

bool load_bookmark_source(const BookmarkProfileSource& source,
                          const QString& cache_dir, BookmarkTree* out,
                          QString* error) {
    if (out == nullptr) return false;
    if (source.kind == BookmarkSourceKind::Favorites) {
        return parse_favorites_directory(source.path, out, error);
    }
    if (source.kind == BookmarkSourceKind::Firefox) {
        QString direct_error;
        if (load_firefox_places_file(source.path, out, &direct_error)) {
            return true;
        }
        BookmarkTree snapshot;
        QString snapshot_error;
        if (!load_firefox_snapshot(source.path, cache_dir, &snapshot,
                                   &snapshot_error)) {
            if (error != nullptr) {
                *error = snapshot_error.isEmpty() ? direct_error : snapshot_error;
            }
            return false;
        }
        *out = std::move(snapshot);
        return true;
    }

    QByteArray data;
    QString primary_error;
    for (int attempt = 0; attempt < 3; ++attempt) {
        QFile file(source.path);
        if (file.open(QIODevice::ReadOnly)) data = file.readAll();
        if (!data.isEmpty()) break;
        primary_error = file.errorString();
    }
    QString error_text;
    if (!data.isEmpty() && parse_chromium_bookmarks(data, out, &error_text)) {
        return true;
    }
    const QString backup = source.path + QStringLiteral(".bak");
    QFile file(backup);
    if (file.open(QIODevice::ReadOnly) &&
        parse_chromium_bookmarks(file.readAll(), out, &error_text)) {
        return true;
    }
    if (error != nullptr) {
        *error = error_text.isEmpty()
                     ? (primary_error.isEmpty()
                            ? QStringLiteral("无法读取 Bookmarks")
                            : primary_error)
                     : error_text;
    }
    return false;
}

}  // namespace fennec::negone