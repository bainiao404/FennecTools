#include "todo_content.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QDate>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTime>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

#include "fennec/addon/addon_api.h"
#include "todo_store.h"

namespace fennec::negone {
namespace {

constexpr double kPi = 3.14159265358979323846;

enum class TodoFilter { All, Active, Done };

enum TodoRole {
    TodoIdRole = Qt::UserRole + 40,
    TodoDoneRole,
    TodoStarredRole,
    TodoDueRole,
};

struct TodoPalette {
    QColor text;
    QColor dim;
    QColor accent;
    QColor warn;
    QColor danger;
    QColor hover;
    QColor line;
};

TodoPalette todo_palette(const QWidget* widget) {
    const bool dark = widget != nullptr && widget->window() != nullptr &&
                      widget->window()->property("negoneDark").toBool();
    if (dark) {
        return {QColor(QStringLiteral("#ECEDF0")), QColor(QStringLiteral("#9A9DA6")),
                QColor(QStringLiteral("#3482FF")), QColor(QStringLiteral("#FF9F0A")),
                QColor(QStringLiteral("#FF3B30")), QColor(255, 255, 255, 16),
                QColor(255, 255, 255, 20)};
    }
    return {QColor(QStringLiteral("#17181C")), QColor(QStringLiteral("#8A8D96")),
            QColor(QStringLiteral("#3482FF")), QColor(QStringLiteral("#FF9F0A")),
            QColor(QStringLiteral("#FF3B30")), QColor(QStringLiteral("#F6F7FA")),
            QColor(QStringLiteral("#ECEDF2"))};
}

QString todo_due_label(qint64 due_at_ms, bool done) {
    if (due_at_ms <= 0) return {};
    const QDate due = QDateTime::fromMSecsSinceEpoch(due_at_ms).date();
    const QDate today = QDate::currentDate();
    if (!done && due < today) return QStringLiteral("逾期 %1 天").arg(due.daysTo(today));
    const int days = today.daysTo(due);
    if (days == 0) return QStringLiteral("今天");
    if (days == 1) return QStringLiteral("明天");
    if (days > 1 && days < 7) {
        static const char* const names[] = {"周一", "周二", "周三", "周四",
                                            "周五", "周六", "周日"};
        return QString::fromUtf8(names[due.dayOfWeek() - 1]);
    }
    return due.toString(QStringLiteral("MM-dd"));
}

QColor todo_due_color(qint64 due_at_ms, bool done, const TodoPalette& palette) {
    if (due_at_ms <= 0 || done) return palette.dim;
    const QDate due = QDateTime::fromMSecsSinceEpoch(due_at_ms).date();
    const QDate today = QDate::currentDate();
    if (due < today) return palette.danger;
    if (today.daysTo(due) <= 1) return palette.warn;
    return palette.accent;
}

qint64 todo_end_of_day(const QDate& date) {
    if (!date.isValid()) return 0;
    return QDateTime(date, QTime(23, 59, 59, 999)).toMSecsSinceEpoch();
}

QString todo_accessible_text(const TodoItem& item) {
    QString text = QStringLiteral("%1 %2").arg(
        item.done ? QStringLiteral("[x]") : QStringLiteral("[ ]"), item.text);
    if (item.starred) text += QStringLiteral(" · 重要");
    if (item.due_at_ms > 0) {
        text += QStringLiteral(" · ") + todo_due_label(item.due_at_ms, item.done);
    }
    return text;
}

QPainterPath todo_star_path(const QRectF& rect) {
    QPainterPath path;
    const QPointF center = rect.center();
    const qreal outer = std::min(rect.width(), rect.height()) / 2.0;
    const qreal inner = outer * 0.45;
    for (int i = 0; i < 10; ++i) {
        const qreal angle = -kPi / 2.0 + i * kPi / 5.0;
        const qreal radius = (i % 2 == 0) ? outer : inner;
        const QPointF point(center.x() + std::cos(angle) * radius,
                            center.y() + std::sin(angle) * radius);
        if (i == 0) path.moveTo(point);
        else path.lineTo(point);
    }
    path.closeSubpath();
    return path;
}

QRect todo_check_rect(const QRect& row) {
    return QRect(row.left() + 6, row.center().y() - 8, 16, 16);
}

QRect todo_star_rect(const QRect& row) {
    const QRect check = todo_check_rect(row);
    return QRect(check.right() + 4, row.center().y() - 7, 16, 16);
}

QRect todo_delete_rect(const QRect& row) {
    return QRect(row.right() - 20, row.center().y() - 8, 16, 16);
}

QRect todo_due_rect(const QRect& row, const QString& label, const QFont& font) {
    if (label.isEmpty()) return {};
    QFont due_font = font;
    due_font.setPixelSize(9);
    const int width = QFontMetrics(due_font).horizontalAdvance(label) + 12;
    return QRect(todo_delete_rect(row).left() - 4 - width, row.center().y() - 8, width, 16);
}

class TodoRowDelegate final : public QStyledItemDelegate {
public:
    explicit TodoRowDelegate(TodoStore* store, QObject* parent = nullptr)
        : QStyledItemDelegate(parent), store_(store) {}

