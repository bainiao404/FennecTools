#include "todo_store.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QPair>
#include <QSet>

#include <algorithm>

namespace fennec::negone {
namespace {

QString todo_path(const QString& data_dir) {
    if (data_dir.isEmpty()) return {};
    return QDir(data_dir).filePath(QStringLiteral("todo.json"));
}

qint64 json_integer(const QJsonValue& value) {
    if (value.isString()) {
        bool ok = false;
        const qint64 parsed = value.toString().toLongLong(&ok);
        return ok ? parsed : 0;
    }
    return value.toInteger();
}

TodoItem item_from_json(const QJsonObject& object) {
    TodoItem item;
    item.id = static_cast<quint64>(json_integer(object.value(QStringLiteral("id"))));
    item.text = object.value(QStringLiteral("text")).toString().trimmed();
    item.done = object.value(QStringLiteral("done")).toBool();
    item.starred = object.value(QStringLiteral("starred")).toBool();
    item.created_at_ms = json_integer(object.value(QStringLiteral("createdAtMs")));
    item.done_at_ms = json_integer(object.value(QStringLiteral("doneAtMs")));
    item.due_at_ms = json_integer(object.value(QStringLiteral("dueAtMs")));
    if (item.created_at_ms <= 0) item.created_at_ms = QDateTime::currentMSecsSinceEpoch();
    if (!item.done) item.done_at_ms = 0;
    if (item.due_at_ms < 0) item.due_at_ms = 0;
    return item;
}

QJsonObject item_to_json(const TodoItem& item) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), static_cast<qint64>(item.id));
    object.insert(QStringLiteral("text"), item.text);
    object.insert(QStringLiteral("done"), item.done);
    object.insert(QStringLiteral("starred"), item.starred);
    object.insert(QStringLiteral("createdAtMs"), item.created_at_ms);
    object.insert(QStringLiteral("doneAtMs"), item.done_at_ms);
    object.insert(QStringLiteral("dueAtMs"), item.due_at_ms);
    return object;
}

}  // namespace

TodoStore* TodoStore::instance(const QString& data_dir, LogFn log) {
    static TodoStore* store = nullptr;
    if (store == nullptr) store = new TodoStore(data_dir, std::move(log));
    return store;
}

TodoStore::TodoStore(QString data_dir, LogFn log, QObject* parent)
    : QObject(parent), data_dir_(std::move(data_dir)), log_(std::move(log)) {
    load();
}

TodoStore::~TodoStore() = default;

const TodoItem* TodoStore::find(quint64 id) const {
    for (const auto& item : items_) {
        if (item.id == id) return &item;
    }
    return nullptr;
}

int TodoStore::doneCount() const {
    int count = 0;
    for (const auto& item : items_) {
        if (item.done) ++count;
    }
    return count;
}

bool TodoStore::validText(QString* text) const {
    if (text == nullptr) return false;
    const QString trimmed = text->trimmed();
    if (trimmed.isEmpty() || trimmed.size() > MaxTextLength) return false;
    *text = trimmed;
    return true;
}

quint64 TodoStore::add(QString text, QString* error) {
    if (!validText(&text)) {
        if (error != nullptr) {
            *error = text.trimmed().size() > MaxTextLength
                         ? QStringLiteral("待办文本最多 %1 字").arg(MaxTextLength)
                         : QStringLiteral("待办内容不能为空");
        }
        return 0;
    }
    if (items_.size() >= MaxItems) {
        if (error != nullptr) *error = QStringLiteral("最多保存 %1 条待办").arg(MaxItems);
        return 0;
    }
    TodoItem item;
    item.id = next_id_++;
    item.text = text;
    item.created_at_ms = QDateTime::currentMSecsSinceEpoch();
    items_.append(item);
    save();
    notifyChanged();
    return item.id;
}

