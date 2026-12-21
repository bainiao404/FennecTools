// Global todo list shared by every negone "todo" widget. Persisted as todo.json in the
// add-on data directory; the layout.json copy is kept only as a legacy migration source.
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <cstdint>
#include <functional>

class QJsonArray;

namespace fennec::negone {

struct TodoItem {
    quint64 id = 0;
    QString text;
    bool done = false;
    bool starred = false;
    qint64 created_at_ms = 0;
    qint64 done_at_ms = 0;
    qint64 due_at_ms = 0;  // end of the selected local day; 0 = no due date
};

class TodoStore final : public QObject {
    Q_OBJECT

public:
    using LogFn = std::function<void(const QString&)>;

    static constexpr int MaxItems = 100;
    static constexpr int MaxTextLength = 200;

    // Process-wide instance used by the widgets. The first call's data_dir wins.
    static TodoStore* instance(const QString& data_dir, LogFn log = {});

    explicit TodoStore(QString data_dir, LogFn log = {}, QObject* parent = nullptr);
    ~TodoStore() override;

    TodoStore(const TodoStore&) = delete;
    TodoStore& operator=(const TodoStore&) = delete;

    [[nodiscard]] const QVector<TodoItem>& items() const { return items_; }
    [[nodiscard]] bool persistent() const { return !data_dir_.isEmpty(); }
    // True when todo.json was absent or unreadable at load time.
    [[nodiscard]] bool freshlyCreated() const { return fresh_; }
    [[nodiscard]] int doneCount() const;
    [[nodiscard]] const TodoItem* find(quint64 id) const;

    quint64 add(QString text, QString* error = nullptr);
    bool setText(quint64 id, QString text);
    bool setDone(quint64 id, bool done);
    bool setStarred(quint64 id, bool starred);
    bool setDue(quint64 id, qint64 due_at_ms);
    bool remove(quint64 id);
    bool clearDone();
    bool moveToFront(quint64 id);
    // Replaces the visible slots in the global order; hidden items keep relative positions.
    bool applyVisibleOrder(const QVector<quint64>& visible_ids);

    [[nodiscard]] bool canUndo() const { return !undo_items_.isEmpty(); }
    [[nodiscard]] QString undoLabel() const { return undo_label_; }
    bool undo();

    // One-time import of the old per-widget config.items array.
    bool importLegacy(const QJsonArray& legacy);

signals:
    void changed();

private:
    void load();
    bool save();
    void notifyChanged();
    bool validText(QString* text) const;

    QString data_dir_;
    LogFn log_;
    QVector<TodoItem> items_;
    quint64 next_id_ = 1;
    bool fresh_ = false;

    QVector<TodoItem> undo_items_;
    QVector<int> undo_positions_;
    QString undo_label_;
};

}  // namespace fennec::negone