    std::function<void(quint64, QPoint)> due_requested;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override {
        return QSize(0, 30);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const TodoPalette palette = todo_palette(option.widget);
        const QRect row = option.rect;
        const bool selected = (option.state & QStyle::State_Selected) != 0;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
        if (selected || hovered) {
            QColor fill = selected ? palette.accent : palette.hover;
            if (selected) fill.setAlpha(28);
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(row.adjusted(1, 1, -1, -1), 6, 6);
        }

        const bool done = index.data(TodoDoneRole).toBool();
        const bool starred = index.data(TodoStarredRole).toBool();
        const qint64 due = index.data(TodoDueRole).toLongLong();
        const QString label = todo_due_label(due, done);
        const QColor due_color = todo_due_color(due, done, palette);

        const QRect check = todo_check_rect(row);
        const QRectF box = QRectF(check).adjusted(0.5, 0.5, -0.5, -0.5);
        painter->setBrush(done ? palette.accent : QBrush(Qt::NoBrush));
        painter->setPen(QPen(done ? palette.accent : palette.dim, 1.2));
        painter->drawRoundedRect(box, 4, 4);
        if (done) {
            painter->setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap,
                                 Qt::RoundJoin));
            const QPointF p1(check.left() + 4, check.center().y());
            const QPointF p2(check.left() + 7, check.bottom() - 4);
            const QPointF p3(check.right() - 3, check.top() + 4);
            painter->drawLine(p1, p2);
            painter->drawLine(p2, p3);
        }

        const QRect star = todo_star_rect(row);
        if (starred || hovered) {
            const QPainterPath path = todo_star_path(QRectF(star).adjusted(1, 1, -1, -1));
            if (starred) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(palette.warn);
                painter->drawPath(path);
            } else {
                painter->setPen(QPen(palette.dim, 1.2));
                painter->setBrush(Qt::NoBrush);
                painter->drawPath(path);
            }
        }

        QRect due_rect;
        if (!label.isEmpty()) {
            due_rect = todo_due_rect(row, label, option.font);
            QColor fill = due_color;
            fill.setAlpha(done ? 18 : 32);
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(due_rect, 7, 7);
            QFont due_font = option.font;
            due_font.setPixelSize(9);
            painter->setFont(due_font);
            painter->setPen(due_color);
            painter->drawText(due_rect, Qt::AlignCenter, label);
        }

        const int text_left = star.right() + 5;
        const int text_right =
            (due_rect.isValid() ? due_rect.left() : todo_delete_rect(row).left()) - 4;
        const QRect text_rect(text_left, row.top() + 2,
                              std::max(0, text_right - text_left), row.height() - 4);
        QFont text_font = option.font;
        text_font.setPixelSize(11);
        text_font.setStrikeOut(done);
        painter->setFont(text_font);
        painter->setPen(done ? palette.dim : palette.text);
        const QString elided = QFontMetrics(text_font).elidedText(
            index.data(Qt::DisplayRole).toString(), Qt::ElideRight, text_rect.width());
        painter->drawText(text_rect, Qt::AlignVCenter | Qt::AlignLeft, elided);

