// Declarative widget package manifest (widget.json). Pure parsing/validation so
// the same rules run in the package importer, the runtime loader and unit tests.
#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#include "widget_descriptor.h"

namespace fennec::negone {

struct WidgetConfigField {
    QString key;
    QString type;
    QString label;
    QJsonValue default_value;
    double minimum = 0.0;
    double maximum = 0.0;
    bool has_range = false;
    QStringList options;
};

struct WidgetDataSource {
    QString id;
    QString type;  // host | http
    QString query;
    QStringList events;
    QString url;
    QString method = QStringLiteral("GET");
    QJsonObject headers;
    int refresh_seconds = 60;
};

struct WidgetManifestWidget {
    QString type;
    QString title;
    QString description;
    QString category;
    QString script;
    QSize default_size = QSize(2, 2);
    QVector<QSize> sizes;
    bool show_header = true;
    QJsonObject config_schema;
    QVector<WidgetConfigField> fields;
    QVector<WidgetDataSource> data;
    QStringList actions;
    QJsonObject raw;
};

struct WidgetPackageManifest {
    int api_version = 0;
    QString id;
    QString name;
    QString version;
    QString kind = QStringLiteral("declarative");
    QString provider;
    QStringList permissions;
    QVector<WidgetManifestWidget> widgets;
    QJsonObject raw;
};

// Parses and validates a widget.json payload. On failure `error` is a UTF-8
// user-facing message. No filesystem access is performed here.
[[nodiscard]] bool parse_widget_package_manifest(const QByteArray& json,
                                                 WidgetPackageManifest* out,
                                                 QString* error = nullptr);

// Parses the `config` object (a `fields` array) used by the generic config
// dialog. Exposed so the dialog and manifest validation share one rule set.
[[nodiscard]] bool parse_widget_config_schema(const QJsonObject& schema,
                                              QVector<WidgetConfigField>* fields,
                                              QString* error = nullptr);

// Converts a validated manifest into registry descriptors. `package_id` is
// copied from the manifest; external types keep their `<id>.` prefix.
[[nodiscard]] QVector<WidgetDescriptor> descriptors_for_manifest(
    const WidgetPackageManifest& manifest);

// Effective config = manifest defaults filled in by fields, then user values.
[[nodiscard]] QJsonObject effective_widget_config(const WidgetManifestWidget& widget,
                                                  const QJsonObject& config);

// Fills defaults for a config field; returns false when the value type is
// incompatible with the field type.
[[nodiscard]] bool normalize_config_value(const WidgetConfigField& field,
                                          const QJsonValue& value, QJsonValue* out);

}  // namespace fennec::negone