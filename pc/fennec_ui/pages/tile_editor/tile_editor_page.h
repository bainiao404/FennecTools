// PC tile-board editor (0.47.0 UX rework): board rail with live thumbnails, dark
// WYSIWYG canvas, palette with search/drag, selection-aware inspector, undo/redo,
// draft autosave and explicit publish. No protocol change; the TILE_SYNC document
// remains protocol v2.2 (doc v2).
#pragma once

#include <QPoint>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <cstdint>
#include <vector>

#include "fennec/domain/tiles/tile_layout.h"
#include "fennec/host/tiles/tile_controller.h"

class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace fennec::ui {

class TileCanvas;
class TilePalette;
class TilePreviewWidget;
class TileThumbWidget;

class TileEditorPage : public QWidget {
    Q_OBJECT

public:
    explicit TileEditorPage(fennec::host::TileController* controller, QWidget* parent = nullptr);
    ~TileEditorPage() override;

    // Called when the page becomes visible / controller changed.
    void refresh();
    [[nodiscard]] bool isDirty() const noexcept { return dirty_; }
    void setDarkTheme(bool dark);
    // Persist the pending draft before the window closes (autosave timer may not fire).
    void flushDraft();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Snapshot {
        fennec::domain::TileLayout layout;
        QString board_id;
        std::uint16_t tile_id = 0;
    };

    void buildUi();
    void setupShortcuts();
    void buildPageHeader(QWidget* root);
    void buildBoardRail(QWidget* root);
    void buildCanvas(QWidget* root);
    void buildInspector(QWidget* root);
    void buildTileInspector();
    void buildBoardInspector();
    void buildPalette();
    void buildEmptyPanel();
    void buildToast();
    void applyPageStyle();

    void loadDraft();
    void rebuildBoards();
    void rebuildCanvas();
    void rebuildInspector();
    void refreshHeader();
    void refreshDirtyUi();
    void refreshUndoUi();
    void refreshActionControls();
    void refreshInspectorIcon();

    [[nodiscard]] fennec::domain::TileBoard* currentBoard();
    [[nodiscard]] const fennec::domain::TileBoard* currentBoard() const;
    [[nodiscard]] fennec::domain::TileItem* currentTile();
    [[nodiscard]] const fennec::domain::TileItem* currentTile() const;
    [[nodiscard]] int boardIndex(const QString& board_id) const;
    void setSelection(const QString& board_id, std::uint16_t tile_id);
    void selectTile(std::uint16_t tile_id);

    void pushUndo();
    void undo();
    void redo();
    void restore(const Snapshot& snapshot);
    void snapshotTextEdit();

    void markDirty(bool from_text = false);
    void scheduleAutosave();
    void saveDraftNow();
    void publish();
    void showToast(const QString& text, bool with_undo = false);

    void addBoard();
    void duplicateBoard();
    void deleteBoard();
    void setDefaultBoard(bool is_default);
    void setColumns(int columns);
    void deleteTile();
    void addTile(const fennec::domain::TileAction& action, const QString& label,
                 const QString& icon = {}, QPoint slot = QPoint(-1, -1));
    void addTemplate();
    void moveTile(std::uint16_t tile_id, int row, int col);
    void resizeTile(int span_w, int span_h);
    void setTileColor(std::uint32_t argb);
    void setActionKind(const QString& kind);
    void chooseFileTile(QPoint slot = QPoint(-1, -1));
    void chooseFolderTile(QPoint slot = QPoint(-1, -1));
    void chooseUrlTile();
    void chooseIcon();

    void openPalette(QPoint slot = QPoint(-1, -1));
    void closePalette();
    void addAppAt(const fennec::host::TileAppChoice& app, QPoint slot);
    void rememberRecentApp(const QString& identity);

    void updatePaletteRows();
    void updatePaletteGeometry();
    void updateEmptyPanelGeometry();
    void updateToastGeometry();

    fennec::host::TileController* controller_ = nullptr;
    fennec::domain::TileLayout draft_;
    std::uint32_t base_revision_ = 0;
    bool dirty_ = false;
    bool draft_saved_ = true;
    bool dark_ = false;
    bool text_snapshot_open_ = false;
    bool apps_loaded_ = false;
    bool palette_is_open_ = false;
    QString selected_board_id_;
    std::uint16_t selected_tile_id_ = 0;
    QPoint pending_slot_{-1, -1};
    QVector<fennec::host::TileAppChoice> apps_;
    QStringList recent_apps_;
    std::vector<Snapshot> undo_;
    std::vector<Snapshot> redo_;

    QListWidget* board_list_ = nullptr;
    QLabel* board_count_label_ = nullptr;
    QPushButton* new_board_button_ = nullptr;

    QFrame* canvas_card_ = nullptr;
    QToolButton* add_button_ = nullptr;
    QToolButton* undo_button_ = nullptr;
    QToolButton* redo_button_ = nullptr;
    QToolButton* grid_button_ = nullptr;
    QLabel* zoom_label_ = nullptr;
    QLabel* toolbar_state_label_ = nullptr;
    QLabel* status_label_ = nullptr;
    QLabel* canvas_meta_label_ = nullptr;
    QPushButton* save_button_ = nullptr;
    TileCanvas* canvas_ = nullptr;

    QFrame* palette_ = nullptr;
    TilePalette* palette_widget_ = nullptr;
    QFrame* empty_panel_ = nullptr;
    QLabel* empty_title_ = nullptr;
    QPushButton* empty_add_button_ = nullptr;
    QPushButton* empty_template_button_ = nullptr;

    QFrame* inspector_card_ = nullptr;
    QStackedWidget* inspector_stack_ = nullptr;
    QWidget* board_page_ = nullptr;
    QWidget* tile_page_ = nullptr;
    TileThumbWidget* board_thumb_ = nullptr;
    QLineEdit* board_name_edit_ = nullptr;
    QWidget* columns_segment_ = nullptr;
    QCheckBox* default_check_ = nullptr;
    QLabel* board_stats_[4] = {};
    QPushButton* delete_board_button_ = nullptr;

    TilePreviewWidget* tile_preview_ = nullptr;
    QLabel* tile_pos_label_ = nullptr;
    QLineEdit* label_edit_ = nullptr;
    QWidget* size_segment_ = nullptr;
    QVector<QPushButton*> swatches_;
    QLabel* icon_preview_ = nullptr;
    QLabel* icon_source_ = nullptr;
    QPushButton* icon_button_ = nullptr;
    QWidget* action_segment_ = nullptr;
    QLineEdit* target_edit_ = nullptr;
    QPushButton* browse_button_ = nullptr;
    QPushButton* test_button_ = nullptr;
    QLabel* live_teaser_ = nullptr;
    QPushButton* delete_tile_button_ = nullptr;

    QFrame* toast_ = nullptr;
    QLabel* toast_text_ = nullptr;
    QPushButton* toast_action_ = nullptr;
    QTimer* toast_timer_ = nullptr;
    QTimer* autosave_timer_ = nullptr;
};

}  // namespace fennec::ui