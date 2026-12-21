#include "widget_package_manager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <utility>

#include "declarative_widget_provider.h"
#include "native_widget_provider.h"
#include "widget_package_importer.h"
#include "widget_registry.h"

namespace fennec::negone {
namespace {

bool permissions_granted_by(const WidgetPackageManifest& manifest,
                            const QStringList& granted) {
    for (const auto& permission : manifest.permissions) {
        if (!granted.contains(permission)) return false;
    }
    return true;
}

}  // namespace

WidgetPackageManager::WidgetPackageManager(WidgetRegistry& registry,
                                           QString widgets_dir, QString data_dir)
    : registry_(registry),
      widgets_dir_(std::move(widgets_dir)),
      data_dir_(std::move(data_dir)),
      state_(QDir(data_dir_).filePath(QStringLiteral("widgets.json"))) {}

bool WidgetPackageManager::initialize(QString* error) {
    QString state_error;
    if (!state_.load(&state_error)) {
        if (error != nullptr) *error = state_error;
        return false;
    }
    QDir().mkpath(widgets_dir_);
    scan();
    if (error != nullptr) error->clear();
    return true;
}

void WidgetPackageManager::reload() {
    scan();
    notify_changed();
}

void WidgetPackageManager::scan() {
    registry_.clear_external();
    loaded_.clear();
    infos_.clear();
    QSet<QString> seen;
    bool state_changed = false;

    const QDir root(widgets_dir_);
    const auto entries = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                            QDir::Name);
    for (const auto& entry : entries) {
        const QString directory = entry.canonicalFilePath();
        if (directory.isEmpty()) continue;
        const QString dir_name = entry.fileName();
        if (dir_name.startsWith(QLatin1Char('.'))) continue;
        seen.insert(dir_name);
        const QString manifest_path =
            QDir(directory).filePath(QStringLiteral("widget.json"));
        if (!QFileInfo::exists(manifest_path)) continue;

        QFile manifest_file(manifest_path);
        if (!manifest_file.open(QIODevice::ReadOnly)) {
            WidgetPackageInfo info;
            info.id = dir_name;
            info.name = dir_name;
            info.directory = directory;
            info.error = QStringLiteral("无法读取 widget.json");
            infos_.push_back(info);
            continue;
        }
        if (manifest_file.size() > 512 * 1024) {
            WidgetPackageInfo info;
            info.id = dir_name;
            info.name = dir_name;
            info.directory = directory;
            info.error = QStringLiteral("widget.json 超过 512KB");
            infos_.push_back(info);
            continue;
        }
        WidgetPackageManifest manifest;
        QString manifest_error;
        if (!parse_widget_package_manifest(manifest_file.readAll(), &manifest,
                                           &manifest_error)) {
            WidgetPackageInfo info;
            info.id = dir_name;
            info.name = dir_name;
            info.directory = directory;
            info.error = manifest_error;
            infos_.push_back(info);
            continue;
        }
        seen.insert(manifest.id);
        if (manifest.id != dir_name) {
            WidgetPackageInfo info;
            info.id = dir_name;
            info.name = manifest.name;
            info.version = manifest.version;
            info.directory = directory;
            info.error = QStringLiteral("目录名必须与 package id 一致");
            infos_.push_back(info);
            continue;
        }

        WidgetPackageState* state = state_.find(manifest.id);
        if (state == nullptr) {
            WidgetPackageState fresh;
            fresh.id = manifest.id;
            fresh.version = manifest.version;
            fresh.kind = manifest.kind;
            state_.upsert(fresh);
            state = state_.find(manifest.id);
            state_changed = true;
        } else if (state->version != manifest.version || state->kind != manifest.kind) {
            state->version = manifest.version;
            state->kind = manifest.kind;
            state_changed = true;
        }

        Loaded loaded;
        loaded.manifest = manifest;
        auto& info = loaded.info;
        info.id = manifest.id;
        info.name = manifest.name;
        info.version = manifest.version;
        info.kind = manifest.kind;
        info.directory = directory;
        info.installed = true;
        info.trusted = state->trusted;
        info.permissions = manifest.permissions;
        info.granted_permissions = state->permissions;
        info.roots = state->roots;
        for (const auto& widget : manifest.widgets) info.types.push_back(widget.type);
        info.needs_approval =
            !state->trusted ||
            !permissions_granted_by(manifest, state->permissions);
        if (state->enabled && !info.needs_approval) {
            QString register_error;
            const bool registered =
                manifest.kind == QStringLiteral("native")
                    ? register_native_package(registry_, manifest, directory, data_dir_,
                                              &register_error)
                    : register_declarative_package(registry_, manifest, directory,
                                                   &register_error, state->roots);
            if (registered) {
                loaded.registered = true;
                info.enabled = true;
            } else {
                info.error = register_error;
            }
        } else if (state->enabled) {
            info.error = QStringLiteral("组件权限已变更，需重新授权");
        }
        loaded_.push_back(std::move(loaded));
        infos_.push_back(loaded_.back().info);
    }

    const auto states = state_.all();
    for (const auto& state : states) {
        if (!seen.contains(state.id)) {
            state_.remove(state.id);
            state_changed = true;
        }
    }
    if (state_changed) {
        QString save_error;
        state_.save(&save_error);
    }
    std::sort(infos_.begin(), infos_.end(),
              [](const WidgetPackageInfo& a, const WidgetPackageInfo& b) {
                  if (a.installed != b.installed) return a.installed;
                  const int by_name =
                      QString::localeAwareCompare(a.name, b.name);
                  return by_name == 0 ? a.id < b.id : by_name < 0;
              });
}

