#include "negone_layout.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace fennec::negone {
namespace {

QString new_widget_id() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

int normalize_int(const QJsonObject& object, const char* key, int fallback) {
    const auto value = object.value(QLatin1String(key));
    return value.isDouble() ? value.toInt(fallback) : fallback;
}

}  // namespace

NegoneLayout NegoneLayout::defaults() {
    NegoneLayout layout;
    layout.columns = kMinColumns;
    layout.pages.push_back(LayoutPage{});
    auto add = [&layout](const QString& type, int x, int y, int w, int h) {
        WidgetLayout item;
        item.id = new_widget_id();
        item.type = type;
        item.x = x;
        item.y = y;
        item.w = w;
        item.h = h;
        layout.pages.front().items.push_back(std::move(item));
    };
    add(QStringLiteral("clock"), 0, 0, 2, 1);
    add(QStringLiteral("note"), 2, 0, 2, 2);
    add(QStringLiteral("system"), 0, 1, 2, 1);
    add(QStringLiteral("todo"), 0, 2, 4, 2);
    return layout;
}

bool NegoneLayout::valid_size(int w, int h) {
    return w >= 1 && w <= kMaxWidgetWidth && h >= 1 && h <= kMaxWidgetHeight;
}

int NegoneLayout::columns_for_width(int width) {
    const int clamped = std::clamp(width, kMinPanelWidth, kMaxPanelWidth);
    const int content = std::max(1, clamped - kPanelHorizontalChrome);
    const int count = (content + kCellGap) / (kMinCellWidth + kCellGap);
    return std::clamp(count, kMinColumns, kMaxColumns);
}

int NegoneLayout::minimum_width_for_columns(int columns) {
    const int count = std::clamp(columns, kMinColumns, kMaxColumns);
    if (count <= kMinColumns) return kMinPanelWidth;
    const int width = count * (kMinCellWidth + kCellGap) - kCellGap +
                      kPanelHorizontalChrome;
    return std::clamp(width, kMinPanelWidth, kMaxPanelWidth);
}

int NegoneLayout::required_columns() const {
    int required = kMinColumns;
    for (const auto& page : pages) {
        for (const auto& item : page.items) {
            required = std::max(required, item.x + item.w);
        }
    }
    return std::clamp(required, kMinColumns, kMaxColumns);
}

WidgetLayout* NegoneLayout::find_item(const QString& id, int* page) {
    for (int p = 0; p < pages.size(); ++p) {
        for (auto& item : pages[p].items) {
            if (item.id == id) {
                if (page != nullptr) *page = p;
                return &item;
            }
        }
    }
    return nullptr;
}

const WidgetLayout* NegoneLayout::find_item(const QString& id, int* page) const {
    for (int p = 0; p < pages.size(); ++p) {
        for (const auto& item : pages[p].items) {
            if (item.id == id) {
                if (page != nullptr) *page = p;
                return &item;
            }
        }
    }
    return nullptr;
}

WidgetLayout* NegoneLayout::find_item_at(int page, int x, int y,
                                         const QString& ignore_id) {
    if (page < 0 || page >= pages.size()) return nullptr;
    for (auto& item : pages[page].items) {
        if (!ignore_id.isEmpty() && item.id == ignore_id) continue;
        if (x >= item.x && x < item.x + item.w && y >= item.y &&
            y < item.y + item.h) {
            return &item;
        }
    }
    return nullptr;
}

bool NegoneLayout::area_free(int page, int x, int y, int w, int h,
                             const QString& ignore_id) const {
    if (page < 0 || page >= pages.size() || !valid_size(w, h)) return false;
    if (x < 0 || y < 0 || x + w > columns || y + h > kMaxRows) return false;
    for (const auto& item : pages.at(page).items) {
        if (!ignore_id.isEmpty() && item.id == ignore_id) continue;
        if (x < item.x + item.w && item.x < x + w && y < item.y + item.h &&
            item.y < y + h) {
            return false;
        }
    }
    return true;
}

bool NegoneLayout::find_slot(int page, int w, int h, int* x, int* y) const {
    if (page < 0 || page >= pages.size() || !valid_size(w, h)) return false;
    for (int row = 0; row + h <= kMaxRows; ++row) {
        for (int col = 0; col + w <= columns; ++col) {
            if (area_free(page, col, row, w, h)) {
                if (x != nullptr) *x = col;
                if (y != nullptr) *y = row;
                return true;
            }
        }
    }
    return false;
}

bool NegoneLayout::find_slot_any_page(int preferred_page, int w, int h, int* page,
                                      int* x, int* y) const {
    if (preferred_page >= 0 && preferred_page < pages.size()) {
        if (find_slot(preferred_page, w, h, x, y)) {
            if (page != nullptr) *page = preferred_page;
            return true;
        }
    }
    for (int p = 0; p < pages.size(); ++p) {
        if (p == preferred_page) continue;
        if (find_slot(p, w, h, x, y)) {
            if (page != nullptr) *page = p;
            return true;
        }
    }
    return false;
}