        if (hovered) {
            const QRect remove = todo_delete_rect(row);
            painter->setPen(QPen(palette.dim, 1.4, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(remove.left() + 4, remove.top() + 4,
                              remove.right() - 4, remove.bottom() - 4);
            painter->drawLine(remove.right() - 4, remove.top() + 4,
                              remove.left() + 4, remove.bottom() - 4);
        }
        painter->restore();
    }

    bool editorEvent(QEvent* event, QAbstractItemModel*, const QStyleOptionViewItem& option,
                     const QModelIndex& index) override {
        if (store_ == nullptr) return false;
        const auto type = event->type();
        if (type != QEvent::MouseButtonRelease && type != QEvent::MouseButtonDblClick) {
            return false;
        }
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton) return false;
        const quint64 id = index.data(TodoIdRole).toULongLong();
        if (id == 0) return false;
        const QPoint pos = mouse->position().toPoint();
        const QRect row = option.rect;
        const bool done = index.data(TodoDoneRole).toBool();
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;

        if (todo_check_rect(row).contains(pos)) {
            if (type == QEvent::MouseButtonRelease) store_->setDone(id, !done);
            return true;
        }
        if (todo_star_rect(row).contains(pos)) {
            if (type == QEvent::MouseButtonRelease) {
                store_->setStarred(id, !index.data(TodoStarredRole).toBool());
            }
            return true;
        }
        const QString label = todo_due_label(index.data(TodoDueRole).toLongLong(), done);
        if (!label.isEmpty() && todo_due_rect(row, label, option.font).contains(pos)) {
            if (type == QEvent::MouseButtonRelease && due_requested) {
                due_requested(id, mouse->globalPosition().toPoint());
            }
            return true;
        }
        if (hovered && todo_delete_rect(row).contains(pos)) {
            if (type == QEvent::MouseButtonRelease) store_->remove(id);
            return true;
        }
        return false;
    }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&,
                          const QModelIndex&) const override {
        auto* editor = new QLineEdit(parent);
        editor->setObjectName(QStringLiteral("negoneTodoEditor"));
        editor->setMaxLength(TodoStore::MaxTextLength);
        editor->setFrame(false);
        return editor;
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        auto* line = qobject_cast<QLineEdit*>(editor);
        if (line != nullptr) line->setText(index.data(Qt::DisplayRole).toString());
    }

    void setModelData(QWidget* editor, QAbstractItemModel*, const QModelIndex& index) const override {
        auto* line = qobject_cast<QLineEdit*>(editor);
        if (line == nullptr || store_ == nullptr) return;
        const quint64 id = index.data(TodoIdRole).toULongLong();
        const QString text = line->text().trimmed();
        if (id != 0 && !text.isEmpty()) store_->setText(id, text);
    }

    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option,
                              const QModelIndex&) const override {
        const QRect row = option.rect;
        const int left = todo_star_rect(row).right() + 4;
        editor->setGeometry(QRect(left, row.top() + 2,
                                  std::max(40, row.right() - left - 58), row.height() - 4));
    }

private:
    TodoStore* store_ = nullptr;
};

class TodoListWidget final : public QListWidget {
public:
    TodoListWidget(TodoStore* store, std::function<void()> focus_input, QWidget* parent)
        : QListWidget(parent), store_(store), focus_input_(std::move(focus_input)) {}

protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (store_ != nullptr) {
            QListWidgetItem* item = currentItem();
            const quint64 id = item != nullptr ? item->data(TodoIdRole).toULongLong() : 0;
            if (id != 0 && event->key() == Qt::Key_Space) {
                store_->setDone(id, !item->data(TodoDoneRole).toBool());
                return;
            }
            if (id != 0 && event->key() == Qt::Key_Delete) {
                store_->remove(id);
                return;
            }
            if (id != 0 &&
                (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
                 event->key() == Qt::Key_F2)) {
                editItem(item);
                return;
            }
            if (event->matches(QKeySequence::Undo) && store_->undo()) return;
            if (event->matches(QKeySequence::New)) {
                if (focus_input_) focus_input_();
                return;
            }
        }
        QListWidget::keyPressEvent(event);
    }

private:
    TodoStore* store_ = nullptr;
    std::function<void()> focus_input_;
};