const WidgetPackageInfo* WidgetPackageManager::find(const QString& id) const {
    for (const auto& info : infos_) {
        if (info.id == id) return &info;
    }
    return nullptr;
}

const WidgetPackageManifest* WidgetPackageManager::manifest(const QString& id) const {
    for (const auto& loaded : loaded_) {
        if (loaded.info.id == id) return &loaded.manifest;
    }
    return nullptr;
}

WidgetPackageManager::Loaded* WidgetPackageManager::find_loaded(const QString& id) {
    for (auto& loaded : loaded_) {
        if (loaded.info.id == id) return &loaded;
    }
    return nullptr;
}

bool WidgetPackageManager::permissions_granted(
    const WidgetPackageManifest& manifest, const WidgetPackageState& state) const {
    return permissions_granted_by(manifest, state.permissions);
}

bool WidgetPackageManager::import_folder(const QString& source_dir,
                                         QString* package_id, QString* error) {
    QString installed;
    WidgetPackageManifest manifest;
    if (!import_widget_package_folder(source_dir, widgets_dir_, &installed, &manifest,
                                      error)) {
        return false;
    }
    reload();
    if (package_id != nullptr) *package_id = manifest.id;
    return true;
}

bool WidgetPackageManager::import_zip(const QString& zip_path, QString* package_id,
                                      QString* error) {
    QString installed;
    WidgetPackageManifest manifest;
    if (!import_widget_package_zip(zip_path, widgets_dir_, &installed, &manifest,
                                   error)) {
        return false;
    }
    reload();
    if (package_id != nullptr) *package_id = manifest.id;
    return true;
}

bool WidgetPackageManager::grant_and_enable(const QString& id, QStringList roots,
                                            bool native_trust_confirmed,
                                            QString* error) {
    Loaded* loaded = find_loaded(id);
    if (loaded == nullptr) {
        if (error != nullptr) *error = QStringLiteral("组件包不存在");
        return false;
    }
    if (loaded->manifest.kind == QStringLiteral("native") &&
        !native_trust_confirmed) {
        if (error != nullptr) {
            *error = QStringLiteral("必须确认信任原生组件才能启用");
        }
        return false;
    }
    WidgetPackageState* state = state_.find(id);
    if (state == nullptr) {
        if (error != nullptr) *error = QStringLiteral("组件包状态丢失");
        return false;
    }
    state->trusted = true;
    state->enabled = true;
    state->version = loaded->manifest.version;
    state->kind = loaded->manifest.kind;
    state->permissions = loaded->manifest.permissions;
    state->roots = std::move(roots);
    state_.upsert(*state);
    QString save_error;
    if (!state_.save(&save_error)) {
        if (error != nullptr) *error = save_error;
        return false;
    }
    reload();
    const auto* info = find(id);
    if (info == nullptr || !info->enabled) {
        if (error != nullptr) {
            *error = info != nullptr && !info->error.isEmpty()
                         ? info->error
                         : QStringLiteral("组件包启用失败");
        }
        return false;
    }
    if (error != nullptr) error->clear();
    return true;
}

bool WidgetPackageManager::set_enabled(const QString& id, bool enabled,
                                       QString* error) {
    Loaded* loaded = find_loaded(id);
    if (loaded == nullptr) {
        if (error != nullptr) *error = QStringLiteral("组件包不存在");
        return false;
    }
    WidgetPackageState* state = state_.find(id);
    if (state == nullptr) {
        if (error != nullptr) *error = QStringLiteral("组件包状态丢失");
        return false;
    }
    if (enabled && (!state->trusted || !permissions_granted(loaded->manifest, *state))) {
        if (error != nullptr) *error = QStringLiteral("请先授权组件权限");
        return false;
    }
    state->enabled = enabled;
    state_.upsert(*state);
    QString save_error;
    if (!state_.save(&save_error)) {
        if (error != nullptr) *error = save_error;
        return false;
    }
    reload();
    const auto* info = find(id);
    if (enabled && (info == nullptr || !info->enabled)) {
        if (error != nullptr) {
            *error = info != nullptr && !info->error.isEmpty()
                         ? info->error
                         : QStringLiteral("组件包启用失败");
        }
        return false;
    }
    if (error != nullptr) error->clear();
    return true;
}

bool WidgetPackageManager::remove_package(const QString& id, bool remove_data,
                                          QString* error) {
    QString directory;
    QString kind;
    for (const auto& loaded : loaded_) {
        if (loaded.info.id == id) {
            directory = loaded.info.directory;
            kind = loaded.info.kind;
            break;
        }
    }
    if (directory.isEmpty()) {
        if (const auto* info = find(id); info != nullptr) directory = info->directory;
    }
    if (directory.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("组件包不存在");
        return false;
    }
    registry_.remove_package(id);
    if (!QDir(directory).removeRecursively()) {
        if (error != nullptr) {
            *error = kind == QStringLiteral("native")
                         ? QStringLiteral("原生组件可能已加载，请重启应用后再删除")
                         : QStringLiteral("无法删除组件包目录");
        }
        reload();
        return false;
    }
    state_.remove(id);
    QString save_error;
    if (!state_.save(&save_error)) {
        if (error != nullptr) *error = save_error;
        reload();
        return false;
    }
    if (remove_data) {
        QDir(QDir(data_dir_).filePath(QStringLiteral("widget-data/") + id))
            .removeRecursively();
    }
    reload();
    if (error != nullptr) error->clear();
    return true;
}

void WidgetPackageManager::notify_changed() {
    if (changed_) changed_();
}

}  // namespace fennec::negone