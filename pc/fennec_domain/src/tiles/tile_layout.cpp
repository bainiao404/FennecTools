#include "fennec/domain/tiles/tile_layout.h"
#include "fennec/protocol/constants.h"

#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace fennec::domain {
namespace {

constexpr int kLayoutVersion = 2;

constexpr auto kActionKinds = {"none", "app", "path", "url"};
constexpr auto kLiveKinds = {"none", "clock", "app", "stats", "media", "weather"};
constexpr auto kLiveStyles = {"icon", "big", "progress", "media", "badge"};

bool valid_kind(const QString& value, std::initializer_list<const char*> allowed) {
    for (const auto* item : allowed) {
        if (value == QLatin1String(item)) return true;
    }
    return false;
}

bool is_hex32(const QString& value) {
    if (value.size() != 32) return false;
    for (const auto ch : value) {
        if (!((ch >= u'0' && ch <= u'9') || (ch >= u'a' && ch <= u'f'))) return false;
    }
    return true;
}

QString truncate_utf8(QString value, int max_bytes) {
    const QByteArray bytes = value.toUtf8();
    if (bytes.size() <= max_bytes) return value;
    int cut = max_bytes;
    while (cut > 0 && (static_cast<unsigned char>(bytes[cut]) & 0xC0) == 0x80) --cut;
    return QString::fromUtf8(bytes.constData(), cut);
}

std::uint32_t parse_color(const QJsonValue& value, std::uint32_t fallback) {
    if (value.isDouble()) {
        return static_cast<std::uint32_t>(value.toVariant().toUInt()) | 0xFF000000u;
    }
    QString text = value.toString().trimmed();
    if (text.startsWith(QLatin1Char('#'))) text.remove(0, 1);
    if (text.size() == 6) {
        bool ok = false;
        const auto rgb = text.toUInt(&ok, 16);
        return ok ? (0xFF000000u | (rgb & 0xFFFFFFu)) : fallback;
    }
    if (text.size() == 8) {
        bool ok = false;
        const auto argb = text.toUInt(&ok, 16);
        return ok ? (argb | 0xFF000000u) : fallback;
    }
    return fallback;
}

QString color_json(std::uint32_t argb) {
    return QStringLiteral("#%1").arg(argb & 0xFFFFFFu, 6, 16, QLatin1Char('0')).toUpper();
}

int live_kind_value(const QString& kind) {
    if (kind == QLatin1String("clock")) return 1;
    if (kind == QLatin1String("app")) return 2;
    if (kind == QLatin1String("stats")) return 3;
    if (kind == QLatin1String("media")) return 4;
    if (kind == QLatin1String("weather")) return 5;
    return 0;
}

int live_style_value(const QString& style) {
    if (style == QLatin1String("big")) return 1;
    if (style == QLatin1String("progress")) return 2;
    if (style == QLatin1String("media")) return 3;
    if (style == QLatin1String("badge")) return 4;
    return 0;
}

QString default_live_icon(const QString& live_kind) {
    if (live_kind == QLatin1String("clock")) return QStringLiteral("builtin:clock:#FFFFFF");
    if (live_kind == QLatin1String("stats")) return QStringLiteral("builtin:gauge:#FFFFFF");
    if (live_kind == QLatin1String("media")) return QStringLiteral("builtin:play:#FFFFFF");
    if (live_kind == QLatin1String("weather")) return QStringLiteral("builtin:sun:#FFFFFF");
    return QStringLiteral("builtin:grid:#FFFFFF");
}

bool overlaps(int row, int col, int span_w, int span_h, const TileItem& other) {
    return col < other.col + other.span_w && other.col < col + span_w &&
           row < other.row + other.span_h && other.row < row + span_h;
}

bool area_free(const QVector<TileItem>& placed, int row, int col, int span_w, int span_h,
               int columns, std::uint16_t ignore_id = 0) {
    if (row < 0 || col < 0 || span_w < 1 || span_h < 1) return false;
    if (row + span_h - 1 > static_cast<int>(fennec::protocol::tile::MaxRow)) return false;
    if (col + span_w > columns) return false;
    for (const auto& other : placed) {
        if (other.id == ignore_id) continue;
        if (overlaps(row, col, span_w, span_h, other)) return false;
    }
    return true;
}

QPoint first_free_in(const QVector<TileItem>& placed, int span_w, int span_h, int columns) {
    const int max_row = static_cast<int>(fennec::protocol::tile::MaxRow) - span_h + 1;
    for (int row = 0; row <= max_row; ++row) {
        for (int col = 0; col + span_w <= columns; ++col) {
            if (area_free(placed, row, col, span_w, span_h, columns)) return QPoint(col, row);
        }
    }
    return QPoint(-1, -1);
}

TileItem parse_tile(const QJsonObject& object, int columns, int fallback_id) {
    TileItem tile;
    tile.raw = object;
    tile.id = static_cast<std::uint16_t>(
        std::clamp(object.value(QStringLiteral("id")).toInt(fallback_id), 1, 0xFFFF));
    tile.label = truncate_utf8(object.value(QStringLiteral("label")).toString(),
                               static_cast<int>(fennec::protocol::tile::MaxLabelBytes));
    tile.color_argb = parse_color(object.value(QStringLiteral("color")), 0xFF0078D4u);
    tile.row = std::clamp(object.value(QStringLiteral("row")).toInt(0), 0,
                          static_cast<int>(fennec::protocol::tile::MaxRow));
    tile.col = std::clamp(object.value(QStringLiteral("col")).toInt(0), 0,
                          std::max(0, columns - 1));
    const auto span = object.value(QStringLiteral("span")).toObject();
    tile.span_w = std::clamp(span.value(QStringLiteral("w")).toInt(1), 1,
                             std::min<int>(static_cast<int>(fennec::protocol::tile::MaxSpanW),
                                           columns));
    tile.span_h = std::clamp(span.value(QStringLiteral("h")).toInt(1), 1,
                             static_cast<int>(fennec::protocol::tile::MaxSpanH));
    tile.icon = object.value(QStringLiteral("icon")).toString().trimmed();
    const auto action = object.value(QStringLiteral("action")).toObject();
    tile.action.raw = action;
    tile.action.kind = action.value(QStringLiteral("kind")).toString(QStringLiteral("none"));
    tile.action.target = action.value(QStringLiteral("target")).toString().trimmed();
    tile.action.args = action.value(QStringLiteral("args")).toString();
    const auto live = object.value(QStringLiteral("live")).toObject();
    tile.live.raw = live;
    tile.live.kind = live.value(QStringLiteral("kind")).toString(QStringLiteral("none"));
    tile.live.style = live.value(QStringLiteral("style")).toString(QStringLiteral("icon"));
    tile.live.flags = std::clamp(live.value(QStringLiteral("flags")).toInt(0), 0, 255);
    tile.live.aux = std::clamp(live.value(QStringLiteral("aux")).toInt(0), 0, 255);
    return tile;
}

TileBoard parse_board(const QJsonObject& object) {
    TileBoard board;
    board.raw = object;
    board.id = object.value(QStringLiteral("id")).toString().trimmed().toLower();
    board.name = truncate_utf8(object.value(QStringLiteral("name")).toString(),
                               static_cast<int>(fennec::protocol::tile::MaxNameBytes));
    board.columns = std::clamp(object.value(QStringLiteral("columns")).toInt(4),
                               static_cast<int>(fennec::protocol::tile::MinColumns),
                               static_cast<int>(fennec::protocol::tile::MaxColumns));
    const auto tiles = object.value(QStringLiteral("tiles")).toArray();
    int next_id = 1;
    for (const auto& value : tiles) {
        if (!value.isObject()) continue;
        auto tile = parse_tile(value.toObject(), board.columns, next_id);
        board.tiles.push_back(std::move(tile));
        next_id = std::max<int>(next_id, board.tiles.last().id) + 1;
        if (board.tiles.size() >= static_cast<int>(fennec::protocol::tile::MaxTilesPerBoard)) break;
    }
    return board;
}

TileLayout parse_layout(const QJsonObject& object) {
    TileLayout layout;
    layout.raw = object;
    layout.version = object.value(QStringLiteral("version")).toInt(kLayoutVersion);
    layout.revision = static_cast<std::uint32_t>(
        object.value(QStringLiteral("revision")).toVariant().toUInt());
    layout.default_board_id =
        object.value(QStringLiteral("defaultBoardId")).toString().trimmed().toLower();
    const auto boards = object.value(QStringLiteral("boards")).toArray();
    for (const auto& value : boards) {
        if (!value.isObject()) continue;
        layout.boards.push_back(parse_board(value.toObject()));
        if (layout.boards.size() >= static_cast<int>(fennec::protocol::tile::MaxBoards)) break;
    }
    return layout;
}

TileLayout default_layout() {
    TileLayout layout;
    layout.version = kLayoutVersion;
    TileBoard board;
    board.id = new_tile_board_id();
    board.name = QStringLiteral("默认磁贴板");
    board.columns = 4;
    layout.default_board_id = board.id;
    layout.boards.push_back(board);
    return layout;
}

std::uint16_t assign_tile_id(const QSet<std::uint16_t>& used) {
    for (std::uint32_t candidate = 1; candidate <= 0xFFFF; ++candidate) {
        const auto id = static_cast<std::uint16_t>(candidate);
        if (!used.contains(id)) return id;
    }
    return 0;
}

// 保持已保存的绝对位置；仅当越界/重叠时移到最近的空位（从 (0,0) 行优先扫描）。
void normalize_positions(TileBoard& board) {
    QVector<TileItem> placed;
    placed.reserve(board.tiles.size());
    for (auto& tile : board.tiles) {
        tile.row = std::clamp(tile.row, 0, static_cast<int>(fennec::protocol::tile::MaxRow));
        tile.col = std::clamp(tile.col, 0, std::max(0, board.columns - 1));
        if (tile.col + tile.span_w > board.columns) {
            tile.col = std::max(0, board.columns - tile.span_w);
        }
        if (!area_free(placed, tile.row, tile.col, tile.span_w, tile.span_h, board.columns)) {
            const auto slot = first_free_in(placed, tile.span_w, tile.span_h, board.columns);
            if (slot.x() >= 0) {
                tile.col = slot.x();
                tile.row = slot.y();
            } else {
                tile.row = 0;
                tile.col = 0;
            }
        }
        placed.push_back(tile);
    }
}

bool fits_board(const TileBoard& board, int row, int col, int span_w, int span_h) {
    return row >= 0 && col >= 0 &&
           row + span_h - 1 <= static_cast<int>(fennec::protocol::tile::MaxRow) &&
           col + span_w <= board.columns;
}

}  // namespace

