#include "widget_registry.h"

#include <QLabel>
#include <QSet>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <utility>

#include "widget_provider.h"

namespace fennec::negone {
namespace {

QWidget* unavailable_widget(const QString& type, QWidget* parent) {
    auto* unknown = new QWidget(parent);
    auto* layout = new QVBoxLayout(unknown);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* title = new QLabel(QStringLiteral("组件暂不可用"), unknown);
    title->setObjectName(QStringLiteral("negoneEmptyHint"));
    auto* detail = new QLabel(type, unknown);
    detail->setObjectName(QStringLiteral("negoneEmptyHint"));
    layout->addWidget(title);
    layout->addWidget(detail);
    layout->addStretch(1);
    return unknown;
}

bool fail(QString* error, const QString& message) {
    if (error != nullptr) *error = message;
    return false;
}

}  // namespace

bool WidgetRegistry::register_provider(std::unique_ptr<WidgetProvider> provider,
                                       const QVector<WidgetDescriptor>& descriptors,
                                       QString* error) {
    if (error != nullptr) error->clear();
    if (provider == nullptr) return fail(error, QStringLiteral("组件 provider 为空"));

    const QVector<QString> provider_types = provider->types();
    QSet<QString> descriptor_types;
    QSet<QString> provider_type_set;
    for (const auto& descriptor : descriptors) descriptor_types.insert(descriptor.type);
    for (const auto& type : provider_types) provider_type_set.insert(type);
    if (descriptor_types != provider_type_set) {
        return fail(error, QStringLiteral("provider 与 descriptor 的 type 集合不一致"));
    }
    for (const auto& type : descriptor_types) {
        if (by_type_.contains(type)) {
            return fail(error, QStringLiteral("组件 type 已被注册：%1").arg(type));
        }
    }
    QString store_error;
    if (!store_.add_all(descriptors, &store_error)) return fail(error, store_error);

    auto* raw = provider.get();
    bindings_.push_back(Binding{std::move(provider), provider_types});
    for (const auto& type : provider_types) by_type_.insert(type, raw);
    return true;
}

void WidgetRegistry::remove_package(const QString& package_id) {
    if (package_id.isEmpty()) return;
    QSet<QString> removed;
    for (const auto& descriptor : store_.all()) {
        if (descriptor.package_id == package_id) removed.insert(descriptor.type);
    }
    if (removed.isEmpty()) return;
    store_.remove_package(package_id);
    for (auto it = by_type_.begin(); it != by_type_.end();) {
        if (removed.contains(it.key())) {
            it = by_type_.erase(it);
        } else {
            ++it;
        }
    }
    bindings_.erase(
        std::remove_if(bindings_.begin(), bindings_.end(),
                       [&removed](Binding& binding) {
                           binding.types.erase(
                               std::remove_if(binding.types.begin(), binding.types.end(),
                                              [&removed](const QString& type) {
                                                  return removed.contains(type);
                                              }),
                               binding.types.end());
                           return binding.types.isEmpty();
                       }),
        bindings_.end());
}

void WidgetRegistry::clear_external() {
    QSet<QString> removed;
    for (const auto& descriptor : store_.all()) {
        if (descriptor.source != WidgetSource::Builtin) {
            removed.insert(descriptor.type);
        }
    }
    if (removed.isEmpty()) return;
    store_.clear_external();
    for (auto it = by_type_.begin(); it != by_type_.end();) {
        if (removed.contains(it.key())) {
            it = by_type_.erase(it);
        } else {
            ++it;
        }
    }
    bindings_.erase(
        std::remove_if(bindings_.begin(), bindings_.end(),
                       [&removed](Binding& binding) {
                           binding.types.erase(
                               std::remove_if(binding.types.begin(), binding.types.end(),
                                              [&removed](const QString& type) {
                                                  return removed.contains(type);
                                              }),
                               binding.types.end());
                           return binding.types.isEmpty();
                       }),
        bindings_.end());
}

QWidget* WidgetRegistry::create(const QString& type, const QJsonObject& config,
                                const WidgetEnvironment& environment,
                                WidgetConfigUpdate update, QWidget* parent) const {
    WidgetProvider* provider = by_type_.value(type, nullptr);
    if (provider == nullptr) return unavailable_widget(type, parent);
    QWidget* widget = provider->create(type, config, environment, std::move(update),
                                       parent);
    return widget != nullptr ? widget : unavailable_widget(type, parent);
}

}  // namespace fennec::negone