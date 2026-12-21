#include "tile_editor_page.h"

#include <QAbstractButton>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <string>

#include "fennec/protocol/constants.h"
#include "components/widget_components.h"


namespace fennec::ui {

// 草稿装载、选中态、撤销栈入口与保存/提示（不依赖画布/面板私有控件实现）。

void TileEditorPage::loadDraft() {
    if (controller_ == nullptr) return;
    draft_ = controller_->tileLayout();
    base_revision_ = controller_->tileRevision();
    dirty_ = false;
    draft_saved_ = true;
    undo_.clear();
    redo_.clear();

    if (draft_.boards.isEmpty()) {
        selected_board_id_.clear();
        selected_tile_id_ = 0;
    } else {
        bool exists = false;
        for (const auto& board : draft_.boards) {
            if (board.id == selected_board_id_) exists = true;
        }
        if (!exists) selected_board_id_ = draft_.boards.first().id;
        const auto* board = currentBoard();
        bool tile_exists = false;
        if (board != nullptr) {
            for (const auto& tile : board->tiles) {
                if (tile.id == selected_tile_id_) tile_exists = true;
            }
        }
        if (!tile_exists) selected_tile_id_ = 0;
    }
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    refreshHeader();
}
void TileEditorPage::selectTile(std::uint16_t tile_id) {
    setSelection(selected_board_id_, tile_id);
}

fennec::domain::TileBoard* TileEditorPage::currentBoard() {
    for (auto& board : draft_.boards) {
        if (board.id == selected_board_id_) return &board;
    }
    return nullptr;
}

const fennec::domain::TileBoard* TileEditorPage::currentBoard() const {
    for (const auto& board : draft_.boards) {
        if (board.id == selected_board_id_) return &board;
    }
    return nullptr;
}

fennec::domain::TileItem* TileEditorPage::currentTile() {
    auto* board = currentBoard();
    if (board == nullptr || selected_tile_id_ == 0) return nullptr;
    for (auto& tile : board->tiles) {
        if (tile.id == selected_tile_id_) return &tile;
    }
    return nullptr;
}

const fennec::domain::TileItem* TileEditorPage::currentTile() const {
    const auto* board = currentBoard();
    if (board == nullptr || selected_tile_id_ == 0) return nullptr;
    for (const auto& tile : board->tiles) {
        if (tile.id == selected_tile_id_) return &tile;
    }
    return nullptr;
}

int TileEditorPage::boardIndex(const QString& board_id) const {
    for (int i = 0; i < draft_.boards.size(); ++i) {
        if (draft_.boards[i].id == board_id) return i;
    }
    return -1;
}

void TileEditorPage::saveDraftNow() {
    if (controller_ == nullptr || !dirty_) return;
    if (autosave_timer_ != nullptr) autosave_timer_->stop();
    QString error;
    if (!controller_->saveTileDraft(draft_, &error)) {
        showToast(error.isEmpty() ? QStringLiteral("草稿保存失败") : error);
        return;
    }
    draft_saved_ = true;
    refreshDirtyUi();
}

void TileEditorPage::publish() {
    if (controller_ == nullptr) return;
    if (autosave_timer_ != nullptr) autosave_timer_->stop();
    QString error;
    if (!controller_->saveTileLayout(draft_, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             error.isEmpty() ? QStringLiteral("tiles.json 写入失败") : error);
        return;
    }
    dirty_ = false;
    draft_saved_ = true;
    base_revision_ = controller_->tileRevision();
    draft_ = controller_->tileLayout();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    refreshHeader();
    showToast(QStringLiteral("已保存 revision %1 · 手机在线时立即同步").arg(base_revision_));
}

void TileEditorPage::showToast(const QString& text, bool with_undo) {
    if (toast_ == nullptr) return;
    toast_text_->setText(text);
    const bool show_undo = with_undo && !undo_.empty();
    toast_action_->setVisible(show_undo);
    toast_->adjustSize();
    updateToastGeometry();
    toast_->show();
    toast_->raise();
    if (toast_timer_ != nullptr) toast_timer_->start();
}


}  // namespace fennec::ui