class TodoDueDialog final : public QDialog {
public:
    TodoDueDialog(const QDate& initial, bool allow_clear, QWidget* parent)
        : QDialog(parent) {
        setWindowTitle(QStringLiteral("截止日期"));
        setObjectName(QStringLiteral("negoneTodoDueDialog"));
        resize(330, 300);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 12, 12, 10);
        layout->setSpacing(8);
        calendar_ = new QCalendarWidget(this);
        calendar_->setObjectName(QStringLiteral("negoneTodoDueCalendar"));
        calendar_->setGridVisible(false);
        calendar_->setSelectedDate(initial.isValid() ? initial : QDate::currentDate());
        layout->addWidget(calendar_);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                             this);
        if (allow_clear) {
            clear_button_ = buttons->addButton(QStringLiteral("清除日期"),
                                               QDialogButtonBox::ResetRole);
        }
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        if (clear_button_ != nullptr) {
            connect(clear_button_, &QPushButton::clicked, this, [this]() {
                clear_requested_ = true;
                accept();
            });
        }
        layout->addWidget(buttons);
    }

    QDate selectedDate() const { return calendar_->selectedDate(); }
    bool clearRequested() const { return clear_requested_; }

private:
    QCalendarWidget* calendar_ = nullptr;
    QPushButton* clear_button_ = nullptr;
    bool clear_requested_ = false;
};

