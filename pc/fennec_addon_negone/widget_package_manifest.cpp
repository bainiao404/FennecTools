#include "widget_package_manifest.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <utility>

namespace fennec::negone {
namespace {

bool fail(QString* error, const QString& message) {
    if (error != nullptr) *error = message;
    return false;
}

QString read_string(const QJsonObject& object, const QString& key) {
    return object.value(key).toString();
}

bool valid_package_id(const QString& id) {
    static const QRegularExpression pattern(
        QStringLiteral("^[a-z][a-z0-9]*(?:\\.[a-z0-9][a-z0-9_-]*)+$"));
    return pattern.match(id).hasMatch() && id.size() <= 96;
}

bool valid_type_prefix(const QString& type, const QString& package_id) {
    if (!type.startsWith(package_id + QLatin1Char('.'))) return false;
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9._-]+$"));
    return pattern.match(type).hasMatch() && type.size() <= 160 &&
           !type.contains(QStringLiteral(".."));
}

bool safe_relative_asset(const QString& path, const QStringList& extensions) {
    if (path.isEmpty() || path.size() > 240) return false;
    if (QDir::isAbsolutePath(path)) return false;
    const QString normalized = QDir::fromNativeSeparators(path);
    if (normalized.contains(QStringLiteral("..")) ||
        normalized.startsWith(QLatin1Char('/'))) {
        return false;
    }
    const auto parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return false;
    for (const auto& extension : extensions) {
        if (normalized.endsWith(extension, Qt::CaseInsensitive)) return true;
    }
    return false;
}

bool parse_size(const QJsonValue& value, QSize* out) {
    if (!value.isArray()) return false;
    const auto array = value.toArray();
    if (array.size() != 2) return false;
    const auto w = array.at(0);
    const auto h = array.at(1);
    if (!w.isDouble() || !h.isDouble()) return false;
    const int width = w.toInt();
    const int height = h.toInt();
    if (width < 1 || height < 1 || width > 4 || height > 4) return false;
    if (static_cast<double>(width) != w.toDouble() ||
        static_cast<double>(height) != h.toDouble()) {
        return false;
    }
    *out = QSize(width, height);
    return true;
}

bool parse_config_fields(const QJsonObject& schema, QVector<WidgetConfigField>* fields,
                         QString* error) {
    const auto array = schema.value(QStringLiteral("fields")).toArray();
    if (schema.contains(QStringLiteral("fields")) && !array.isEmpty() &&
        !schema.value(QStringLiteral("fields")).isArray()) {
        return fail(error, QStringLiteral("config.fields 必须是数组"));
    }
    if (array.isEmpty() && schema.contains(QStringLiteral("fields"))) {
        const auto raw = schema.value(QStringLiteral("fields"));
        if (!raw.isArray()) return fail(error, QStringLiteral("config.fields 必须是数组"));
    }
    QSet<QString> keys;
    static const QSet<QString> supported = {
        QStringLiteral("text"), QStringLiteral("textarea"), QStringLiteral("number"),
        QStringLiteral("bool"), QStringLiteral("select"), QStringLiteral("file"),
        QStringLiteral("folder")};
    for (const auto& item : array) {
        if (!item.isObject()) {
            return fail(error, QStringLiteral("config.fields 的每一项必须是对象"));
        }
        const auto object = item.toObject();
        WidgetConfigField field;
        field.key = read_string(object, QStringLiteral("key"));
        field.type = read_string(object, QStringLiteral("type"));
        field.label = read_string(object, QStringLiteral("label"));
        static const QRegularExpression key_pattern(
            QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
        if (!key_pattern.match(field.key).hasMatch() || field.key.size() > 64) {
            return fail(error, QStringLiteral("config 字段 key 不合法：") + field.key);
        }
        if (keys.contains(field.key)) {
            return fail(error, QStringLiteral("config 字段重复：") + field.key);
        }
        keys.insert(field.key);
        if (!supported.contains(field.type)) {
            return fail(error, QStringLiteral("config 字段 %1 的类型不受支持：%2")
                                   .arg(field.key, field.type));
        }
        if (field.label.isEmpty()) {
            return fail(error, QStringLiteral("config 字段 %1 缺少 label").arg(field.key));
        }
        field.default_value = object.value(QStringLiteral("default"));
        if (field.type == QStringLiteral("number")) {
            if (!field.default_value.isUndefined() && !field.default_value.isNull() &&
                !field.default_value.isDouble()) {
                return fail(error, QStringLiteral("config 字段 %1 的默认值必须是数字")
                                       .arg(field.key));
            }
            if (object.contains(QStringLiteral("min"))) {
                if (!object.value(QStringLiteral("min")).isDouble()) {
                    return fail(error, QStringLiteral("config 字段 %1 的 min 必须是数字")
                                           .arg(field.key));
                }
                field.minimum = object.value(QStringLiteral("min")).toDouble();
                field.has_range = true;
            }
            if (object.contains(QStringLiteral("max"))) {
                if (!object.value(QStringLiteral("max")).isDouble()) {
                    return fail(error, QStringLiteral("config 字段 %1 的 max 必须是数字")
                                           .arg(field.key));
                }
                field.maximum = object.value(QStringLiteral("max")).toDouble();
                field.has_range = true;
            }
            if (field.has_range && field.minimum > field.maximum) {
                return fail(error, QStringLiteral("config 字段 %1 的范围无效")
                                       .arg(field.key));
            }
        } else if (field.type == QStringLiteral("bool")) {
            if (!field.default_value.isUndefined() && !field.default_value.isNull() &&
                !field.default_value.isBool()) {
                return fail(error, QStringLiteral("config 字段 %1 的默认值必须是布尔值")
                                       .arg(field.key));
            }
        } else {
            if (!field.default_value.isUndefined() && !field.default_value.isNull() &&
                !field.default_value.isString()) {
                return fail(error, QStringLiteral("config 字段 %1 的默认值必须是字符串")
                                       .arg(field.key));
            }
        }
        if (field.type == QStringLiteral("select")) {
            const auto options = object.value(QStringLiteral("options"));
            if (!options.isArray() || options.toArray().isEmpty()) {
                return fail(error, QStringLiteral("config 字段 %1 缺少 options")
                                       .arg(field.key));
            }
            for (const auto& option : options.toArray()) {
                if (option.isString()) {
                    if (option.toString().isEmpty()) {
                        return fail(error, QStringLiteral("config 字段 %1 的选项为空")
                                               .arg(field.key));
                    }
                    field.options.push_back(option.toString());
                } else if (option.isObject()) {
                    const QString value =
                        option.toObject().value(QStringLiteral("value")).toString();
                    if (value.isEmpty()) {
                        return fail(error, QStringLiteral("config 字段 %1 的选项缺少 value")
                                               .arg(field.key));
                    }
                    field.options.push_back(value);
                } else {
                    return fail(error, QStringLiteral("config 字段 %1 的选项格式无效")
                                           .arg(field.key));
                }
            }
            if (!field.default_value.isUndefined() && !field.default_value.isNull() &&
                !field.options.contains(field.default_value.toString())) {
                return fail(error, QStringLiteral("config 字段 %1 的默认值不在选项中")
                                       .arg(field.key));
            }
        }
        fields->push_back(std::move(field));
    }
    return true;
}

bool parse_data_sources(const QJsonArray& array, const QStringList& permissions,
                        const QString& widget_type, QVector<WidgetDataSource>* data,
                        QString* error) {
    QSet<QString> ids;
    for (const auto& item : array) {
        if (!item.isObject()) {
            return fail(error, QStringLiteral("%1 的 data 每项必须是对象").arg(widget_type));
        }
        const auto object = item.toObject();
        WidgetDataSource source;
        source.id = read_string(object, QStringLiteral("id"));
        source.type = read_string(object, QStringLiteral("type"));
        static const QRegularExpression id_pattern(
            QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
        if (!id_pattern.match(source.id).hasMatch() || source.id.size() > 64) {
            return fail(error, QStringLiteral("%1 的 data.id 不合法").arg(widget_type));
        }
        if (ids.contains(source.id)) {
            return fail(error, QStringLiteral("%1 的 data.id 重复：%2")
                                   .arg(widget_type, source.id));
        }
        ids.insert(source.id);
        if (source.type == QStringLiteral("host")) {
            source.query = read_string(object, QStringLiteral("query"));
            static const QRegularExpression query_pattern(
                QStringLiteral("^[A-Za-z0-9_.-]+$"));
            if (!query_pattern.match(source.query).hasMatch()) {
                return fail(error, QStringLiteral("%1 的 host query 不合法").arg(widget_type));
            }
            if (!permissions.contains(QStringLiteral("host.query.") + source.query)) {
                return fail(error, QStringLiteral("%1 缺少权限 host.query.%2")
                                       .arg(widget_type, source.query));
            }
            for (const auto& event : object.value(QStringLiteral("events")).toArray()) {
                const QString name = event.toString();
                if (!query_pattern.match(name).hasMatch()) {
                    return fail(error, QStringLiteral("%1 的事件名不合法").arg(widget_type));
                }
                if (!permissions.contains(QStringLiteral("host.subscribe.") + name)) {
                    return fail(error, QStringLiteral("%1 缺少权限 host.subscribe.%2")
                                           .arg(widget_type, name));
                }
                source.events.push_back(name);
            }
        } else if (source.type == QStringLiteral("http")) {
            source.url = read_string(object, QStringLiteral("url"));
            source.method = object.value(QStringLiteral("method"))
                                .toString(QStringLiteral("GET"))
                                .toUpper();
            if (source.method != QStringLiteral("GET") &&
                source.method != QStringLiteral("POST")) {
                return fail(error, QStringLiteral("%1 的 HTTP method 只支持 GET/POST")
                                       .arg(widget_type));
            }
            if (source.url.isEmpty() || source.url.size() > 2048) {
                return fail(error, QStringLiteral("%1 的 HTTP url 为空或过长")
                                       .arg(widget_type));
            }
            const int scheme_end = source.url.indexOf(QStringLiteral("://"));
            if (scheme_end <= 0) {
                return fail(error, QStringLiteral("%1 的 HTTP url 缺少协议")
                                       .arg(widget_type));
            }
            int authority_end = source.url.size();
            for (int i = scheme_end + 3; i < source.url.size(); ++i) {
                const QChar ch = source.url.at(i);
                if (ch == QLatin1Char('/') || ch == QLatin1Char('?') ||
                    ch == QLatin1Char('#')) {
                    authority_end = i;
                    break;
                }
            }
            if (source.url.mid(scheme_end + 3, authority_end - scheme_end - 3)
                    .contains(QStringLiteral("{{"))) {
                return fail(error, QStringLiteral("%1 的 HTTP 主机部分不能使用配置模板")
                                       .arg(widget_type));
            }
            // Template placeholders are only allowed in path/query; parsing a
            // placeholder-free variant keeps the host validation strict.
            QString probe_url = source.url;
            static const QRegularExpression placeholder(
                QStringLiteral("\\{\\{[^}]+\\}\\}"));
            probe_url.replace(placeholder, QStringLiteral("x"));
            const QUrl parsed(probe_url);
            if (parsed.scheme() != QStringLiteral("https") || parsed.host().isEmpty() ||
                !parsed.userInfo().isEmpty()) {
                return fail(error, QStringLiteral("%1 的 HTTP url 必须是 HTTPS 且不含用户信息")
                                       .arg(widget_type));
            }
            if (!permissions.contains(QStringLiteral("net.https.") + parsed.host())) {
                return fail(error, QStringLiteral("%1 缺少权限 net.https.%2")
                                       .arg(widget_type, parsed.host()));
            }
            source.refresh_seconds =
                object.value(QStringLiteral("refreshSeconds")).toInt(60);
            if (source.refresh_seconds < 30 || source.refresh_seconds > 86400) {
                return fail(error, QStringLiteral("%1 的 refreshSeconds 必须在 30–86400 之间")
                                       .arg(widget_type));
            }
            const auto headers = object.value(QStringLiteral("headers"));
            if (!headers.isUndefined() && !headers.isNull()) {
                if (!headers.isObject()) {
                    return fail(error, QStringLiteral("%1 的 HTTP headers 必须是对象")
                                           .arg(widget_type));
                }
                const auto header_object = headers.toObject();
                for (auto it = header_object.begin(); it != header_object.end(); ++it) {
                    if (!it.value().isString()) {
                        return fail(error, QStringLiteral("%1 的 HTTP header %2 必须是字符串")
                                               .arg(widget_type, it.key()));
                    }
                }
                source.headers = header_object;
            }
        } else {
            return fail(error, QStringLiteral("%1 的 data.type 只支持 host/http")
                                   .arg(widget_type));
        }
        data->push_back(std::move(source));
    }
    return true;
}

}  // namespace

bool parse_widget_config_schema(const QJsonObject& schema,
                                QVector<WidgetConfigField>* fields, QString* error) {
    if (fields == nullptr) return fail(error, QStringLiteral("输出参数为空"));
    fields->clear();
    return parse_config_fields(schema, fields, error);
}

bool parse_widget_package_manifest(const QByteArray& json, WidgetPackageManifest* out,
                                   QString* error) {
    if (out == nullptr) return fail(error, QStringLiteral("输出参数为空"));
    *out = WidgetPackageManifest{};
    QJsonParseError parse_error{};
    const auto document = QJsonDocument::fromJson(json, &parse_error);
    if (parse_error.error != QJsonParseError::NoError) {
        return fail(error, QStringLiteral("widget.json 解析失败（偏移 %1）：%2")
                               .arg(parse_error.offset)
                               .arg(parse_error.errorString()));
    }
    if (!document.isObject()) {
        return fail(error, QStringLiteral("widget.json 根必须是对象"));
    }
    const auto root = document.object();
    WidgetPackageManifest manifest;
    manifest.raw = root;
    manifest.api_version = root.value(QStringLiteral("apiVersion")).toInt();
    if (manifest.api_version != 1) {
        return fail(error, QStringLiteral("不支持的 apiVersion：%1（当前支持 1）")
                               .arg(manifest.api_version));
    }
    manifest.id = read_string(root, QStringLiteral("id"));
    if (!valid_package_id(manifest.id)) {
        return fail(error, QStringLiteral("package id 不合法（需要小写点分标识）：") +
                               manifest.id);
    }
    manifest.name = read_string(root, QStringLiteral("name"));
    manifest.version = read_string(root, QStringLiteral("version"));
    manifest.kind = root.value(QStringLiteral("kind"))
                        .toString(QStringLiteral("declarative"));
    manifest.provider = read_string(root, QStringLiteral("provider"));
    if (manifest.name.isEmpty()) return fail(error, QStringLiteral("缺少 name"));
    if (manifest.version.isEmpty() || manifest.version.size() > 32) {
        return fail(error, QStringLiteral("version 为空或过长"));
    }
    const bool native = manifest.kind == QStringLiteral("native");
    if (manifest.kind != QStringLiteral("declarative") && !native) {
        return fail(error, QStringLiteral("kind 只支持 declarative 或 native"));
    }
    if (native) {
        if (!safe_relative_asset(manifest.provider, {QStringLiteral(".dll")})) {
            return fail(error, QStringLiteral("native 包必须以包内相对 .dll 声明 provider"));
        }
    }

    const auto permissions = root.value(QStringLiteral("permissions"));
    if (!permissions.isUndefined() && !permissions.isNull()) {
        if (!permissions.isArray()) {
            return fail(error, QStringLiteral("permissions 必须是数组"));
        }
        QSet<QString> unique;
        for (const auto& item : permissions.toArray()) {
            const QString permission = item.toString();
            if (permission.isEmpty() || permission.size() > 160) {
                return fail(error, QStringLiteral("permissions 含空值或过长项"));
            }
            if (unique.contains(permission)) {
                return fail(error, QStringLiteral("permissions 重复：") + permission);
            }
            unique.insert(permission);
            manifest.permissions.push_back(permission);
        }
    }

    const auto widgets = root.value(QStringLiteral("widgets"));
    if (!widgets.isArray() || widgets.toArray().isEmpty()) {
        return fail(error, QStringLiteral("widgets 必须是非空数组"));
    }
    if (widgets.toArray().size() > 64) {
        return fail(error, QStringLiteral("widgets 数量超过上限 64"));
    }
    QSet<QString> types;
    for (const auto& item : widgets.toArray()) {
        if (!item.isObject()) {
            return fail(error, QStringLiteral("widgets 的每一项必须是对象"));
        }
        const auto object = item.toObject();
        WidgetManifestWidget widget;
        widget.raw = object;
        widget.type = read_string(object, QStringLiteral("type"));
        widget.title = read_string(object, QStringLiteral("title"));
        widget.description = read_string(object, QStringLiteral("description"));
        widget.category = object.value(QStringLiteral("category"))
                              .toString(QStringLiteral("自定义"));
        widget.script = object.value(QStringLiteral("script")).toString();
        widget.show_header = object.value(QStringLiteral("showHeader")).toBool(true);
        if (!valid_type_prefix(widget.type, manifest.id)) {
            return fail(error, QStringLiteral("组件 type 必须以 %1. 开头且为小写：%2")
                                   .arg(manifest.id, widget.type));
        }
        if (types.contains(widget.type)) {
            return fail(error, QStringLiteral("组件 type 重复：") + widget.type);
        }
        types.insert(widget.type);
        if (widget.title.isEmpty()) {
            return fail(error, QStringLiteral("%1 缺少 title").arg(widget.type));
        }
        if (native) {
            if (!widget.script.isEmpty() &&
                !safe_relative_asset(widget.script,
                                     {QStringLiteral(".js"), QStringLiteral(".dll")})) {
                return fail(error, QStringLiteral("%1 的 script 路径不合法")
                                       .arg(widget.type));
            }
        } else if (!safe_relative_asset(widget.script, {QStringLiteral(".js")})) {
            return fail(error, QStringLiteral("%1 的 script 必须是包内相对 .js 路径")
                                   .arg(widget.type));
        }
        if (!parse_size(object.value(QStringLiteral("defaultSize")), &widget.default_size)) {
            return fail(error, QStringLiteral("%1 的 defaultSize 必须是 [1–4, 1–4]")
                                   .arg(widget.type));
        }
        const auto sizes = object.value(QStringLiteral("sizes"));
        if (!sizes.isUndefined() && !sizes.isNull()) {
            if (!sizes.isArray() || sizes.toArray().isEmpty() ||
                sizes.toArray().size() > 12) {
                return fail(error, QStringLiteral("%1 的 sizes 必须包含 1–12 项")
                                       .arg(widget.type));
            }
            for (const auto& size : sizes.toArray()) {
                QSize parsed;
                if (!parse_size(size, &parsed)) {
                    return fail(error, QStringLiteral("%1 的 sizes 含无效尺寸")
                                           .arg(widget.type));
                }
                if (!widget.sizes.contains(parsed)) widget.sizes.push_back(parsed);
            }
            if (!widget.sizes.contains(widget.default_size)) {
                return fail(error, QStringLiteral("%1 的 defaultSize 必须包含在 sizes 中")
                                       .arg(widget.type));
            }
        } else {
            widget.sizes.push_back(widget.default_size);
        }

        const auto config = object.value(QStringLiteral("config"));
        if (!config.isUndefined() && !config.isNull()) {
            if (!config.isObject()) {
                return fail(error, QStringLiteral("%1 的 config 必须是对象")
                                       .arg(widget.type));
            }
            widget.config_schema = config.toObject();
            QString field_error;
            if (!parse_config_fields(widget.config_schema, &widget.fields, &field_error)) {
                return fail(error, QStringLiteral("%1：%2").arg(widget.type, field_error));
            }
        }

        const auto data = object.value(QStringLiteral("data"));
        if (!data.isUndefined() && !data.isNull()) {
            if (!data.isArray() || data.toArray().size() > 16) {
                return fail(error, QStringLiteral("%1 的 data 必须是最多 16 项的数组")
                                       .arg(widget.type));
            }
            QString data_error;
            if (!parse_data_sources(data.toArray(), manifest.permissions, widget.type,
                                    &widget.data, &data_error)) {
                return fail(error, data_error);
            }
        }

        const auto actions = object.value(QStringLiteral("actions"));
        if (!actions.isUndefined() && !actions.isNull()) {
            if (!actions.isArray() || actions.toArray().size() > 32) {
                return fail(error, QStringLiteral("%1 的 actions 必须是最多 32 项的数组")
                                       .arg(widget.type));
            }
            QSet<QString> action_set;
            for (const auto& action : actions.toArray()) {
                const QString name = action.toString();
                static const QRegularExpression action_pattern(
                    QStringLiteral("^[A-Za-z0-9_.-]+$"));
                if (!action_pattern.match(name).hasMatch()) {
                    return fail(error, QStringLiteral("%1 的 action 名不合法")
                                           .arg(widget.type));
                }
                if (action_set.contains(name)) {
                    return fail(error, QStringLiteral("%1 的 action 重复：%2")
                                           .arg(widget.type, name));
                }
                action_set.insert(name);
                if (!manifest.permissions.contains(QStringLiteral("host.invoke.") + name)) {
                    return fail(error, QStringLiteral("%1 缺少权限 host.invoke.%2")
                                           .arg(widget.type, name));
                }
                widget.actions.push_back(name);
            }
        }
        manifest.widgets.push_back(std::move(widget));
    }
    *out = std::move(manifest);
    if (error != nullptr) error->clear();
    return true;
}

QVector<WidgetDescriptor> descriptors_for_manifest(const WidgetPackageManifest& manifest) {
    QVector<WidgetDescriptor> descriptors;
    descriptors.reserve(manifest.widgets.size());
    for (const auto& widget : manifest.widgets) {
        WidgetDescriptor descriptor;
        descriptor.type = widget.type;
        descriptor.package_id = manifest.id;
        descriptor.source = manifest.kind == QStringLiteral("native")
                                ? WidgetSource::NativePackage
                                : WidgetSource::DeclarativePackage;
        descriptor.title = widget.title;
        descriptor.description = widget.description;
        descriptor.category = widget.category;
        descriptor.default_size = widget.default_size;
        descriptor.allowed_sizes = widget.sizes;
        descriptor.show_header = widget.show_header;
        descriptor.config_schema = widget.config_schema;
        descriptor.raw = widget.raw;
        descriptors.push_back(std::move(descriptor));
    }
    return descriptors;
}

bool normalize_config_value(const WidgetConfigField& field, const QJsonValue& value,
                            QJsonValue* out) {
    if (out == nullptr) return false;
    if (field.type == QStringLiteral("number")) {
        if (!value.isDouble()) return false;
        const double number = value.toDouble();
        if (field.has_range && (number < field.minimum || number > field.maximum)) {
            return false;
        }
        *out = number;
        return true;
    }
    if (field.type == QStringLiteral("bool")) {
        if (!value.isBool()) return false;
        *out = value;
        return true;
    }
    if (!value.isString()) return false;
    const QString text = value.toString();
    if (field.type == QStringLiteral("select") && !field.options.contains(text)) {
        return false;
    }
    *out = text;
    return true;
}

QJsonObject effective_widget_config(const WidgetManifestWidget& widget,
                                    const QJsonObject& config) {
    QJsonObject result = config;
    for (const auto& field : widget.fields) {
        if (result.contains(field.key) && !result.value(field.key).isNull() &&
            !result.value(field.key).isUndefined()) {
            QJsonValue normalized;
            if (normalize_config_value(field, result.value(field.key), &normalized)) {
                result.insert(field.key, normalized);
                continue;
            }
        }
        QJsonValue normalized;
        if (normalize_config_value(field, field.default_value, &normalized)) {
            result.insert(field.key, normalized);
        }
    }
    return result;
}

}  // namespace fennec::negone