QString new_tile_board_id() {
    return QString::fromLatin1(QUuid::createUuid().toRfc4122().toHex());
}

int next_tile_id(const TileBoard& board) {
    int max_id = 0;
    for (const auto& tile : board.tiles) max_id = std::max(max_id, static_cast<int>(tile.id));
    return std::min(max_id + 1, 0xFFFF);
}

QString tile_icon_source(const TileItem& tile) {
    if (!tile.icon.trimmed().isEmpty()) return tile.icon.trimmed();
    if (tile.live.kind == QLatin1String("clock") || tile.live.kind == QLatin1String("stats") ||
        tile.live.kind == QLatin1String("media") || tile.live.kind == QLatin1String("weather")) {
        return default_live_icon(tile.live.kind);
    }
    if (tile.action.kind == QLatin1String("app") && !tile.action.target.isEmpty()) {
        return QStringLiteral("app:") + tile.action.target.toLower();
    }
    if (tile.action.kind == QLatin1String("path") && !tile.action.target.isEmpty()) {
        return QStringLiteral("path:") + QDir::toNativeSeparators(tile.action.target).toLower();
    }
    if (tile.action.kind == QLatin1String("url")) {
        return QStringLiteral("builtin:link2:#FFFFFF");
    }
    return default_live_icon(tile.live.kind);
}