class TodoContent final : public QWidget {
public:
    TodoContent(const WidgetEnvironment& environment, QJsonObject config,
                WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent),
          environment_(environment),
          config_(std::move(config)),
          update_(std::move(update)) {
        QString data_dir;
        if (environment_.services != nullptr) {
            const QJsonObject info =
                environment_.services->query(QStringLiteral("host.info"));
            data_dir = info.value(QStringLiteral("dataDir")).toString();
        }
        TodoStore::LogFn logger;
        if (environment_.services != nullptr) {
            auto* services = environment_.services;
            logger = [services](const QString& message) {
                services->log(fennec::addon::LogLevel::Warning, message);
            };
        }
        store_ = TodoStore::instance(data_dir, logger);
        migrate_legacy();
        build_ui();
        connect(store_, &TodoStore::changed, this, &TodoContent::reload,
                Qt::QueuedConnection);
        reload();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == input_ && event->type() == QEvent::KeyPress) {
            auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Escape) {
                input_->clear();
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void migrate_legacy() {
        if (store_ == nullptr) return;
        const bool migrated = config_.value(QStringLiteral("todoStoreMigrated")).toBool();
        const QJsonArray legacy = config_.value(QStringLiteral("items")).toArray();
        if (migrated && (!store_->freshlyCreated() || legacy.isEmpty())) return;
        if (!legacy.isEmpty()) store_->importLegacy(legacy);
        if (!migrated && store_->persistent()) {
            config_.insert(QStringLiteral("todoStoreMigrated"), true);
            if (update_) update_(config_);
        }
    }

    void build_ui() {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(3);

        auto* filters = new QHBoxLayout();
        filters->setContentsMargins(0, 0, 0, 0);
        filters->setSpacing(4);
        filter_group_ = new QButtonGroup(this);
        filter_group_->setExclusive(true);
        auto make_filter = [this, filters](const QString& text, const QString& accessible,
                                           TodoFilter value) {
            auto* button = new QToolButton(this);
            button->setObjectName(QStringLiteral("negoneTodoFilter"));
            button->setAccessibleName(accessible);
            button->setText(text);
            button->setCheckable(true);
            button->setCursor(Qt::PointingHandCursor);
            filters->addWidget(button);
            filter_group_->addButton(button, static_cast<int>(value));
            connect(button, &QToolButton::clicked, this, [this, value]() {
                set_filter(value);
            });
            return button;
        };
        all_button_ = make_filter(QStringLiteral("全部"), QStringLiteral("筛选 全部"),
                                  TodoFilter::All);
        active_button_ = make_filter(QStringLiteral("未完成"),
                                     QStringLiteral("筛选 未完成"),
                                     TodoFilter::Active);
        done_button_ = make_filter(QStringLiteral("已完成"), QStringLiteral("筛选 已完成"),
                                   TodoFilter::Done);
        filters->addStretch(1);
        overflow_button_ = new QToolButton(this);
        overflow_button_->setObjectName(QStringLiteral("negoneTodoOverflow"));
        overflow_button_->setAccessibleName(QStringLiteral("待办更多操作"));
        overflow_button_->setText(QStringLiteral("⋯"));
        overflow_button_->setCursor(Qt::PointingHandCursor);
        connect(overflow_button_, &QToolButton::clicked, this,
                [this]() { show_overflow_menu(); });
        filters->addWidget(overflow_button_);
        root->addLayout(filters);

        list_ = new TodoListWidget(store_, [this]() { focus_input(); }, this);
        list_->setObjectName(QStringLiteral("negoneTodoList"));
        list_->setAccessibleName(QStringLiteral("待办列表"));
        list_->setFrameShape(QFrame::NoFrame);
        list_->setSelectionMode(QAbstractItemView::SingleSelection);
        list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setUniformItemSizes(true);
        list_->setSpacing(0);
        list_->setMouseTracking(true);
        list_->setEditTriggers(QAbstractItemView::DoubleClicked |
                               QAbstractItemView::EditKeyPressed);
        list_->setDragEnabled(true);
        list_->setAcceptDrops(true);
        list_->setDropIndicatorShown(true);
        list_->setDragDropMode(QAbstractItemView::InternalMove);
        list_->setDefaultDropAction(Qt::MoveAction);
        list_->setContextMenuPolicy(Qt::CustomContextMenu);
        delegate_ = new TodoRowDelegate(store_, list_);
        delegate_->due_requested = [this](quint64 id, QPoint global) {
            show_due_menu(id, global);
        };
        list_->setItemDelegate(delegate_);
        root->addWidget(list_, 1);

        auto* input_row = new QHBoxLayout();
        input_row->setContentsMargins(0, 0, 0, 0);
        input_row->setSpacing(4);
        input_ = new QLineEdit(this);
        input_->setObjectName(QStringLiteral("negoneTodoInput"));
        input_->setAccessibleName(QStringLiteral("添加待办"));
        input_->setPlaceholderText(QStringLiteral("添加待办，回车"));
        input_->setMaxLength(TodoStore::MaxTextLength);
        input_->setToolTip(QStringLiteral("回车添加；最多 %1 条、每条 %2 字")
                               .arg(TodoStore::MaxItems)
                               .arg(TodoStore::MaxTextLength));
        input_->installEventFilter(this);
        input_row->addWidget(input_, 1);
        add_button_ = new QToolButton(this);
        add_button_->setObjectName(QStringLiteral("negoneTodoAdd"));
        add_button_->setAccessibleName(QStringLiteral("添加待办"));
        add_button_->setText(QStringLiteral("＋"));
        add_button_->setCursor(Qt::PointingHandCursor);
        add_button_->setFixedWidth(24);
        input_row->addWidget(add_button_);
        root->addLayout(input_row);

        connect(input_, &QLineEdit::returnPressed, this, [this]() { add_from_input(); });
        connect(add_button_, &QToolButton::clicked, this, [this]() { add_from_input(); });
        connect(list_, &QListWidget::customContextMenuRequested, this,
                [this](const QPoint& pos) { show_context_menu(pos); });
        connect(list_->model(), &QAbstractItemModel::rowsMoved, this,
                [this](const QModelIndex&, int, int, const QModelIndex&, int) {
                    if (rebuilding_ || store_ == nullptr) return;
                    QVector<quint64> ids;
                    ids.reserve(list_->count());
                    for (int i = 0; i < list_->count(); ++i) {
                        ids.append(list_->item(i)->data(TodoIdRole).toULongLong());
                    }
                    store_->applyVisibleOrder(ids);
                });
    }

    bool matches(const TodoItem& item) const {
        if (filter_ == TodoFilter::Active) return !item.done;
        if (filter_ == TodoFilter::Done) return item.done;
        return true;
    }

    quint64 selected_id() const {
        const QListWidgetItem* item = list_ != nullptr ? list_->currentItem() : nullptr;
        return item != nullptr ? item->data(TodoIdRole).toULongLong() : 0;
    }

    void set_filter(TodoFilter filter) {
        filter_ = filter;
        if (all_button_ != nullptr) all_button_->setChecked(filter == TodoFilter::All);
        if (active_button_ != nullptr) {
            active_button_->setChecked(filter == TodoFilter::Active);
        }
        if (done_button_ != nullptr) done_button_->setChecked(filter == TodoFilter::Done);
        reload();
    }

    void refresh_counts() {
        if (store_ == nullptr) return;
        const int total = static_cast<int>(store_->items().size());
        const int done = store_->doneCount();
        const int active = total - done;
        if (all_button_ != nullptr) {
            all_button_->setText(QStringLiteral("全部 %1").arg(total));
            all_button_->setToolTip(QStringLiteral("全部 %1 条").arg(total));
        }
        if (active_button_ != nullptr) {
            active_button_->setText(QStringLiteral("未完成 %1").arg(active));
            active_button_->setToolTip(QStringLiteral("未完成 %1 条").arg(active));
        }
        if (done_button_ != nullptr) {
            done_button_->setText(QStringLiteral("已完成 %1").arg(done));
            done_button_->setToolTip(QStringLiteral("已完成 %1 条").arg(done));
        }
    }

    void reload() {
        if (list_ == nullptr || store_ == nullptr) return;
        const quint64 previous = selected_id();
        const int scroll = list_->verticalScrollBar()->value();
        const quint64 to_select = pending_select_ != 0 ? pending_select_ : previous;
        pending_select_ = 0;
        rebuilding_ = true;
        list_->clear();
        int visible = 0;
        for (const auto& todo : store_->items()) {
            if (!matches(todo)) continue;
            auto* item = new QListWidgetItem(list_);
            item->setData(Qt::DisplayRole, todo.text);
            item->setData(TodoIdRole, QVariant::fromValue<qulonglong>(todo.id));
            item->setData(TodoDoneRole, todo.done);
            item->setData(TodoStarredRole, todo.starred);
            item->setData(TodoDueRole, todo.due_at_ms);
            item->setData(Qt::AccessibleTextRole, todo_accessible_text(todo));
            item->setData(Qt::AccessibleDescriptionRole, todo_accessible_text(todo));
            item->setToolTip(todo_accessible_text(todo));
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled |
                           Qt::ItemIsEditable | Qt::ItemIsDragEnabled |
                           Qt::ItemIsDropEnabled);
            item->setSizeHint(QSize(0, 30));
            ++visible;
        }
        rebuilding_ = false;
        refresh_counts();
        if (visible > 0 && to_select != 0) {
            for (int i = 0; i < list_->count(); ++i) {
                auto* item = list_->item(i);
                if (item->data(TodoIdRole).toULongLong() != to_select) continue;
                list_->setCurrentItem(item);
                if (to_select != previous) {
                    list_->scrollToItem(item, QAbstractItemView::PositionAtBottom);
                }
                break;
            }
        }
        list_->verticalScrollBar()->setValue(scroll);
    }

