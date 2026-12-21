// Runtime registry used by the panel UI: descriptor lookup plus provider-based
// widget creation. Descriptor ownership lives in WidgetDescriptorStore (core).
#pragma once

#include <QHash>
#include <QString>
#include <QVector>

#include <memory>
#include <vector>

#include "widget_context.h"
#include "widget_descriptor_store.h"
#include "widget_provider.h"

class QWidget;

namespace fennec::negone {

class WidgetRegistry {
public:
    WidgetRegistry() = default;
    WidgetRegistry(const WidgetRegistry&) = delete;
    WidgetRegistry& operator=(const WidgetRegistry&) = delete;

    bool register_provider(std::unique_ptr<WidgetProvider> provider,
                           const QVector<WidgetDescriptor>& descriptors,
                           QString* error = nullptr);
    void remove_package(const QString& package_id);
    void clear_external();

    [[nodiscard]] QVector<WidgetDescriptor> all() const { return store_.all(); }
    [[nodiscard]] const WidgetDescriptor* find(const QString& type) const {
        return store_.find(type);
    }
    [[nodiscard]] WidgetDescriptor descriptor_for(const QString& type) const {
        return store_.descriptor_for(type);
    }
    [[nodiscard]] QString title_for(const QString& type) const {
        return store_.title_for(type);
    }
    [[nodiscard]] QVector<QSize> sizes_for(const QString& type) const {
        return store_.sizes_for(type);
    }
    [[nodiscard]] bool supports_size(const QString& type, int w, int h) const {
        return store_.supports_size(type, w, h);
    }

    [[nodiscard]] QWidget* create(const QString& type, const QJsonObject& config,
                                  const WidgetEnvironment& environment,
                                  WidgetConfigUpdate update,
                                  QWidget* parent) const;

private:
    struct Binding {
        std::unique_ptr<WidgetProvider> provider;
        QVector<QString> types;
    };

    WidgetDescriptorStore store_;
    std::vector<Binding> bindings_;
    QHash<QString, WidgetProvider*> by_type_;
};

}  // namespace fennec::negone