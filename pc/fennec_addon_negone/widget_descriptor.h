// Widget type metadata shared by the built-in catalog, the runtime registry and
// (later) user widget packages. UI-free so it can live in the core test target.
#pragma once

#include <QJsonObject>
#include <QSize>
#include <QString>
#include <QVector>

namespace fennec::negone {

enum class WidgetSource {
    Builtin,
    DeclarativePackage,
    NativePackage,
};

struct WidgetDescriptor {
    QString type;                // unique type id persisted in layout.json
    QString package_id;          // empty for built-ins
    WidgetSource source = WidgetSource::Builtin;
    QString title;
    QString description;
    QString category;
    QSize default_size = QSize(1, 1);
    QVector<QSize> allowed_sizes;
    bool show_header = true;
    bool compact = false;        // shortcut/folder custom-painted tiles
    QJsonObject config_schema;   // manifest config fields; empty = no generic dialog
    QJsonObject raw;             // manifest fields preserved for diagnostics

    [[nodiscard]] bool configurable() const { return !config_schema.isEmpty(); }
};

}  // namespace fennec::negone