QString tile_icon_id(const TileItem& tile) {
    return QString::fromLatin1(
        QCryptographicHash::hash(tile_icon_source(tile).toUtf8(), QCryptographicHash::Md5)
            .toHex());
}

bool tile_area_free(const TileBoard& board, int row, int col, int span_w, int span_h,
                    std::uint16_t ignore_tile_id) {
    if (!fits_board(board, row, col, span_w, span_h)) return false;
    return area_free(board.tiles, row, col, span_w, span_h, board.columns, ignore_tile_id);
}

QPoint first_free_slot(const TileBoard& board, int span_w, int span_h) {
    const int width = std::clamp(span_w, 1, std::min(3, board.columns));
    const int height = std::clamp(span_h, 1, 2);
    return first_free_in(board.tiles, width, height, board.columns);
}

bool move_tile_to(TileBoard& board, std::uint16_t tile_id, int row, int col) {
    auto tile = std::find_if(board.tiles.begin(), board.tiles.end(),
                             [tile_id](const TileItem& item) { return item.id == tile_id; });
    if (tile == board.tiles.end()) return false;
    if (!fits_board(board, row, col, tile->span_w, tile->span_h)) return false;
    if (!area_free(board.tiles, row, col, tile->span_w, tile->span_h, board.columns, tile_id)) {
        return false;
    }
    tile->row = row;
    tile->col = col;
    return true;
}

