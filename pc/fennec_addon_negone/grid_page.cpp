#include "grid_page.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFrame>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QWheelEvent>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <utility>

#include "negone_layout.h"
#include "folder_items.h"
#include "widget_registry.h"
#include "widget_frame.h"

namespace fennec::negone {
namespace {

constexpr const char* kWidgetMime = "application/x-negone-widget-id";
constexpr const char* kWidgetGrabMime = "application/x-negone-widget-grab";
constexpr const char* kFolderItemMime = "application/x-negone-folder-item";

struct FolderItemDrag {
    QString folder_id;
    QString path;
    QString label;
};

bool parse_folder_item_drag(const QMimeData* mime, FolderItemDrag* out) {
    if (mime == nullptr || out == nullptr ||
        !mime->hasFormat(QString::fromLatin1(kFolderItemMime))) {
        return false;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(mime->data(QString::fromLatin1(kFolderItemMime)));
    if (!document.isObject()) return false;
    const QJsonObject object = document.object();
    out->folder_id = object.value(QStringLiteral("folderId")).toString();
    out->path = object.value(QStringLiteral("path")).toString();
    out->label = object.value(QStringLiteral("label")).toString();
    return !out->folder_id.isEmpty() && !out->path.isEmpty();
}

QPoint widget_grab_offset(const QMimeData* mime) {
    if (mime == nullptr) return {};
    const QByteArray raw = mime->data(QString::fromLatin1(kWidgetGrabMime));
    if (raw.isEmpty()) return {};
    const QStringList parts = QString::fromUtf8(raw).split(QChar(','));
    if (parts.size() != 2) return {};
    bool ok_x = false;
    bool ok_y = false;
    const int x = parts.at(0).toInt(&ok_x);
    const int y = parts.at(1).toInt(&ok_y);
    if (!ok_x || !ok_y) return {};
    return QPoint(std::max(0, x), std::max(0, y));
}

QStringList external_paths(const QMimeData* mime) {
    QStringList paths;
    if (mime == nullptr || !mime->hasUrls()) return paths;
    for (const auto& url : mime->urls()) {
        if (url.isLocalFile()) {
            const QString path = url.toLocalFile();
            if (QFileInfo::exists(path)) paths.push_back(path);
        } else if (url.isValid() &&
                   (url.scheme() == QStringLiteral("http") ||
                    url.scheme() == QStringLiteral("https"))) {
            paths.push_back(url.toString());
        }
    }
    return paths;
}

bool is_mergeable_type(const QString& type) {
    return type == QStringLiteral("shortcut") || type == QStringLiteral("folder");
}

QString size_text(int w, int h) {
    return QStringLiteral("%1×%2").arg(w).arg(h);
}

bool parse_size_text(const QString& text, int* w, int* h) {
    if (w == nullptr || h == nullptr) return false;
    QString value = text.trimmed();
    int separator = value.indexOf(QChar(0x00D7));
    if (separator < 0) separator = value.indexOf(QLatin1Char('x'), 0, Qt::CaseInsensitive);
    if (separator <= 0) return false;
    bool w_ok = false;
    bool h_ok = false;
    const int parsed_w = value.left(separator).toInt(&w_ok);
    const int parsed_h = value.mid(separator + 1).toInt(&h_ok);
    if (!w_ok || !h_ok || parsed_w < 1 || parsed_h < 1) return false;
    *w = parsed_w;
    *h = parsed_h;
    return true;
}

}  // namespace

GridCanvas::GridCanvas(NegoneLayout* layout, int page, WidgetEnvironment environment,
                       std::function<void()> save, std::function<void(int)> on_wheel,
                       std::function<void()> on_pages_changed, QWidget* parent)
    : QWidget(parent),
      layout_(layout),
      page_(page),
      environment_(std::move(environment)),
      save_(std::move(save)),
      on_wheel_(std::move(on_wheel)),
      on_pages_changed_(std::move(on_pages_changed)) {
    setObjectName(QStringLiteral("negoneGridCanvas"));
    setAccessibleName(QStringLiteral("负一屏网格"));
    setAcceptDrops(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
}

void GridCanvas::rebuild() {
    for (auto* frame : frames_) frame->deleteLater();
    frames_.clear();
    drop_active_ = false;
    if (layout_ == nullptr || page_ < 0 || page_ >= layout_->pages.size()) {
        resize_to_content();
        update();
        return;
    }

    for (const auto& item : layout_->pages.at(page_).items) {
        WidgetDescriptor descriptor;
        if (environment_.widgets != nullptr) {
            descriptor = environment_.widgets->descriptor_for(item.type);
        } else {
            descriptor.type = item.type;
            descriptor.title = QStringLiteral("未知组件");
            descriptor.description = QStringLiteral("组件暂不可用");
        }
        const QString title = descriptor.title;
        QJsonObject frame_config = item.config;
        if (item.type == QStringLiteral("clipboard") ||
            item.type == QStringLiteral("todo")) {
            frame_config.insert(QStringLiteral("gridHeight"), QString::number(item.h));
        } else if (item.type == QStringLiteral("resources") ||
                   item.type == QStringLiteral("websearch") ||
                   item.type == QStringLiteral("bookmarks")) {
            frame_config.insert(QStringLiteral("size"), size_text(item.w, item.h));
        }
        auto* frame = new WidgetFrame(
            item.id, std::move(descriptor), frame_config, environment_,
            [this](const QString& id, int w, int h) { resize_widget(id, w, h); },
            [this](const QString& id, bool confirm) { remove_widget(id, confirm); },
            [this, id = item.id](const QJsonObject& config) {
                update_config(id, config);
            },
            this);
        frame->setAccessibleName(QStringLiteral("%1 卡片").arg(title));
        frames_.push_back(frame);
        frame->show();
    }
    resize_to_content();
    layout_cards();
    update();
}

void GridCanvas::set_dark(bool dark) {
    environment_.dark = dark;
    update();
}

void GridCanvas::resize_to_content() {
    int rows = 6;
    if (layout_ != nullptr && page_ >= 0 && page_ < layout_->pages.size()) {
        for (const auto& item : layout_->pages.at(page_).items) {
            rows = std::max(rows, item.y + item.h);
        }
    }
    max_rows_ = rows;
    setMinimumHeight(rows * (cell_height_ + gap_) + 2);
}

void GridCanvas::layout_cards() {
    const int content_width = width();
    if (content_width <= gap_ * 3) return;
    const int columns = layout_ != nullptr ? layout_->columns : NegoneLayout::kMinColumns;
    cell_width_ = (content_width - gap_ * (columns - 1)) / columns;
    if (cell_width_ < 20) return;
    if (layout_ == nullptr || page_ < 0 || page_ >= layout_->pages.size()) return;
    for (auto* frame : frames_) {
        const auto* item = layout_->find_item(frame->widget_id());
        if (item == nullptr) continue;
        frame->setGeometry(cell_rect(item->x, item->y, item->w, item->h));
    }
}

QRect GridCanvas::cell_rect(int x, int y, int w, int h) const {
    return QRect(x * (cell_width_ + gap_), y * (cell_height_ + gap_),
                 w * cell_width_ + (w - 1) * gap_,
                 h * cell_height_ + (h - 1) * gap_);
}

bool GridCanvas::cell_at(const QPoint& pos, int* x, int* y) const {
    if (cell_width_ <= 0) return false;
    const int col = pos.x() / (cell_width_ + gap_);
    const int row = pos.y() / (cell_height_ + gap_);
    const int columns = layout_ != nullptr ? layout_->columns : NegoneLayout::kMinColumns;
    if (x != nullptr) *x = std::clamp(col, 0, columns - 1);
    if (y != nullptr) *y = std::clamp(row, 0, NegoneLayout::kMaxRows - 1);
    return true;
}

void GridCanvas::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    layout_cards();
}

void GridCanvas::paintEvent(QPaintEvent* event) {
    static_cast<void>(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (frames_.empty()) {
        painter.setPen(environment_.dark ? QColor(154, 157, 166)
                                         : QColor(138, 141, 150));
        painter.drawText(rect(), Qt::AlignCenter,
                         QStringLiteral("此页还没有组件\n点击「＋组件」或从资源管理器拖入文件"));
    }
    if (drop_active_) {
        const QColor fill = drop_valid_ ? QColor(52, 130, 255, 48)
                                        : QColor(255, 59, 48, 48);
        const QColor border = drop_valid_ ? QColor(52, 130, 255, 190)
                                          : QColor(255, 59, 48, 190);
        painter.setBrush(fill);
        painter.setPen(QPen(border, 1.5, Qt::DashLine));
        painter.drawRoundedRect(
            cell_rect(drop_x_, drop_y_, drop_w_, drop_h_).adjusted(2, 2, -2, -2), 12,
            12);
    }
}

void GridCanvas::wheelEvent(QWheelEvent* event) {
    if (!on_wheel_ || (drop_active_ && drop_external_) || layout_ == nullptr ||
        layout_->pages.size() <= 1) {
        QWidget::wheelEvent(event);
        return;
    }
    const int dy = event->angleDelta().y();
    const int dx = event->angleDelta().x();
    if (dy == 0 && dx == 0) {
        QWidget::wheelEvent(event);
        return;
    }

    // Lists and text areas consume wheel events while they can scroll, but Qt
    // lets the event bubble to the canvas once they hit the top/bottom edge.
    // Never turn that boundary case into a page flip: the pointer is over
    // scrollable content, not the empty grid background.
    QWidget* under = QApplication::widgetAt(event->globalPosition().toPoint());
    for (QWidget* widget = under; widget != nullptr && widget != this;
         widget = widget->parentWidget()) {
        if (qobject_cast<QAbstractScrollArea*>(widget) != nullptr) {
            event->accept();
            return;
        }
    }

    on_wheel_(dy > 0 || dx > 0 ? -1 : 1);
    event->accept();
}

void GridCanvas::dragEnterEvent(QDragEnterEvent* event) {
    const QStringList paths = external_paths(event->mimeData());
    if (!paths.isEmpty()) {
        drop_external_ = true;
        drop_active_ = true;
        drop_valid_ = true;
        drop_id_.clear();
        drop_w_ = 1;
        drop_h_ = 1;
        int x = 0;
        int y = 0;
        if (cell_at(event->position().toPoint(), &x, &y)) {
            drop_x_ = x;
            drop_y_ = y;
        }
        event->acceptProposedAction();
        update();
        return;
    }
    drop_external_ = false;
    FolderItemDrag folder_drag;
    if (parse_folder_item_drag(event->mimeData(), &folder_drag)) {
        drop_folder_item_ = true;
        drop_active_ = true;
        drop_valid_ = false;
        drop_id_.clear();
        drop_w_ = 1;
        drop_h_ = 1;
        int x = 0;
        int y = 0;
        if (cell_at(event->position().toPoint(), &x, &y)) {
            drop_x_ = x;
            drop_y_ = y;
        }
        event->acceptProposedAction();
        update();
        return;
    }
    drop_folder_item_ = false;
    if (!event->mimeData()->hasFormat(QString::fromLatin1(kWidgetMime))) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void GridCanvas::dragMoveEvent(QDragMoveEvent* event) {
    if (drop_folder_item_) {
        FolderItemDrag drag;
        if (layout_ == nullptr ||
            !parse_folder_item_drag(event->mimeData(), &drag)) {
            clear_drop();
            event->ignore();
            return;
        }
        const auto* source = layout_->find_item(drag.folder_id);
        int cell_x = 0;
        int cell_y = 0;
        if (source == nullptr ||
            !cell_at(event->position().toPoint(), &cell_x, &cell_y)) {
            clear_drop();
            event->ignore();
            return;
        }
        const auto* target = layout_->find_item_at(page_, cell_x, cell_y);
        const int columns = layout_->columns;
        if (target != nullptr && target->type == QStringLiteral("folder") &&
            target->id != drag.folder_id) {
            drop_x_ = target->x;
            drop_y_ = target->y;
            drop_w_ = target->w;
            drop_h_ = target->h;
            drop_valid_ = true;
        } else if (target == nullptr &&
                   layout_->area_free(page_, cell_x, cell_y, 1, 1) &&
                   cell_x < columns && cell_y < NegoneLayout::kMaxRows) {
            drop_x_ = cell_x;
            drop_y_ = cell_y;
            drop_w_ = 1;
            drop_h_ = 1;
            drop_valid_ = true;
        } else {
            drop_x_ = cell_x;
            drop_y_ = cell_y;
            drop_w_ = 1;
            drop_h_ = 1;
            drop_valid_ = false;
        }
        drop_active_ = true;
        if (drop_valid_) {
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
        update();
        return;
    }
    if (drop_external_) {
        int cell_x = 0;
        int cell_y = 0;
        if (layout_ == nullptr ||
            !cell_at(event->position().toPoint(), &cell_x, &cell_y)) {
            clear_drop();
            event->ignore();
            return;
        }
        const auto* target = layout_->find_item_at(page_, cell_x, cell_y);
        if (target != nullptr && target->type == QStringLiteral("folder")) {
            drop_x_ = target->x;
            drop_y_ = target->y;
            drop_w_ = target->w;
            drop_h_ = target->h;
        } else {
            drop_x_ = cell_x;
            drop_y_ = cell_y;
            drop_w_ = 1;
            drop_h_ = 1;
        }
        drop_active_ = true;
        drop_valid_ = true;
        event->acceptProposedAction();
        update();
        return;
    }
    if (layout_ == nullptr) {
        event->ignore();
        return;
    }
    const QString id = QString::fromUtf8(
        event->mimeData()->data(QString::fromLatin1(kWidgetMime)));
    int item_page = -1;
    const auto* item = layout_->find_item(id, &item_page);
    if (item == nullptr) {
        clear_drop();
        event->ignore();
        return;
    }
    int cursor_x = 0;
    int cursor_y = 0;
    const QPoint cursor_pos = event->position().toPoint();
    if (!cell_at(cursor_pos, &cursor_x, &cursor_y)) {
        clear_drop();
        event->ignore();
        return;
    }
    int x = 0;
    int y = 0;
    if (!cell_at(cursor_pos - widget_grab_offset(event->mimeData()), &x, &y)) {
        clear_drop();
        event->ignore();
        return;
    }
    drop_active_ = true;
    drop_id_ = id;
    auto* target = layout_->find_item_at(page_, cursor_x, cursor_y, id);
    const bool merge = item_page == page_ && target != nullptr &&
                       is_mergeable_type(item->type) &&
                       is_mergeable_type(target->type);
    drop_x_ = merge ? target->x : x;
    drop_y_ = merge ? target->y : y;
    drop_w_ = merge ? target->w : item->w;
    drop_h_ = merge ? target->h : item->h;
    drop_valid_ = merge ||
                  (layout_->area_free(page_, x, y, item->w, item->h, id) &&
                   x + item->w <= layout_->columns &&
                   y + item->h <= NegoneLayout::kMaxRows);
    if (drop_valid_) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
    update();
}

void GridCanvas::dragLeaveEvent(QDragLeaveEvent* event) {
    static_cast<void>(event);
    clear_drop();
}

void GridCanvas::dropEvent(QDropEvent* event) {
    if (drop_folder_item_) {
        FolderItemDrag drag;
        const bool parsed = parse_folder_item_drag(event->mimeData(), &drag);
        const int x = drop_x_;
        const int y = drop_y_;
        auto* source =
            layout_ != nullptr ? layout_->find_item(drag.folder_id) : nullptr;
        auto* target = layout_ != nullptr ? layout_->find_item_at(page_, x, y)
                                          : nullptr;
        const bool valid = drop_active_ && drop_valid_;
        clear_drop();
        if (!parsed || layout_ == nullptr || source == nullptr ||
            source->type != QStringLiteral("folder") || !valid) {
            event->ignore();
            return;
        }

        const QJsonArray source_items = folder_valid_items(source->config);
        int source_index = -1;
        for (int i = 0; i < source_items.size(); ++i) {
            if (source_items.at(i)
                    .toObject()
                    .value(QStringLiteral("path"))
                    .toString()
                    .compare(drag.path, Qt::CaseInsensitive) == 0) {
                source_index = i;
                break;
            }
        }
        if (source_index < 0) {
            event->ignore();
            return;
        }
        auto remove_source = [&]() {
            auto* current = layout_->find_item(drag.folder_id);
            if (current == nullptr ||
                current->type != QStringLiteral("folder")) {
                return false;
            }
            const QJsonArray items = folder_valid_items(current->config);
            int index = -1;
            for (int i = 0; i < items.size(); ++i) {
                if (items.at(i)
                        .toObject()
                        .value(QStringLiteral("path"))
                        .toString()
                        .compare(drag.path, Qt::CaseInsensitive) == 0) {
                    index = i;
                    break;
                }
            }
            if (index < 0) return false;
            QJsonObject updated = current->config;
            if (folder_remove_indexes(&updated, QVector<int>{index}) <= 0) {
                return false;
            }
            current->config = updated;
            return true;
        };

        if (target != nullptr && target->type == QStringLiteral("folder") &&
            target->id != source->id) {
            QJsonObject target_config = target->config;
            QJsonObject source_config;
            QJsonObject child;
            child.insert(QStringLiteral("path"), drag.path);
            if (!drag.label.isEmpty()) {
                child.insert(QStringLiteral("label"), drag.label);
            }
            source_config.insert(QStringLiteral("items"), QJsonArray{child});
            folder_merge_into(&target_config, source_config);
            target->config = target_config;
            remove_source();
            if (save_) save_();
            rebuild();
            if (environment_.toast) {
                environment_.toast(QStringLiteral("已移出并加入「%1」")
                                       .arg(folder_effective_label(target_config)));
            }
            event->acceptProposedAction();
            return;
        }

        if (target != nullptr || !layout_->area_free(page_, x, y, 1, 1) ||
            x >= layout_->columns || y >= NegoneLayout::kMaxRows) {
            event->ignore();
            return;
        }
        WidgetLayout shortcut;
        shortcut.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        shortcut.type = QStringLiteral("shortcut");
        shortcut.x = x;
        shortcut.y = y;
        shortcut.w = 1;
        shortcut.h = 1;
        QJsonObject config;
        config.insert(QStringLiteral("path"), drag.path);
        if (!drag.label.isEmpty()) config.insert(QStringLiteral("label"), drag.label);
        shortcut.config = config;
        QString error;
        if (!layout_->add_item_at(page_, shortcut, &error)) {
            if (environment_.toast) environment_.toast(error);
            event->ignore();
            return;
        }
        remove_source();
        if (save_) save_();
        rebuild();
        if (environment_.toast) {
            environment_.toast(QStringLiteral("已移出磁贴组"));
        }
        event->acceptProposedAction();
        return;
    }
    if (drop_external_) {
        const QStringList paths = external_paths(event->mimeData());
        const int x = drop_x_;
        const int y = drop_y_;
        auto* target = layout_ != nullptr ? layout_->find_item_at(page_, x, y)
                                          : nullptr;
        clear_drop();
        if (paths.isEmpty()) {
            event->ignore();
            return;
        }
        if (target != nullptr && target->type == QStringLiteral("folder")) {
            QJsonObject updated = target->config;
            const int added = folder_append_paths(&updated, paths);
            if (added > 0) {
                target->config = updated;
                if (save_) save_();
                rebuild();
                if (environment_.toast) {
                    environment_.toast(
                        QStringLiteral("已加入「%1」：%2 项")
                            .arg(folder_effective_label(updated))
                            .arg(added));
                }
            } else if (environment_.toast) {
                environment_.toast(QStringLiteral("这些项目已在磁贴组中"));
            }
            event->acceptProposedAction();
            return;
        }
        drop_external_items(paths, x, y);
        event->acceptProposedAction();
        return;
    }
    if (!drop_active_ || !drop_valid_ || layout_ == nullptr) {
        clear_drop();
        event->ignore();
        return;
    }
    const QString id = drop_id_;
    const int x = drop_x_;
    const int y = drop_y_;
    int dragged_page = -1;
    auto* dragged = layout_->find_item(id, &dragged_page);
    auto* target = layout_->find_item_at(page_, x, y, id);
    clear_drop();
    if (dragged == nullptr) {
        event->ignore();
        return;
    }
    if (dragged_page != page_) {
        if (!layout_->move_item_to_page(dragged_page, page_, id, x, y)) {
            event->ignore();
            return;
        }
        if (save_) save_();
        if (on_pages_changed_) on_pages_changed_();
        event->acceptProposedAction();
        return;
    }
    if (target != nullptr && is_mergeable_type(dragged->type) &&
        is_mergeable_type(target->type)) {
        merge_widgets(id, target->id);
        event->acceptProposedAction();
        return;
    }
    move_widget(id, x, y);
    event->acceptProposedAction();
}

void GridCanvas::clear_drop() {
    drop_active_ = false;
    drop_valid_ = false;
    drop_external_ = false;
    drop_folder_item_ = false;
    drop_id_.clear();
    update();
}

void GridCanvas::drop_external_items(const QStringList& paths, int x, int y) {
    if (layout_ == nullptr || page_ < 0 || page_ >= layout_->pages.size()) return;
    auto nearest_free = [this, x, y](int* slot_x, int* slot_y) {
        int best_distance = std::numeric_limits<int>::max();
        bool found = false;
        for (int row = 0; row < NegoneLayout::kMaxRows; ++row) {
            for (int col = 0; col < layout_->columns; ++col) {
                if (!layout_->area_free(page_, col, row, 1, 1)) continue;
                const int distance = std::abs(col - x) + std::abs(row - y);
                if (distance < best_distance) {
                    best_distance = distance;
                    *slot_x = col;
                    *slot_y = row;
                    found = true;
                }
            }
        }
        return found;
    };

    auto add_tile = [this, &nearest_free](const QString& type, const QJsonObject& config) {
        int slot_x = 0;
        int slot_y = 0;
        if (!nearest_free(&slot_x, &slot_y)) return false;
        QString id;
        if (!layout_->add_item(page_, type, 1, 1, config, &id)) return false;
        layout_->move_item(page_, id, slot_x, slot_y);
        return true;
    };

    int added = 0;
    if (paths.size() > 1) {
        QJsonArray items;
        for (const auto& path : paths) {
            items.append(QJsonObject{{QStringLiteral("path"), path}});
        }
        QJsonObject config;
        config.insert(QStringLiteral("items"), items);
        if (add_tile(QStringLiteral("folder"), config)) added = 1;
    } else {
        for (const auto& path : paths) {
            QJsonObject config;
            config.insert(QStringLiteral("path"), path);
            if (!add_tile(QStringLiteral("shortcut"), config)) break;
            ++added;
        }
    }
    if (added == 0) {
        if (environment_.toast) environment_.toast(QStringLiteral("没有可用空位"));
        return;
    }
    if (save_) save_();
    rebuild();
    if (environment_.toast) {
        environment_.toast(paths.size() > 1
                               ? QStringLiteral("已添加 1 个磁贴组")
                               : QStringLiteral("已添加 %1 个快捷方式").arg(added));
    }
}

void GridCanvas::merge_widgets(const QString& dragged_id, const QString& target_id) {
    if (layout_ == nullptr || dragged_id == target_id) return;
    int dragged_page = -1;
    auto* dragged = layout_->find_item(dragged_id, &dragged_page);
    int target_page = -1;
    auto* target = layout_->find_item(target_id, &target_page);
    if (dragged == nullptr || target == nullptr || dragged_page != page_ ||
        target_page != page_) {
        return;
    }

    if (target->type == QStringLiteral("folder")) {
        QJsonObject updated = target->config;
        QJsonObject source_config = dragged->config;
        if (dragged->type != QStringLiteral("folder")) {
            source_config = QJsonObject{};
            QJsonObject child;
            child.insert(QStringLiteral("path"),
                         dragged->config.value(QStringLiteral("path")).toString());
            const QString label =
                dragged->config.value(QStringLiteral("label")).toString();
            if (!label.isEmpty()) child.insert(QStringLiteral("label"), label);
            source_config.insert(QStringLiteral("items"), QJsonArray{child});
        }
        const int added = folder_merge_into(&updated, source_config);
        target->config = updated;
        layout_->remove_item(page_, dragged_id);
        if (save_) save_();
        rebuild();
        if (environment_.toast) {
            environment_.toast(
                added > 0
                    ? QStringLiteral("已加入「%1」：%2 项")
                          .arg(folder_effective_label(updated))
                          .arg(added)
                    : QStringLiteral("项目已在磁贴组中"));
        }
        return;
    }

    QJsonArray items;
    auto append_item = [&items](const WidgetLayout& item) {
        if (item.type == QStringLiteral("folder")) {
            for (const auto& value : folder_valid_items(item.config)) {
                items.append(value);
            }
            return;
        }
        QJsonObject child;
        child.insert(QStringLiteral("path"),
                     item.config.value(QStringLiteral("path")).toString());
        const QString label = item.config.value(QStringLiteral("label")).toString();
        if (!label.isEmpty()) child.insert(QStringLiteral("label"), label);
        if (!child.value(QStringLiteral("path")).toString().isEmpty()) {
            items.append(child);
        }
    };
    append_item(*target);
    append_item(*dragged);
    QJsonObject normalized_config;
    normalized_config.insert(QStringLiteral("items"), items);
    items = folder_valid_items(normalized_config);
    if (items.isEmpty()) return;

    WidgetLayout folder;
    folder.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    folder.type = QStringLiteral("folder");
    folder.x = target->x;
    folder.y = target->y;
    folder.w = target->w;
    folder.h = target->h;
    QJsonObject config;
    config.insert(QStringLiteral("items"), items);
    const QString dragged_label =
        dragged->type == QStringLiteral("folder")
            ? folder_normalized_label(
                  dragged->config.value(QStringLiteral("label")).toString())
            : QString();
    if (!dragged_label.isEmpty()) config.insert(QStringLiteral("label"), dragged_label);
    folder.config = config;

    layout_->remove_item(page_, target_id);
    layout_->remove_item(page_, dragged_id);
    QString error;
    if (!layout_->add_item_at(page_, folder, &error)) {
        if (environment_.toast) environment_.toast(error);
        return;
    }
    if (save_) save_();
    rebuild();
    if (environment_.toast) environment_.toast(QStringLiteral("已收纳为磁贴组"));
}

void GridCanvas::remove_widget(const QString& id, bool confirm) {
    if (layout_ == nullptr) return;
    const auto* item = layout_->find_item(id);
    const QString title =
        item != nullptr && environment_.widgets != nullptr
            ? environment_.widgets->title_for(item->type)
            : QStringLiteral("该组件");
    if (confirm &&
        QMessageBox::question(this, QStringLiteral("移除组件"),
                              QStringLiteral("确定移除「%1」？其中的内容会一并删除。")
                                  .arg(title),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    if (!layout_->remove_item(page_, id)) return;
    if (save_) save_();
    rebuild();
}

void GridCanvas::resize_widget(const QString& id, int w, int h) {
    if (layout_ == nullptr) return;
    const auto* item = layout_->find_item(id);
    if (item == nullptr) return;
    if (environment_.widgets == nullptr ||
        !environment_.widgets->supports_size(item->type, w, h)) {
        return;
    }
    QString error;
    if (!layout_->resize_item(page_, id, w, h, &error)) {
        if (environment_.toast) environment_.toast(error);
        return;
    }
    if (save_) save_();
    rebuild();
}

void GridCanvas::update_config(const QString& id, const QJsonObject& config) {
    if (layout_ == nullptr) return;
    int item_page = -1;
    auto* item = layout_->find_item(id, &item_page);
    if (item == nullptr || item_page != page_) return;
    QJsonObject effective = config;
    const bool size_configured =
        item->type == QStringLiteral("resources") ||
        item->type == QStringLiteral("websearch") ||
        item->type == QStringLiteral("bookmarks");
    int requested_w = item->w;
    int requested_h = item->h;
    bool has_request = false;
    if (size_configured) {
        has_request = parse_size_text(effective.value(QStringLiteral("size")).toString(),
                                      &requested_w, &requested_h);
        if (item->type == QStringLiteral("websearch") && has_request) {
            // Expanded layouts need a second row. Keep the size field in sync so
            // the next config dialog and restart do not show a stale 4×1 value.
            const QString layout = effective.value(QStringLiteral("layout")).toString();
            const bool wants_extra = layout.contains(QStringLiteral("最近")) ||
                                     layout.contains(QStringLiteral("常用"));
            requested_w = 4;
            if (wants_extra && requested_h < 2) {
                requested_h = 2;
                effective.insert(QStringLiteral("size"), size_text(4, 2));
            }
        }
    } else {
        const QJsonValue height_value = effective.value(QStringLiteral("gridHeight"));
        if (height_value.isString()) {
            requested_h = height_value.toString().toInt();
            has_request = true;
        } else if (height_value.isDouble()) {
            requested_h = height_value.toInt();
            has_request = true;
        }
    }
    item->config = effective;
    if (save_) save_();
    if (!has_request || (requested_w == item->w && requested_h == item->h)) return;

    // The frame that produced this update is still inside WidgetFrame::open_config_dialog.
    // Defer the grid rebuild so resizing cannot delete the calling frame mid-method.
    const QString target = id;
    QTimer::singleShot(0, this, [this, target, requested_w, requested_h]() {
        if (layout_ == nullptr) return;
        auto* target_item = layout_->find_item(target);
        if (target_item == nullptr) return;
        const int old_w = target_item->w;
        const int old_h = target_item->h;
        if (requested_w == old_w && requested_h == old_h) return;
        const auto reject_size = [this, target_item, old_w, old_h]() {
            if (target_item->type == QStringLiteral("resources") ||
                target_item->type == QStringLiteral("websearch") ||
                target_item->type == QStringLiteral("bookmarks")) {
                target_item->config.insert(QStringLiteral("size"),
                                           size_text(old_w, old_h));
            } else {
                target_item->config.insert(QStringLiteral("gridHeight"),
                                           QString::number(old_h));
            }
            if (save_) save_();
            rebuild();
        };
        if (environment_.widgets == nullptr ||
            !environment_.widgets->supports_size(target_item->type,
                                                 requested_w, requested_h)) {
            if (environment_.toast) {
                environment_.toast(QStringLiteral("该组件不支持此尺寸"));
            }
            reject_size();
            return;
        }
        QString error;
        if (!layout_->resize_item(page_, target, requested_w, requested_h, &error)) {
            if (environment_.toast) environment_.toast(error);
            reject_size();
            return;
        }
        if (save_) save_();
        rebuild();
    });
}

void GridCanvas::move_widget(const QString& id, int x, int y) {
    if (layout_ == nullptr) return;
    QString error;
    if (!layout_->move_item(page_, id, x, y, &error)) {
        if (environment_.toast) environment_.toast(error);
        return;
    }
    if (save_) save_();
    rebuild();
}

GridPage::GridPage(NegoneLayout* layout, int page, WidgetEnvironment environment,
                   std::function<void()> save, std::function<void(int)> on_wheel,
                   std::function<void()> on_pages_changed, QWidget* parent)
    : QScrollArea(parent) {
    setObjectName(QStringLiteral("negoneGridPage"));
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    canvas_ = new GridCanvas(layout, page, std::move(environment), std::move(save),
                             std::move(on_wheel), std::move(on_pages_changed), this);
    setWidget(canvas_);
}

void GridPage::rebuild() { canvas_->rebuild(); }

void GridPage::set_dark(bool dark) { canvas_->set_dark(dark); }

}  // namespace fennec::negone
