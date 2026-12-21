// PC-side tile-board authoring model + tiles.json persistence (protocol v2.2, doc v2).
//
// 0.42.0 起磁贴板采用**自由画布 + 网格吸附**：板是扁平磁贴列表，每个 tile 持久化其
// 拖放吸附后的 row/col/span（无分组/组标题）。手机收到的 TILE_SYNC 文档是 PC 端权威
// 坐标；action targets（绝对路径/AUMID/URL）只留在 PC，绝不进入文档。
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QPoint>
#include <QString>
#include <QVector>

#include <cstdint>

#include "fennec/protocol/tile_document.h"

namespace fennec::domain {

// Action kinds (PC-only): "none" | "app" | "path" | "url".
struct TileAction {
    QString kind = QStringLiteral("none");
    QString target;  // exe/AUMID identity, absolute file/folder path, or http(s) URL
    QString args;    // optional app arguments (desktop apps)
    QJsonObject raw;
};

// Live tile descriptor (v2.3 populates non-"none" kinds; v2.2 only writes "none").
struct TileLive {
    QString kind = QStringLiteral("none");   // none|clock|app|stats|media|weather
    QString style = QStringLiteral("icon");  // icon|big|progress|media|badge
    int flags = 0;
    int aux = 0;
    QJsonObject raw;
};

struct TileItem {
    std::uint16_t id = 0;
    QString label;
    std::uint32_t color_argb = 0xFF0078D4u;
    // 自由画布绝对网格坐标（持久化；PC 拖放吸附后写入）。
    int row = 0;
    int col = 0;
    int span_w = 1;
    int span_h = 1;
    QString icon;  // empty = auto (action/live based); otherwise source descriptor
    TileAction action;
    TileLive live;
    QJsonObject raw;
};

struct TileBoard {
    QString id;  // 32 lowercase hex
    QString name;
    int columns = 4;
    QVector<TileItem> tiles;
    QJsonObject raw;
};

struct TileLayout {
    int version = 1;
    std::uint32_t revision = 0;
    QString default_board_id;  // empty = no default
    QVector<TileBoard> boards;
    QJsonObject raw;
};

QString new_tile_board_id();
int next_tile_id(const TileBoard& board);

// Stable icon cache key/source for a tile (MD5(source) is the 32-hex wire iconId).
QString tile_icon_source(const TileItem& tile);
QString tile_icon_id(const TileItem& tile);

// Grid helpers (columns 2..6, row<=63, spans 1..3 x 1..2). Rects are half-open.
bool tile_area_free(const TileBoard& board, int row, int col, int span_w, int span_h,
                    std::uint16_t ignore_tile_id = 0);
QPoint first_free_slot(const TileBoard& board, int span_w, int span_h);
// 将 tile 移动到吸附格；越界/重叠返回 false（不修改 board）。
bool move_tile_to(TileBoard& board, std::uint16_t tile_id, int row, int col);

// Wire document construction from the persisted absolute positions.
fennec::protocol::TileDocument build_tile_document(const TileLayout& layout);

// Sanitizes malformed/imported data in place (ids/limits/UTF-8 lengths/enums/overlaps).
void normalize_tile_layout(TileLayout& layout);

// tiles.json store: loadOrCreate() creates a default board when the file is missing;
// save() normalizes, bumps revision, and writes atomically (QSaveFile).
class TileLayoutStore {
public:
    explicit TileLayoutStore(QString path);

    static TileLayoutStore loadOrCreate(const QString& path, QString* error = nullptr);

    [[nodiscard]] const TileLayout& layout() const noexcept { return layout_; }
    [[nodiscard]] TileLayout& mutable_layout() noexcept { return layout_; }
    void set_layout(TileLayout layout);

    // Bumps revision and writes. On failure the in-memory layout is unchanged.
    bool save(QString* error = nullptr);

    // 0.47.0 draft autosave: writes normalized layout without bumping revision and
    // without making it visible to sessions. Publish still goes through save().
    bool save_draft(QString* error = nullptr);

    [[nodiscard]] QString path() const { return path_; }
    [[nodiscard]] std::uint32_t revision() const noexcept { return layout_.revision; }
    [[nodiscard]] fennec::protocol::TileDocument document() const {
        return build_tile_document(layout_);
    }

private:
    bool write(const TileLayout& layout, QString* error);
    QString path_;
    TileLayout layout_;
};

}  // namespace fennec::domain