void normalize_tile_layout(TileLayout& layout) {
    layout.version = kLayoutVersion;
    QSet<QString> board_ids;
    for (auto& board : layout.boards) {
        board.id = board.id.trimmed().toLower();
        if (!is_hex32(board.id) || board_ids.contains(board.id)) {
            board.id = new_tile_board_id();
            while (board_ids.contains(board.id)) board.id = new_tile_board_id();
        }
        board_ids.insert(board.id);
        board.name = truncate_utf8(board.name.trimmed(),
                                   static_cast<int>(fennec::protocol::tile::MaxNameBytes));
        if (board.name.isEmpty()) board.name = QStringLiteral("未命名板");
        board.columns = std::clamp(board.columns, static_cast<int>(fennec::protocol::tile::MinColumns),
                                   static_cast<int>(fennec::protocol::tile::MaxColumns));
        if (board.tiles.size() > static_cast<int>(fennec::protocol::tile::MaxTilesPerBoard)) {
            board.tiles.resize(static_cast<int>(fennec::protocol::tile::MaxTilesPerBoard));
        }
        QSet<std::uint16_t> used_ids;
        for (auto& tile : board.tiles) {
            if (tile.id == 0 || used_ids.contains(tile.id)) {
                tile.id = assign_tile_id(used_ids);
            }
            used_ids.insert(tile.id);
            tile.label = truncate_utf8(tile.label,
                                       static_cast<int>(fennec::protocol::tile::MaxLabelBytes));
            tile.color_argb |= 0xFF000000u;
            tile.span_w =
                std::clamp(tile.span_w, 1,
                           std::min<int>(static_cast<int>(fennec::protocol::tile::MaxSpanW),
                                         board.columns));
            tile.span_h = std::clamp(tile.span_h, 1,
                                     static_cast<int>(fennec::protocol::tile::MaxSpanH));
            if (!valid_kind(tile.action.kind, kActionKinds)) {
                tile.action.kind = QStringLiteral("none");
            }
            tile.action.target = tile.action.target.trimmed();
            if (!valid_kind(tile.live.kind, kLiveKinds)) {
                tile.live.kind = QStringLiteral("none");
            }
            if (!valid_kind(tile.live.style, kLiveStyles)) {
                tile.live.style = QStringLiteral("icon");
            }
            tile.live.flags = std::clamp(tile.live.flags, 0, 255);
            tile.live.aux = std::clamp(tile.live.aux, 0, 255);
        }
        normalize_positions(board);
    }
    if (layout.boards.size() > static_cast<int>(fennec::protocol::tile::MaxBoards)) {
        layout.boards.resize(static_cast<int>(fennec::protocol::tile::MaxBoards));
    }
    const bool default_ok =
        !layout.default_board_id.isEmpty() &&
        std::any_of(layout.boards.cbegin(), layout.boards.cend(), [&](const TileBoard& board) {
            return board.id == layout.default_board_id.toLower();
        });
    if (!layout.boards.isEmpty() && !default_ok) {
        layout.default_board_id = layout.boards.first().id;
    } else if (layout.boards.isEmpty()) {
        layout.default_board_id.clear();
    } else {
        layout.default_board_id = layout.default_board_id.toLower();
    }
}

