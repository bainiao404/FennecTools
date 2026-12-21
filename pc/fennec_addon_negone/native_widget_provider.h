// Native widget package provider: adapts a fennec_widget_api QPluginLoader provider
// to the internal WidgetProvider seam. The DLL is loaded lazily on the first
// create() and stays loaded for the process lifetime (PreventUnloadHint).
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

#include "widget_package_manifest.h"
#include "widget_provider.h"

class QPluginLoader;

namespace fennec::widget {
class IWidgetProvider;
}

namespace fennec::negone {

class WidgetRegistry;

class NativeWidgetProvider final : public WidgetProvider {
public:
    NativeWidgetProvider(WidgetPackageManifest manifest, QString package_dir,
                         QString data_dir);
    ~NativeWidgetProvider() override;

    [[nodiscard]] QVector<QString> types() const override;
    QWidget* create(const QString& type, const QJsonObject& config,
                    const WidgetEnvironment& environment, WidgetConfigUpdate update,
                    QWidget* parent) override;

private:
    bool ensure_loaded();
    [[nodiscard]] QWidget* error_widget(const QString& text, QWidget* parent) const;

    WidgetPackageManifest manifest_;
    QString package_dir_;
    QString data_dir_;
    std::unique_ptr<QPluginLoader> loader_;
    fennec::widget::IWidgetProvider* plugin_ = nullptr;
    QString load_error_;
};

[[nodiscard]] bool register_native_package(WidgetRegistry& registry,
                                           const WidgetPackageManifest& manifest,
                                           const QString& package_dir,
                                           const QString& data_dir,
                                           QString* error = nullptr);

}  // namespace fennec::negone