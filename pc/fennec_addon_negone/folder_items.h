// Pure helpers for the negative-one-screen folder (磁贴组) item list.
// Kept in the add-on core target so the rules are unit-testable without Widgets.
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace fennec::negone {

// Returns only entries with a non-empty path, preserving their labels and
// unknown fields. Duplicate paths are removed (case-insensitive on Windows).
[[nodiscard]] QJsonArray folder_valid_items(const QJsonObject& config);

// Custom label if present, otherwise 磁贴组 / 空磁贴组.
[[nodiscard]] QString folder_effective_label(const QJsonObject& config);

// Trims whitespace/newlines and caps at 32 characters. An empty result means
// "use the default group name".
[[nodiscard]] QString folder_normalized_label(const QString& text);

// Appends unique paths to config["items"]. Returns the number of new entries.
int folder_append_paths(QJsonObject* config, const QStringList& paths);

// Appends source items to target and preserves target's label/unknown keys.
// If target has no custom label, a source custom label is adopted.
// Returns the number of newly added items.
int folder_merge_into(QJsonObject* target, const QJsonObject& source);

// Removes entries at indexes of the valid-item array. Returns removed count.
int folder_remove_indexes(QJsonObject* config, const QVector<int>& indexes);

}  // namespace fennec::negone