fennec::protocol::TileDocument build_tile_document(const TileLayout& layout) {
    fennec::protocol::TileDocument document;
    document.default_board_id = layout.default_board_id.toStdString();
    for (const auto& board : layout.boards) {
        fennec::protocol::TileBoardInfo info;
        info.id = board.id.toStdString();
        info.name = truncate_utf8(board.name, static_cast<int>(fennec::protocol::tile::MaxNameBytes))
                        .toStdString();
        info.columns = static_cast<std::uint8_t>(std::clamp(
            board.columns, static_cast<int>(fennec::protocol::tile::MinColumns),
            static_cast<int>(fennec::protocol::tile::MaxColumns)));
        for (const auto& tile : board.tiles) {
            fennec::protocol::TileInfo tile_info;
            tile_info.id = tile.id;
            tile_info.row = static_cast<std::uint8_t>(
                std::clamp(tile.row, 0, static_cast<int>(fennec::protocol::tile::MaxRow)));
            tile_info.col = static_cast<std::uint8_t>(
                std::clamp(tile.col, 0, static_cast<int>(info.columns) - 1));
            tile_info.span_w = static_cast<std::uint8_t>(
                std::clamp(tile.span_w, 1, std::min(3, static_cast<int>(info.columns))));
            tile_info.span_h = static_cast<std::uint8_t>(std::clamp(tile.span_h, 1, 2));
            tile_info.color_argb = tile.color_argb | 0xFF000000u;
            tile_info.icon_id = tile_icon_id(tile).toStdString();
            tile_info.label =
                truncate_utf8(tile.label, static_cast<int>(fennec::protocol::tile::MaxLabelBytes))
                    .toStdString();
            tile_info.live_kind = static_cast<std::uint8_t>(live_kind_value(tile.live.kind));
            tile_info.live_style = static_cast<std::uint8_t>(live_style_value(tile.live.style));
            tile_info.live_flags = static_cast<std::uint8_t>(tile.live.flags & 0xFF);
            tile_info.live_aux = static_cast<std::uint8_t>(tile.live.aux & 0xFF);
            info.tiles.push_back(std::move(tile_info));
        }
        document.boards.push_back(std::move(info));
    }
    return document;
}

TileLayoutStore::TileLayoutStore(QString path) : path_(std::move(path)) {}