bool TodoStore::setText(quint64 id, QString text) {
    if (!validText(&text)) return false;
    for (auto& item : items_) {
        if (item.id != id) continue;
        if (item.text == text) return true;
        item.text = text;
        save();
        notifyChanged();
        return true;
    }
    return false;
}

bool TodoStore::setDone(quint64 id, bool done) {
    for (auto& item : items_) {
        if (item.id != id) continue;
        if (item.done == done) return true;
        item.done = done;
        item.done_at_ms = done ? QDateTime::currentMSecsSinceEpoch() : 0;
        save();
        notifyChanged();
        return true;
    }
    return false;
}

bool TodoStore::setStarred(quint64 id, bool starred) {
    for (auto& item : items_) {
        if (item.id != id) continue;
        if (item.starred == starred) return true;
        item.starred = starred;
        save();
        notifyChanged();
        return true;
    }
    return false;
}

bool TodoStore::setDue(quint64 id, qint64 due_at_ms) {
    for (auto& item : items_) {
        if (item.id != id) continue;
        const qint64 normalized = std::max<qint64>(0, due_at_ms);
        if (item.due_at_ms == normalized) return true;
        item.due_at_ms = normalized;
        save();
        notifyChanged();
        return true;
    }
    return false;
}

bool TodoStore::remove(quint64 id) {
    for (int i = 0; i < items_.size(); ++i) {
        if (items_.at(i).id != id) continue;
        undo_items_ = {items_.at(i)};
        undo_positions_ = {i};
        undo_label_ = QStringLiteral("删除「%1」").arg(items_.at(i).text);
        items_.removeAt(i);
        save();
        notifyChanged();
        return true;
    }
    return false;
}

bool TodoStore::clearDone() {
    QVector<TodoItem> removed;
    QVector<int> positions;
    for (int i = 0; i < items_.size(); ++i) {
        if (items_.at(i).done) {
            removed.append(items_.at(i));
            positions.append(i);
        }
    }
    if (removed.isEmpty()) return false;
    undo_items_ = removed;
    undo_positions_ = positions;
    undo_label_ = QStringLiteral("清除 %1 项已完成").arg(removed.size());
    for (int i = items_.size() - 1; i >= 0; --i) {
        if (items_.at(i).done) items_.removeAt(i);
    }
    save();
    notifyChanged();
    return true;
}

bool TodoStore::moveToFront(quint64 id) {
    for (int i = 0; i < items_.size(); ++i) {
        if (items_.at(i).id != id) continue;
        if (i == 0) return true;
        const TodoItem item = items_.takeAt(i);
        items_.prepend(item);
        save();
        notifyChanged();
        return true;
    }
    return false;
}

bool TodoStore::applyVisibleOrder(const QVector<quint64>& visible_ids) {
    if (visible_ids.isEmpty()) return false;
    QSet<quint64> visible;
    for (const quint64 id : visible_ids) visible.insert(id);
    if (visible.size() != visible_ids.size()) return false;

    int visible_count = 0;
    for (const auto& item : items_) {
        if (visible.contains(item.id)) ++visible_count;
    }
    if (visible_count != visible_ids.size()) return false;

    QVector<TodoItem> reordered;
    reordered.reserve(items_.size());
    int cursor = 0;
    for (const auto& item : items_) {
        if (!visible.contains(item.id)) {
            reordered.append(item);
            continue;
        }
        const TodoItem* source = find(visible_ids.at(cursor++));
        if (source == nullptr) return false;
        reordered.append(*source);
    }
    if (cursor != visible_ids.size()) return false;
    items_ = reordered;
    save();
    notifyChanged();
    return true;
}