bool NegoneLayout::add_item(int page, const QString& type, int w, int h,
                            const QJsonObject& config, QString* id, int* x, int* y) {
    if (type.isEmpty() || page < 0 || page >= pages.size() || !valid_size(w, h)) {
        return false;
    }
    int slot_x = -1;
    int slot_y = -1;
    if (!find_slot(page, w, h, &slot_x, &slot_y)) return false;
    WidgetLayout item;
    item.id = new_widget_id();
    item.type = type;
    item.x = slot_x;
    item.y = slot_y;
    item.w = w;
    item.h = h;
    item.config = config;
    if (id != nullptr) *id = item.id;
    if (x != nullptr) *x = slot_x;
    if (y != nullptr) *y = slot_y;
    pages[page].items.push_back(std::move(item));
    return true;
}

bool NegoneLayout::add_item_at(int page, const WidgetLayout& item, QString* error) {
    auto fail = [error](const QString& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (page < 0 || page >= pages.size()) return fail(QStringLiteral("页面不存在"));
    if (item.id.isEmpty() || item.type.isEmpty()) {
        return fail(QStringLiteral("组件缺少 id/type"));
    }
    if (!valid_size(item.w, item.h)) return fail(QStringLiteral("组件尺寸无效"));
    if (find_item(item.id) != nullptr) return fail(QStringLiteral("组件 id 重复"));
    if (!area_free(page, item.x, item.y, item.w, item.h)) {
        return fail(QStringLiteral("组件位置越界或重叠"));
    }
    pages[page].items.push_back(item);
    return true;
}

bool NegoneLayout::move_item(int page, const QString& id, int x, int y,
                             QString* error) {
    if (page < 0 || page >= pages.size()) {
        if (error != nullptr) *error = QStringLiteral("页面不存在");
        return false;
    }
    int found_page = -1;
    auto* item = find_item(id, &found_page);
    if (item == nullptr || found_page != page) {
        if (error != nullptr) *error = QStringLiteral("组件不存在于此页");
        return false;
    }
    if (!area_free(page, x, y, item->w, item->h, id)) {
        if (error != nullptr) *error = QStringLiteral("目标位置不可用");
        return false;
    }
    item->x = x;
    item->y = y;
    return true;
}

bool NegoneLayout::move_item_to_page(int from_page, int to_page, const QString& id,
                                     int x, int y, QString* error) {
    auto fail = [error](const QString& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (from_page < 0 || from_page >= pages.size()) {
        return fail(QStringLiteral("页面不存在"));
    }
    if (to_page < 0 || to_page >= pages.size()) {
        return fail(QStringLiteral("目标页面不存在"));
    }
    int found_page = -1;
    auto* item = find_item(id, &found_page);
    if (item == nullptr || found_page != from_page) {
        return fail(QStringLiteral("组件不存在于此页"));
    }
    if (!valid_size(item->w, item->h) || x < 0 || y < 0 ||
        x + item->w > columns || y + item->h > kMaxRows) {
        return fail(QStringLiteral("目标位置越界"));
    }
    if (from_page == to_page) {
        return move_item(to_page, id, x, y, error);
    }
    if (!area_free(to_page, x, y, item->w, item->h, id)) {
        return fail(QStringLiteral("目标位置不可用"));
    }
    WidgetLayout copy = *item;
    copy.x = x;
    copy.y = y;
    auto& from_items = pages[from_page].items;
    for (int i = 0; i < from_items.size(); ++i) {
        if (from_items.at(i).id == id) {
            from_items.removeAt(i);
            break;
        }
    }
    pages[to_page].items.push_back(copy);
    return true;
}

bool NegoneLayout::resize_item(int page, const QString& id, int w, int h,
                               QString* error) {
    if (page < 0 || page >= pages.size()) {
        if (error != nullptr) *error = QStringLiteral("页面不存在");
        return false;
    }
    int found_page = -1;
    auto* item = find_item(id, &found_page);
    if (item == nullptr || found_page != page) {
        if (error != nullptr) *error = QStringLiteral("组件不存在于此页");
        return false;
    }
    if (!valid_size(w, h)) {
        if (error != nullptr) *error = QStringLiteral("尺寸无效");
        return false;
    }
    if (!area_free(page, item->x, item->y, w, h, id)) {
        if (error != nullptr) *error = QStringLiteral("尺寸会与其他组件重叠");
        return false;
    }
    item->w = w;
    item->h = h;
    return true;
}

bool NegoneLayout::remove_item(int page, const QString& id) {
    if (page < 0 || page >= pages.size()) return false;
    auto& items = pages[page].items;
    for (int i = 0; i < items.size(); ++i) {
        if (items.at(i).id == id) {
            items.removeAt(i);
            return true;
        }
    }
    return false;
}

bool NegoneLayout::add_page() {
    if (pages.size() >= kMaxPages) return false;
    pages.push_back(LayoutPage{});
    return true;
}

bool NegoneLayout::remove_page(int index) {
    if (pages.size() <= 1 || index < 0 || index >= pages.size()) return false;
    pages.removeAt(index);
    clamp_active_page();
    return true;
}

void NegoneLayout::clamp_active_page() {
    if (pages.isEmpty()) pages.push_back(LayoutPage{});
    active_page = std::clamp(active_page, 0, static_cast<int>(pages.size()) - 1);
}

QJsonObject NegoneLayout::to_json() const {
    QJsonObject object = raw_;
    object[QStringLiteral("version")] = 1;
    object[QStringLiteral("activePage")] = active_page;
    object[QStringLiteral("columns")] = columns;
    QJsonArray page_array;
    for (const auto& page : pages) {
        QJsonObject page_object = page.raw;
        QJsonArray items;
        for (const auto& item : page.items) {
            QJsonObject item_object = item.raw;
            item_object[QStringLiteral("id")] = item.id;
            item_object[QStringLiteral("type")] = item.type;
            item_object[QStringLiteral("x")] = item.x;
            item_object[QStringLiteral("y")] = item.y;
            item_object[QStringLiteral("w")] = item.w;
            item_object[QStringLiteral("h")] = item.h;
            item_object[QStringLiteral("config")] = item.config;
            items.append(item_object);
        }
        page_object[QStringLiteral("items")] = items;
        page_array.append(page_object);
    }
    object[QStringLiteral("pages")] = page_array;
    return object;
}

bool NegoneLayout::from_json(const QJsonObject& object, QString* error) {
    if (!object.isEmpty()) raw_ = object;
    pages.clear();
    const int version = object.value(QStringLiteral("version")).toInt(1);
    if (version > 1) {
        if (error != nullptr) *error = QStringLiteral("布局来自更新版本");
    }
    active_page = normalize_int(object, "activePage", 0);
    columns = std::clamp(normalize_int(object, "columns", kMinColumns),
                         kMinColumns, kMaxColumns);

    const auto page_array = object.value(QStringLiteral("pages")).toArray();
    for (const auto& page_value : page_array) {
        const auto page_object = page_value.toObject();
        LayoutPage page;
        page.raw = page_object;
        const auto item_array = page_object.value(QStringLiteral("items")).toArray();
        for (const auto& item_value : item_array) {
            const auto item_object = item_value.toObject();
            WidgetLayout item;
            item.raw = item_object;
            item.id = item_object.value(QStringLiteral("id")).toString();
            item.type = item_object.value(QStringLiteral("type")).toString();
            item.x = normalize_int(item_object, "x", 0);
            item.y = normalize_int(item_object, "y", 0);
            item.w = normalize_int(item_object, "w", 1);
            item.h = normalize_int(item_object, "h", 1);
            item.config = item_object.value(QStringLiteral("config")).toObject();
            if (item.id.isEmpty() || item.type.isEmpty()) continue;
            if (!valid_size(item.w, item.h)) continue;
            if (item.x < 0 || item.y < 0 || item.x + item.w > columns ||
                item.y + item.h > kMaxRows) {
                continue;
            }
            page.items.push_back(std::move(item));
        }
        pages.push_back(std::move(page));
    }

    if (pages.isEmpty()) pages.push_back(LayoutPage{});
    clamp_active_page();

    // Drop overlapping/out-of-bounds items deterministically instead of rendering an
    // impossible layout. The original JSON is preserved in raw_/item.raw for repair.
    for (auto& page : pages) {
        QVector<WidgetLayout> kept;
        kept.reserve(page.items.size());
        for (auto& item : page.items) {
            bool collides = false;
            for (const auto& other : kept) {
                if (item.x < other.x + other.w && other.x < item.x + item.w &&
                    item.y < other.y + other.h && other.y < item.y + item.h) {
                    collides = true;
                    break;
                }
            }
            if (!collides) kept.push_back(std::move(item));
        }
        page.items = std::move(kept);
    }
    return true;
}

NegoneLayoutStore::NegoneLayoutStore(QString path) : path_(std::move(path)) {}

bool NegoneLayoutStore::load(QString* error) {
    data_ = NegoneLayout::defaults();
    QFile file(path_);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    file.close();
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
        const QString backup = path_ + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(path_, backup);
        if (error != nullptr) {
            *error = QStringLiteral("layout.json 解析失败，已备份并恢复默认布局");
        }
        return false;
    }
    const auto object = doc.object();
    if (object.value(QStringLiteral("version")).toInt(1) > 1) {
        const QString backup = path_ + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(path_, backup);
        if (error != nullptr) {
            *error = QStringLiteral("布局来自更新版本，已备份并恢复默认布局");
        }
        return true;
    }
    QString parse_note;
    data_.from_json(object, &parse_note);
    if (!parse_note.isEmpty() && error != nullptr) *error = parse_note;
    return true;
}

bool NegoneLayoutStore::save(QString* error) const {
    QDir().mkpath(QFileInfo(path_).absolutePath());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(data_.to_json()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    return true;
}

}  // namespace fennec::negone