TileLayoutStore TileLayoutStore::loadOrCreate(const QString& path, QString* error) {
    TileLayoutStore store(path);
    QFile file(path);
    if (!file.exists()) {
        store.layout_ = default_layout();
        QString write_error;
        if (!store.save(&write_error)) {
            if (error != nullptr) *error = write_error;
        }
        return store;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error = QStringLiteral("无法读取 tiles.json: %1").arg(file.errorString());
        store.layout_ = default_layout();
        return store;
    }
    QJsonParseError parse_error{};
    const auto document = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
        if (error != nullptr) {
            *error = QStringLiteral("tiles.json 解析失败: %1").arg(parse_error.errorString());
        }
        store.layout_ = default_layout();
        return store;
    }
    store.layout_ = parse_layout(document.object());
    if (store.layout_.version != kLayoutVersion) {
        if (error != nullptr) {
            *error = QStringLiteral("tiles.json version=%1（当前 %2，已按自由画布重建）")
                         .arg(store.layout_.version)
                         .arg(kLayoutVersion);
        }
    }
    normalize_tile_layout(store.layout_);
    return store;
}

void TileLayoutStore::set_layout(TileLayout layout) {
    normalize_tile_layout(layout);
    layout_ = std::move(layout);
}

bool TileLayoutStore::save(QString* error) {
    TileLayout next = layout_;
    normalize_tile_layout(next);
    ++next.revision;
    if (!write(next, error)) return false;
    layout_ = std::move(next);
    return true;
}

bool TileLayoutStore::save_draft(QString* error) {
    TileLayout next = layout_;
    normalize_tile_layout(next);
    if (!write(next, error)) return false;
    layout_ = std::move(next);
    return true;
}

bool TileLayoutStore::write(const TileLayout& layout, QString* error) {
    QJsonObject root = layout.raw;
    root.insert(QStringLiteral("version"), kLayoutVersion);
    root.insert(QStringLiteral("revision"), static_cast<double>(layout.revision));
    root.insert(QStringLiteral("defaultBoardId"), layout.default_board_id);
    QJsonArray boards;
    for (const auto& board : layout.boards) {
        QJsonObject board_object = board.raw;
        board_object.insert(QStringLiteral("id"), board.id);
        board_object.insert(QStringLiteral("name"), board.name);
        board_object.insert(QStringLiteral("columns"), board.columns);
        // doc v2：分组层退役；旧 groups 键在保存时清除。
        board_object.remove(QStringLiteral("groups"));
        QJsonArray tiles;
        for (const auto& tile : board.tiles) {
            QJsonObject tile_object = tile.raw;
            tile_object.insert(QStringLiteral("id"), static_cast<int>(tile.id));
            tile_object.insert(QStringLiteral("label"), tile.label);
            tile_object.insert(QStringLiteral("color"), color_json(tile.color_argb));
            tile_object.insert(QStringLiteral("row"), tile.row);
            tile_object.insert(QStringLiteral("col"), tile.col);
            QJsonObject span;
            span.insert(QStringLiteral("w"), tile.span_w);
            span.insert(QStringLiteral("h"), tile.span_h);
            tile_object.insert(QStringLiteral("span"), span);
            tile_object.insert(QStringLiteral("icon"), tile.icon);
            QJsonObject action = tile.action.raw;
            action.insert(QStringLiteral("kind"), tile.action.kind);
            action.insert(QStringLiteral("target"), tile.action.target);
            action.insert(QStringLiteral("args"), tile.action.args);
            tile_object.insert(QStringLiteral("action"), action);
            QJsonObject live = tile.live.raw;
            live.insert(QStringLiteral("kind"), tile.live.kind);
            live.insert(QStringLiteral("style"), tile.live.style);
            live.insert(QStringLiteral("flags"), tile.live.flags);
            live.insert(QStringLiteral("aux"), tile.live.aux);
            tile_object.insert(QStringLiteral("live"), live);
            tiles.append(tile_object);
        }
        board_object.insert(QStringLiteral("tiles"), tiles);
        boards.append(board_object);
    }
    root.insert(QStringLiteral("boards"), boards);
    const QFileInfo info(path_);
    QDir().mkpath(info.absolutePath());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error != nullptr) *error = QStringLiteral("无法写入 tiles.json: %1").arg(file.errorString());
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error != nullptr) *error = QStringLiteral("tiles.json 提交失败: %1").arg(file.errorString());
        return false;
    }
    return true;
}

}  // namespace fennec::domain