// PC tile-board editor page (0.42.0): multi-board list + free canvas with grid snapping +
// per-tile inspector. 无分组：磁贴拖放到任意吸附格，位置持久化。Edits an in-memory
// draft; "保存并下发" persists tiles.json and pushes TILE_SYNC through TileController.
#pragma once

#include <QWidget>

#include <cstdint>
#include <functional>

#include "st/domain/tiles/tile_layout.h"

class QListWidget;
class QSpinBox;
class QLineEdit;
class QComboBox;
class QPushButton;
class QLabel;
class QToolButton;

namespace st::host {
class TileController;
}

namespace st::ui {

class TileCanvas;

class TileEditorPage : public QWidget {
    Q_OBJECT

public:
    explicit TileEditorPage(st::host::TileController* controller, QWidget* parent = nullptr);

    // Called when the page becomes visible / controller tilesChanged.
    void refresh();
    [[nodiscard]] bool isDirty() const noexcept { return dirty_; }

private:
    struct Selection {
        int board = -1;
        int tile = -1;  // index inside board.tiles
    };

    void buildUi();
    void loadDraft();
    void rebuildBoards();
    void rebuildCanvas();
    void rebuildInspector();
    void setSelection(int board, int tile);
    void markDirty();
    void saveDraft();
    void addTileToBoard(const st::domain::TileAction& action, const QString& label,
                        const QString& icon = {});
    void moveTileToBoard(int board, std::uint16_t tile_id, int row, int col);
    void deleteSelectedTile();
    void deleteSelectedBoard();
    void duplicateSelectedBoard();
    void renameSelectedBoard();
    void setDefaultBoard();
    void updateSelectedTile(const std::function<void(st::domain::TileItem&)>& transform);
    [[nodiscard]] st::domain::TileBoard* currentBoard();
    [[nodiscard]] st::domain::TileItem* currentTile();
    void updateTileIcon(QToolButton* button, const st::domain::TileItem& tile);
    void chooseAppTile();
    void chooseFileTile();
    void chooseFolderTile();
    void chooseUrlTile();
    void chooseIcon();

    st::host::TileController* controller_ = nullptr;
    st::domain::TileLayout draft_;
    std::uint32_t base_revision_ = 0;
    bool dirty_ = false;
    Selection selection_;

    QListWidget* boardList_ = nullptr;
    QSpinBox* columnsSpin_ = nullptr;
    QLabel* boardMeta_ = nullptr;
    TileCanvas* canvas_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* saveButton_ = nullptr;
    QLineEdit* labelEdit_ = nullptr;
    QComboBox* sizeCombo_ = nullptr;
    QPushButton* colorButton_ = nullptr;
    QComboBox* actionKind_ = nullptr;
    QLineEdit* targetEdit_ = nullptr;
    QPushButton* browseButton_ = nullptr;
    QLineEdit* iconEdit_ = nullptr;
    QPushButton* iconButton_ = nullptr;
    QLabel* tileMeta_ = nullptr;
    QPushButton* deleteTileButton_ = nullptr;
};

}  // namespace st::ui