bool TodoStore::undo() {
    if (undo_items_.isEmpty()) return false;
    // Positions refer to the list before removal; insert ascending so later indexes stay valid.
    QVector<QPair<int, TodoItem>> restore;
    restore.reserve(undo_items_.size());
    for (int i = 0; i < undo_items_.size(); ++i) {
        const int position = i < undo_positions_.size() ? undo_positions_.at(i) : items_.size();
        restore.append({position, undo_items_.at(i)});
    }
    undo_items_.clear();
    undo_positions_.clear();
    undo_label_.clear();
    std::sort(restore.begin(), restore.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [position, item] : restore) {
        const int clamped = std::clamp(position, 0, static_cast<int>(items_.size()));
        items_.insert(clamped, item);
    }
    save();
    notifyChanged();
    return true;
}

bool TodoStore::importLegacy(const QJsonArray& legacy) {
    bool changed = false;
    for (const auto& value : legacy) {
        if (!value.isObject()) continue;
        auto item = item_from_json(value.toObject());
        if (item.text.isEmpty() || item.text.size() > MaxTextLength) continue;
        bool merged = false;
        for (auto& existing : items_) {
            if (existing.text != item.text) continue;
            if (item.done && !existing.done) {
                existing.done = true;
                existing.done_at_ms = QDateTime::currentMSecsSinceEpoch();
                changed = true;
            }
            if (item.starred && !existing.starred) {
                existing.starred = true;
                changed = true;
            }
            if (item.due_at_ms > 0 && existing.due_at_ms == 0) {
                existing.due_at_ms = item.due_at_ms;
                changed = true;
            }
            merged = true;
            break;
        }
        if (merged) continue;
        if (items_.size() >= MaxItems) break;
        item.id = next_id_++;
        items_.append(item);
        changed = true;
    }
    if (changed) {
        save();
        notifyChanged();
    }
    return true;
}

void TodoStore::load() {
    items_.clear();
    next_id_ = 1;
    fresh_ = true;
    const QString path = todo_path(data_dir_);
    if (path.isEmpty()) {
        fresh_ = true;
        return;
    }
    QFile file(path);
    if (!file.exists()) return;
    if (!file.open(QIODevice::ReadOnly)) {
        if (log_) log_(QStringLiteral("无法读取 todo.json: %1").arg(file.errorString()));
        return;
    }
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        file.close();
        const QString backup = path + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::rename(path, backup);
        if (log_) {
            log_(QStringLiteral("todo.json 解析失败，已备份为 todo.json.bak: %1")
                     .arg(error.errorString()));
        }
        return;
    }
    file.close();
    fresh_ = false;

    const QJsonObject root = document.object();
    next_id_ = static_cast<quint64>(json_integer(root.value(QStringLiteral("nextId"))));
    if (next_id_ == 0) next_id_ = 1;
    quint64 max_id = 0;
    for (const auto& value : root.value(QStringLiteral("items")).toArray()) {
        if (!value.isObject() || items_.size() >= MaxItems) continue;
        auto item = item_from_json(value.toObject());
        if (item.text.isEmpty() || item.text.size() > MaxTextLength) continue;
        if (item.id == 0) item.id = next_id_++;
        max_id = std::max(max_id, item.id);
        items_.append(item);
    }
    if (next_id_ <= max_id) next_id_ = max_id + 1;
}

bool TodoStore::save() {
    const QString path = todo_path(data_dir_);
    if (path.isEmpty()) return true;
    if (!QDir().mkpath(data_dir_)) {
        if (log_) log_(QStringLiteral("无法创建待办数据目录: %1").arg(data_dir_));
        return false;
    }
    QJsonArray array;
    for (const auto& item : items_) array.append(item_to_json(item));
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("nextId"), static_cast<qint64>(next_id_));
    root.insert(QStringLiteral("items"), array);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (log_) log_(QStringLiteral("无法写入 todo.json: %1").arg(file.errorString()));
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (log_) log_(QStringLiteral("提交 todo.json 失败: %1").arg(file.errorString()));
        return false;
    }
    fresh_ = false;
    return true;
}

void TodoStore::notifyChanged() {
    emit changed();
}

}  // namespace fennec::negone