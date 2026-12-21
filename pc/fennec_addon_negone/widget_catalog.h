// Built-in widget descriptors. The runtime registry seeds itself from this list;
// UI code should query WidgetDescriptorStore/WidgetRegistry instead.
#pragma once

#include <QString>
#include <QVector>

#include "widget_descriptor.h"

namespace fennec::negone {

// Seed data for the built-in widget family. Runtime lookup goes through
// WidgetDescriptorStore / WidgetRegistry.
class WidgetCatalog {
public:
    [[nodiscard]] static QVector<WidgetDescriptor> all();
    [[nodiscard]] static const WidgetDescriptor* find(const QString& type);
    [[nodiscard]] static QString title_for(const QString& type);
    [[nodiscard]] static QVector<QSize> sizes_for(const QString& type);
    [[nodiscard]] static bool supports_size(const QString& type, int w, int h);
};

}  // namespace fennec::negone