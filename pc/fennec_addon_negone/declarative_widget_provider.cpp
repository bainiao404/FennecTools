#include "declarative_widget_provider.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <utility>

#include "declarative_widget_view.h"
#include "widget_registry.h"

namespace fennec::negone {
namespace {

constexpr qint64 kManifestLimit = 512 * 1024;

bool fail(QString* error, const QString& message) {
    if (error != nullptr) *error = message;
    return false;
}

const WidgetManifestWidget* find_definition(const WidgetPackageManifest& manifest,
                                            const QString& type) {
    for (const auto& widget : manifest.widgets) {
        if (widget.type == type) return &widget;
    }
    return nullptr;
}

}  // namespace

DeclarativeWidgetProvider::DeclarativeWidgetProvider(WidgetPackageManifest manifest,
                                                     QString package_dir,
                                                     QStringList granted_roots)
    : manifest_(std::move(manifest)),
      package_dir_(std::move(package_dir)),
      granted_roots_(std::move(granted_roots)) {}

QVector<QString> DeclarativeWidgetProvider::types() const {
    QVector<QString> result;
    result.reserve(manifest_.widgets.size());
    for (const auto& widget : manifest_.widgets) result.push_back(widget.type);
    return result;
}

QWidget* DeclarativeWidgetProvider::create(const QString& type,
                                           const QJsonObject& config,
                                           const WidgetEnvironment& environment,
                                           WidgetConfigUpdate update, QWidget* parent) {
    const WidgetManifestWidget* definition = find_definition(manifest_, type);
    if (definition == nullptr) return nullptr;
    return new DeclarativeWidgetView(*definition, config, environment, package_dir_,
                                     manifest_.id, manifest_.permissions,
                                     granted_roots_, std::move(update), parent);
}

bool register_declarative_package(WidgetRegistry& registry,
                                  WidgetPackageManifest manifest,
                                  const QString& package_dir, QString* error,
                                  const QStringList& granted_roots) {
    if (error != nullptr) error->clear();
    const QFileInfo root_info(package_dir);
    if (!root_info.isDir()) {
        return fail(error, QStringLiteral("组件包目录不存在：") + package_dir);
    }
    const QString canonical = root_info.canonicalFilePath();
    if (canonical.isEmpty()) {
        return fail(error, QStringLiteral("组件包目录不可用：") + package_dir);
    }
    const auto descriptors = descriptors_for_manifest(manifest);
    return registry.register_provider(
        std::make_unique<DeclarativeWidgetProvider>(std::move(manifest), canonical,
                                                     granted_roots),
        descriptors, error);
}

void load_declarative_packages(WidgetRegistry& registry, const QString& widgets_dir,
                               QStringList* loaded, QStringList* errors) {
    if (loaded != nullptr) loaded->clear();
    if (errors != nullptr) errors->clear();
    const QDir root(widgets_dir);
    if (!root.exists()) return;
    const QDir canonical_root(root.canonicalPath());
    if (canonical_root.path().isEmpty()) return;

    const auto entries = canonical_root.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto& entry : entries) {
        const QString package_dir = entry.canonicalFilePath();
        if (package_dir.isEmpty()) continue;
        if (!package_dir.startsWith(
                canonical_root.path() + QLatin1Char('/'), Qt::CaseInsensitive)) {
            continue;
        }
        QFile manifest_file(QDir(package_dir).filePath(QStringLiteral("widget.json")));
        if (!manifest_file.open(QIODevice::ReadOnly)) continue;
        if (manifest_file.size() > kManifestLimit) {
            if (errors != nullptr) {
                errors->push_back(entry.fileName() + QStringLiteral("：widget.json 过大"));
            }
            continue;
        }
        WidgetPackageManifest manifest;
        QString manifest_error;
        if (!parse_widget_package_manifest(manifest_file.readAll(), &manifest,
                                           &manifest_error)) {
            if (errors != nullptr) {
                errors->push_back(entry.fileName() + QStringLiteral("：") + manifest_error);
            }
            continue;
        }
        if (manifest.id != entry.fileName()) {
            if (errors != nullptr) {
                errors->push_back(entry.fileName() +
                                  QStringLiteral("：目录名必须与 package id 一致"));
            }
            continue;
        }
        QString register_error;
        if (!register_declarative_package(registry, std::move(manifest), package_dir,
                                          &register_error)) {
            if (errors != nullptr) {
                errors->push_back(entry.fileName() + QStringLiteral("：") + register_error);
            }
            continue;
        }
        if (loaded != nullptr) loaded->push_back(entry.fileName());
    }
}

}  // namespace fennec::negone