    void add_from_input() {
        if (store_ == nullptr || input_ == nullptr) return;
        QString error;
        const quint64 id = store_->add(input_->text(), &error);
        if (id == 0) {
            if (!error.isEmpty()) {
                if (environment_.toast) environment_.toast(error);
                else QToolTip::showText(input_->mapToGlobal(QPoint(0, input_->height())),
                                        error, input_);
            }
            return;
        }
        input_->clear();
        pending_select_ = id;
        if (filter_ == TodoFilter::Done) set_filter(TodoFilter::Active);
        else reload();
        focus_input();
    }

    void focus_input() {
        if (input_ == nullptr) return;
        input_->setFocus(Qt::ShortcutFocusReason);
        input_->selectAll();
    }

    void show_overflow_menu() {
        if (store_ == nullptr || overflow_button_ == nullptr) return;
        QMenu menu(this);
        const int done = store_->doneCount();
        auto* clear = menu.addAction(QStringLiteral("清除已完成 (%1)").arg(done));
        clear->setEnabled(done > 0);
        connect(clear, &QAction::triggered, this, [this]() { store_->clearDone(); });
        auto* undo = menu.addAction(store_->canUndo()
                                        ? QStringLiteral("撤销：") + store_->undoLabel()
                                        : QStringLiteral("撤销"));
        undo->setEnabled(store_->canUndo());
        connect(undo, &QAction::triggered, this, [this]() { store_->undo(); });
        menu.exec(overflow_button_->mapToGlobal(QPoint(0, overflow_button_->height())));
    }

