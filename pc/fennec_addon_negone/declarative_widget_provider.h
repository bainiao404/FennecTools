// Declarative package provider: manifests become descriptors and each widget
// creates a DeclarativeWidgetView. Package loading is intentionally stateless in
// P2; the package manager adds trust/enabled state in P3.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "widget_package_manifest.h"
#include "widget_provider.h"

namespace fennec::negone {

class WidgetRegistry;

class DeclarativeWidgetProvider final : public WidgetProvider {
public:
    DeclarativeWidgetProvider(WidgetPackageManifest manifest, QString package_dir,
                              QStringList granted_roots);
    ~DeclarativeWidgetProvider() override = default;

    [[nodiscard]] QVector<QString> types() const override;
    QWidget* create(const QString& type, const QJsonObject& config,
                    const WidgetEnvironment& environment, WidgetConfigUpdate update,
                    QWidget* parent) override;

private:
    WidgetPackageManifest manifest_;
    QString package_dir_;
    QStringList granted_roots_;
};

[[nodiscard]] bool register_declarative_package(WidgetRegistry& registry,
                                                WidgetPackageManifest manifest,
                                                const QString& package_dir,
                                                QString* error = nullptr,
                                                const QStringList& granted_roots = {});

// Scans `<widgets_dir>/<package-id>/widget.json` and registers every valid
// package. Returns the loaded package ids and per-package errors.
void load_declarative_packages(WidgetRegistry& registry, const QString& widgets_dir,
                               QStringList* loaded, QStringList* errors);

}  // namespace fennec::negone