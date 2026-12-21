#include "folder_items.h"

#include <QSet>

namespace fennec::negone {
namespace {

QString path_key(const QString& path) {
    return path.toCaseFolded();
}

}  // namespace

QJsonArray folder_valid_items(const QJsonObject& config) {
    QJsonArray result;
    QSet<QString> seen;
    for (const QJsonValue& value :
         config.value(QStringLiteral("items")).toArray()) {
        if (!value.isObject()) continue;
        QJsonObject item = value.toObject();
        const QString path =
            item.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty()) continue;
        const QString key = path_key(path);
        if (seen.contains(key)) continue;
        seen.insert(key);
        item.insert(QStringLiteral("path"), path);
        result.append(item);
    }
    return result;
}

QString folder_effective_label(const QJsonObject& config) {
    const QString custom = config.value(QStringLiteral("label")).toString().trimmed();
    if (!custom.isEmpty()) return custom;
    return folder_valid_items(config).isEmpty() ? QStringLiteral("空磁贴组")
                                                : QStringLiteral("磁贴组");
}

QString folder_normalized_label(const QString& text) {
    return text.simplified().left(32);
}

int folder_append_paths(QJsonObject* config, const QStringList& paths) {
    if (config == nullptr || paths.isEmpty()) return 0;
    QJsonArray items = folder_valid_items(*config);
    QSet<QString> seen;
    for (const QJsonValue& value : items) {
        seen.insert(path_key(value.toObject()
                                 .value(QStringLiteral("path"))
                                 .toString()));
    }
    int added = 0;
    for (const QString& raw : paths) {
        const QString path = raw.trimmed();
        if (path.isEmpty()) continue;
        const QString key = path_key(path);
        if (seen.contains(key)) continue;
        seen.insert(key);
        QJsonObject item;
        item.insert(QStringLiteral("path"), path);
        items.append(item);
        ++added;
    }
    if (added > 0) config->insert(QStringLiteral("items"), items);
    return added;
}

int folder_merge_into(QJsonObject* target, const QJsonObject& source) {
    if (target == nullptr) return 0;
    QJsonArray merged = folder_valid_items(*target);
    QSet<QString> seen;
    for (const QJsonValue& value : merged) {
        seen.insert(path_key(value.toObject()
                                 .value(QStringLiteral("path"))
                                 .toString()));
    }
    int added = 0;
    for (const QJsonValue& value : folder_valid_items(source)) {
        const QJsonObject item = value.toObject();
        const QString path = item.value(QStringLiteral("path")).toString();
        const QString key = path_key(path);
        if (seen.contains(key)) continue;
        seen.insert(key);
        merged.append(item);
        ++added;
    }
    const bool target_has_label =
        !target->value(QStringLiteral("label")).toString().trimmed().isEmpty();
    const QString source_label =
        folder_normalized_label(source.value(QStringLiteral("label")).toString());
    if (!target_has_label && !source_label.isEmpty()) {
        target->insert(QStringLiteral("label"), source_label);
    }
    if (added > 0) target->insert(QStringLiteral("items"), merged);
    return added;
}

int folder_remove_indexes(QJsonObject* config, const QVector<int>& indexes) {
    if (config == nullptr || indexes.isEmpty()) return 0;
    const QJsonArray items = folder_valid_items(*config);
    QVector<bool> remove(items.size(), false);
    for (int index : indexes) {
        if (index >= 0 && index < remove.size()) remove[index] = true;
    }
    QJsonArray kept;
    int removed = 0;
    for (int i = 0; i < items.size(); ++i) {
        if (remove.at(i)) {
            ++removed;
        } else {
            kept.append(items.at(i));
        }
    }
    if (removed > 0) config->insert(QStringLiteral("items"), kept);
    return removed;
}

}  // namespace fennec::negone