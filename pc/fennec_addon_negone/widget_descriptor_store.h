// Pure descriptor registry: uniqueness, lookup and unknown-type fallbacks.
// Widget creation stays in the UI-side WidgetRegistry.
#pragma once

#include <QString>
#include <QVector>

#include "widget_descriptor.h"

namespace fennec::negone {

class WidgetDescriptorStore {
public:
    bool add_all(const QVector<WidgetDescriptor>& descriptors,
                 QString* error = nullptr);
    bool add(WidgetDescriptor descriptor, QString* error = nullptr);

    void clear_external();
    void remove_package(const QString& package_id);

    [[nodiscard]] QVector<WidgetDescriptor> all() const;
    [[nodiscard]] const WidgetDescriptor* find(const QString& type) const;
    [[nodiscard]] WidgetDescriptor descriptor_for(const QString& type) const;

    [[nodiscard]] QString title_for(const QString& type) const;
    [[nodiscard]] QVector<QSize> sizes_for(const QString& type) const;
    [[nodiscard]] bool supports_size(const QString& type, int w, int h) const;

    [[nodiscard]] static QVector<QSize> fallback_sizes();

private:
    QVector<WidgetDescriptor> descriptors_;
};

}  // namespace fennec::negone