    void populate_due_menu(QMenu* menu, quint64 id) {
        const TodoItem* item = store_ != nullptr ? store_->find(id) : nullptr;
        if (item == nullptr) return;
        const QDate today = QDate::currentDate();
        auto add_date = [this, menu, id](const QString& text, const QDate& date) {
            auto* action = menu->addAction(text);
            connect(action, &QAction::triggered, this, [this, id, date]() {
                store_->setDue(id, todo_end_of_day(date));
            });
        };
        add_date(QStringLiteral("今天"), today);
        add_date(QStringLiteral("明天"), today.addDays(1));
        int weekend = 7 - today.dayOfWeek();
        if (weekend <= 0) weekend = 7;
        add_date(QStringLiteral("本周末"), today.addDays(weekend));
        auto* custom = menu->addAction(QStringLiteral("自定义…"));
        connect(custom, &QAction::triggered, this, [this, id, item, today]() {
            const QDate initial = item->due_at_ms > 0
                                      ? QDateTime::fromMSecsSinceEpoch(item->due_at_ms).date()
                                      : today;
            TodoDueDialog dialog(initial, item->due_at_ms > 0, this);
            if (dialog.exec() != QDialog::Accepted) return;
            if (dialog.clearRequested()) store_->setDue(id, 0);
            else store_->setDue(id, todo_end_of_day(dialog.selectedDate()));
        });
        if (item->due_at_ms > 0) {
            auto* clear = menu->addAction(QStringLiteral("清除日期"));
            connect(clear, &QAction::triggered, this, [this, id]() { store_->setDue(id, 0); });
        }
    }

    void show_due_menu(quint64 id, const QPoint& global) {
        if (store_ == nullptr) return;
        QMenu menu(this);
        populate_due_menu(&menu, id);
        menu.exec(global);
    }

    void show_context_menu(const QPoint& pos) {
        if (store_ == nullptr || list_ == nullptr) return;
        auto* item = list_->itemAt(pos);
        if (item == nullptr) return;
        list_->setCurrentItem(item);
        const quint64 id = item->data(TodoIdRole).toULongLong();
        const TodoItem* todo = store_->find(id);
        if (todo == nullptr) return;
        QMenu menu(this);
        auto* edit = menu.addAction(QStringLiteral("编辑"));
        connect(edit, &QAction::triggered, this, [this, item]() { list_->editItem(item); });
        auto* star = menu.addAction(todo->starred ? QStringLiteral("取消重要")
                                                   : QStringLiteral("标为重要"));
        connect(star, &QAction::triggered, this, [this, id, starred = todo->starred]() {
            store_->setStarred(id, !starred);
        });
        auto* due = menu.addMenu(QStringLiteral("截止日期"));
        populate_due_menu(due, id);
        menu.addSeparator();
        auto* top = menu.addAction(QStringLiteral("置顶"));
        connect(top, &QAction::triggered, this, [this, id]() { store_->moveToFront(id); });
        auto* remove = menu.addAction(QStringLiteral("删除"));
        connect(remove, &QAction::triggered, this, [this, id]() { store_->remove(id); });
        menu.exec(list_->viewport()->mapToGlobal(pos));
    }

    WidgetEnvironment environment_;
    QJsonObject config_;
    WidgetConfigUpdate update_;
    TodoStore* store_ = nullptr;
    TodoFilter filter_ = TodoFilter::Active;
    QButtonGroup* filter_group_ = nullptr;
    QToolButton* all_button_ = nullptr;
    QToolButton* active_button_ = nullptr;
    QToolButton* done_button_ = nullptr;
    QToolButton* overflow_button_ = nullptr;
    TodoListWidget* list_ = nullptr;
    TodoRowDelegate* delegate_ = nullptr;
    QLineEdit* input_ = nullptr;
    QToolButton* add_button_ = nullptr;
    bool rebuilding_ = false;
    quint64 pending_select_ = 0;
};

}  // namespace

QWidget* create_todo_content(const WidgetEnvironment& environment, QJsonObject config,
                             WidgetConfigUpdate update, QWidget* parent) {
    return new TodoContent(environment, std::move(config), std::move(update), parent);
}

}  // namespace fennec::negone