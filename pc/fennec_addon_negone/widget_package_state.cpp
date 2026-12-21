#include "widget_package_state.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

#include <utility>

namespace fennec::negone {
namespace {

QStringList string_array(const QJsonObject& object, const QString& key) {
    QStringList result;
    const auto array = object.value(key).toArray();
    for (const auto& item : array) {
        const QString text = item.toString();
        if (!text.isEmpty() && !result.contains(text)) result.push_back(text);
    }
    return result;
}

}  // namespace

WidgetPackageStateStore::WidgetPackageStateStore(QString path)
    : path_(std::move(path)) {}

bool WidgetPackageStateStore::load(QString* error) {
    packages_.clear();
    raw_ = QJsonObject{};
    QFile file(path_);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    QJsonParseError parse_error{};
    const auto document = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
        if (error != nullptr) *error = QStringLiteral("widgets.json 解析失败");
        return false;
    }
    raw_ = document.object();
    const int version = raw_.value(QStringLiteral("version")).toInt(1);
    if (version > 1) {
        const QString backup = path_ + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(path_, backup);
        if (error != nullptr) {
            *error = QStringLiteral("组件包状态来自更新版本，已备份并使用空状态");
        }
        raw_ = QJsonObject{};
        return true;
    }
    const auto packages = raw_.value(QStringLiteral("packages")).toObject();
    for (auto it = packages.begin(); it != packages.end(); ++it) {
        if (!it.value().isObject()) continue;
        const auto object = it.value().toObject();
        WidgetPackageState state;
        state.id = it.key();
        state.raw = object;
        state.version = object.value(QStringLiteral("version")).toString();
        state.kind = object.value(QStringLiteral("kind")).toString(state.kind);
        state.enabled = object.value(QStringLiteral("enabled")).toBool(false);
        state.trusted = object.value(QStringLiteral("trusted")).toBool(false);
        state.permissions = string_array(object, QStringLiteral("permissions"));
        state.roots = string_array(object, QStringLiteral("roots"));
        packages_.push_back(std::move(state));
    }
    return true;
}

bool WidgetPackageStateStore::save(QString* error) const {
    QJsonObject packages = raw_.value(QStringLiteral("packages")).toObject();
    for (const auto& state : packages_) {
        QJsonObject object = state.raw;
        object[QStringLiteral("version")] = state.version;
        object[QStringLiteral("kind")] = state.kind;
        object[QStringLiteral("enabled")] = state.enabled;
        object[QStringLiteral("trusted")] = state.trusted;
        QJsonArray permissions;
        for (const auto& permission : state.permissions) permissions.append(permission);
        QJsonArray roots;
        for (const auto& root : state.roots) roots.append(root);
        object[QStringLiteral("permissions")] = permissions;
        object[QStringLiteral("roots")] = roots;
        packages[state.id] = object;
    }
    QJsonObject object = raw_;
    object[QStringLiteral("version")] = 1;
    object[QStringLiteral("packages")] = packages;

    QDir().mkpath(QFileInfo(path_).absolutePath());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    return true;
}

const WidgetPackageState* WidgetPackageStateStore::find(const QString& id) const {
    for (const auto& state : packages_) {
        if (state.id == id) return &state;
    }
    return nullptr;
}

WidgetPackageState* WidgetPackageStateStore::find(const QString& id) {
    for (auto& state : packages_) {
        if (state.id == id) return &state;
    }
    return nullptr;
}

void WidgetPackageStateStore::upsert(const WidgetPackageState& state) {
    if (WidgetPackageState* existing = find(state.id)) {
        WidgetPackageState merged = state;
        merged.raw = existing->raw;
        *existing = std::move(merged);
        return;
    }
    packages_.push_back(state);
}

void WidgetPackageStateStore::remove(const QString& id) {
    for (auto it = packages_.begin(); it != packages_.end(); ++it) {
        if (it->id == id) {
            packages_.erase(it);
            break;
        }
    }
    QJsonObject packages = raw_.value(QStringLiteral("packages")).toObject();
    packages.remove(id);
    raw_[QStringLiteral("packages")] = packages;
}

}  // namespace fennec::negone