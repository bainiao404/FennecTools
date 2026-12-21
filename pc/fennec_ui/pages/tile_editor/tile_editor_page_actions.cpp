#include "tile_editor_page.h"

#include "tile_editor_common.h"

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

// 磁贴板/磁贴的增删改与系统文件/网址选择（实时回写草稿）。

void TileEditorPage::addBoard() {
    if (controller_ == nullptr) return;
    pushUndo();
    fennec::domain::TileBoard board;
    board.id = fennec::domain::new_tile_board_id();
    board.name = QStringLiteral("新磁贴板");
    board.columns = 4;
    draft_.boards.push_back(board);
    if (draft_.default_board_id.isEmpty()) draft_.default_board_id = board.id;
    selected_board_id_ = board.id;
    selected_tile_id_ = 0;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    showToast(QStringLiteral("已新建空磁贴板"));
}

void TileEditorPage::duplicateBoard() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    pushUndo();
    auto copy = *board;
    copy.id = fennec::domain::new_tile_board_id();
    copy.name = board->name + QStringLiteral(" 副本");
    draft_.boards.push_back(copy);
    selected_board_id_ = copy.id;
    selected_tile_id_ = 0;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    showToast(QStringLiteral("已复制为「%1」").arg(copy.name));
}

void TileEditorPage::deleteBoard() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    if (draft_.boards.size() <= 1) {
        showToast(QStringLiteral("至少保留一块磁贴板"));
        return;
    }
    if (QMessageBox::question(
            this, QStringLiteral("删除磁贴板"),
            QStringLiteral("删除磁贴板「%1」？其画布磁贴将一并删除。").arg(board->name)) !=
        QMessageBox::Yes) {
        return;
    }
    const QString board_id = board->id;
    const QString board_name = board->name;
    pushUndo();
    for (int i = 0; i < draft_.boards.size(); ++i) {
        if (draft_.boards[i].id == board_id) {
            draft_.boards.removeAt(i);
            break;
        }
    }
    if (draft_.default_board_id == board_id) {
        draft_.default_board_id = draft_.boards.first().id;
    }
    selected_board_id_ = draft_.boards.first().id;
    selected_tile_id_ = 0;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    showToast(QStringLiteral("已删除「%1」").arg(board_name), true);
}

void TileEditorPage::setDefaultBoard(bool is_default) {
    auto* board = currentBoard();
    if (board == nullptr) return;
    const bool already = draft_.default_board_id == board->id;
    if (is_default == already) return;
    if (!is_default) {
        QString other;
        for (const auto& candidate : draft_.boards) {
            if (candidate.id != board->id) {
                other = candidate.id;
                break;
            }
        }
        if (other.isEmpty()) {
            if (default_check_ != nullptr) {
                const QSignalBlocker blocker(default_check_);
                default_check_->setChecked(true);
            }
            showToast(QStringLiteral("至少保留一块默认板"));
            return;
        }
        pushUndo();
        draft_.default_board_id = other;
    } else {
        pushUndo();
        draft_.default_board_id = board->id;
    }
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::setColumns(int columns) {
    auto* board = currentBoard();
    if (board == nullptr || board->columns == columns) return;
    for (const auto& tile : board->tiles) {
        if (tile.col + tile.span_w > columns) {
            showToast(QStringLiteral("已有磁贴超出 %1 列，请先移动或删除右侧磁贴").arg(columns));
            return;
        }
    }
    pushUndo();
    board->columns = columns;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::deleteTile() {
    auto* board = currentBoard();
    auto* tile = currentTile();
    if (board == nullptr || tile == nullptr) return;
    const QString label = tile->label;
    pushUndo();
    for (int i = 0; i < board->tiles.size(); ++i) {
        if (board->tiles[i].id == tile->id) {
            board->tiles.removeAt(i);
            break;
        }
    }
    selected_tile_id_ = 0;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    showToast(QStringLiteral("已删除「%1」").arg(label), true);
}

void TileEditorPage::addTile(const fennec::domain::TileAction& action, const QString& label,
                             const QString& icon, QPoint slot) {
    auto* board = currentBoard();
    if (board == nullptr) {
        showToast(QStringLiteral("请先新建磁贴板"));
        return;
    }
    if (board->tiles.size() >= static_cast<int>(fennec::protocol::tile::MaxTilesPerBoard)) {
        showToast(QStringLiteral("本板磁贴已达上限（64）"));
        return;
    }
    if (slot.x() >= 0 && slot.y() >= 0) {
        if (!tile_area_free(*board, slot.y(), slot.x(), 1, 1)) {
            showToast(QStringLiteral("目标格已被占用"));
            return;
        }
    } else {
        slot = fennec::domain::first_free_slot(*board, 1, 1);
    }
    if (slot.x() < 0 || slot.y() < 0) {
        showToast(QStringLiteral("画布已无空位，请先扩大磁贴板或删除磁贴"));
        return;
    }
    pushUndo();
    fennec::domain::TileItem tile;
    tile.id = static_cast<std::uint16_t>(fennec::domain::next_tile_id(*board));
    tile.label = label;
    tile.color_argb = QColor(default_color(board->tiles.size())).rgb() | 0xFF000000u;
    tile.row = slot.y();
    tile.col = slot.x();
    tile.span_w = 1;
    tile.span_h = 1;
    tile.icon = icon;
    tile.action = action;
    board->tiles.push_back(tile);
    selected_tile_id_ = tile.id;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    showToast(QStringLiteral("已添加「%1」").arg(tile.label));
}

void TileEditorPage::addAppAt(const fennec::host::TileAppChoice& app, QPoint slot) {
    if (app.name.isEmpty() && app.identity.isEmpty()) return;
    fennec::domain::TileAction action;
    action.kind = QStringLiteral("app");
    action.target = app.identity;
    action.args = app.args;
    addTile(action, app.name, {}, slot);
    rememberRecentApp(app.identity);
}

void TileEditorPage::rememberRecentApp(const QString& identity) {
    if (identity.isEmpty()) return;
    recent_apps_.removeAll(identity);
    recent_apps_.prepend(identity);
    while (recent_apps_.size() > 8) recent_apps_.removeLast();
}

void TileEditorPage::addTemplate() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    if (!board->tiles.isEmpty()) {
        showToast(QStringLiteral("当前板已有磁贴，模板仅用于空板"));
        return;
    }
    struct Template {
        const char* label;
        const char* icon;
        std::uint32_t color;
        int row;
        int col;
        int w;
        int h;
        const char* kind;
        const char* target;
    };
    const Template items[] = {
        {"记事本", "note", 0xFF2F6FB2u, 0, 0, 1, 1, "app", "notepad.exe"},
        {"资源管理器", "folder", 0xFF0E8C7Fu, 0, 1, 2, 1, "path", "C:\\Windows"},
        {"计算器", "calculator", 0xFF7A5AA6u, 0, 3, 1, 1, "app", "calc.exe"},
        {"时钟", "clock", 0xFF3482FFu, 1, 0, 2, 2, "none", ""},
        {"GitHub", "link", 0xFFB7791Fu, 1, 2, 1, 1, "url", "https://github.com"},
        {"设置", "settings", 0xFF3B3F46u, 1, 3, 1, 1, "app", "ms-settings:"},
    };
    pushUndo();
    if (board->columns < 4) board->columns = 4;
    for (const auto& item : items) {
        fennec::domain::TileItem tile;
        tile.id = static_cast<std::uint16_t>(fennec::domain::next_tile_id(*board));
        tile.label = QString::fromUtf8(item.label);
        tile.icon = QString::fromUtf8(item.icon);
        tile.color_argb = item.color;
        tile.row = item.row;
        tile.col = item.col;
        tile.span_w = item.w;
        tile.span_h = item.h;
        tile.action.kind = QString::fromUtf8(item.kind);
        tile.action.target = QString::fromUtf8(item.target);
        board->tiles.push_back(tile);
    }
    selected_tile_id_ = board->tiles.first().id;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    showToast(QStringLiteral("已套用「常用工具」模板"));
}

void TileEditorPage::moveTile(std::uint16_t tile_id, int row, int col) {
    auto* board = currentBoard();
    if (board == nullptr) return;
    const fennec::domain::TileItem* found = nullptr;
    for (const auto& tile : board->tiles) {
        if (tile.id == tile_id) {
            found = &tile;
            break;
        }
    }
    if (found == nullptr) return;
    if (found->row == row && found->col == col) return;
    if (!tile_area_free(*board, row, col, found->span_w, found->span_h, tile_id)) {
        showToast(QStringLiteral("目标格已被占用或越界，磁贴未移动"));
        return;
    }
    pushUndo();
    if (!fennec::domain::move_tile_to(*board, tile_id, row, col)) {
        undo_.pop_back();
        refreshUndoUi();
        showToast(QStringLiteral("目标格已被占用或越界，磁贴未移动"));
        return;
    }
    selected_tile_id_ = tile_id;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::resizeTile(int span_w, int span_h) {
    auto* board = currentBoard();
    auto* tile = currentTile();
    if (board == nullptr || tile == nullptr) return;
    if (tile->span_w == span_w && tile->span_h == span_h) return;
    if (tile->col + span_w > board->columns) {
        showToast(QStringLiteral("该尺寸会超出磁贴板列数"));
        return;
    }
    if (!tile_area_free(*board, tile->row, tile->col, span_w, span_h, tile->id)) {
        showToast(QStringLiteral("该尺寸会与相邻磁贴重叠"));
        return;
    }
    pushUndo();
    tile->span_w = span_w;
    tile->span_h = span_h;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::setTileColor(std::uint32_t argb) {
    auto* tile = currentTile();
    if (tile == nullptr || tile->color_argb == (argb | 0xFF000000u)) return;
    pushUndo();
    tile->color_argb = argb | 0xFF000000u;
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::chooseFileTile(QPoint slot) {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择文件"));
    if (path.isEmpty()) return;
    fennec::domain::TileAction action;
    action.kind = QStringLiteral("path");
    action.target = QDir::toNativeSeparators(path);
    addTile(action, QFileInfo(path).completeBaseName(), {}, slot);
}

void TileEditorPage::chooseFolderTile(QPoint slot) {
    const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择文件夹"));
    if (path.isEmpty()) return;
    fennec::domain::TileAction action;
    action.kind = QStringLiteral("path");
    action.target = QDir::toNativeSeparators(path);
    addTile(action, QFileInfo(path).fileName(), {}, slot);
}

void TileEditorPage::chooseUrlTile() {
    bool ok = false;
    const QString text = QInputDialog::getText(this, QStringLiteral("打开网址"),
                                               QStringLiteral("URL（http/https）"), QLineEdit::Normal,
                                               QStringLiteral("https://"), &ok);
    if (!ok) return;
    const QUrl url(text.trimmed());
    if (!url.isValid() || url.host().isEmpty() ||
        (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))) {
        QMessageBox::warning(this, QStringLiteral("网址无效"),
                             QStringLiteral("仅支持 http/https 网址。"));
        return;
    }
    fennec::domain::TileAction action;
    action.kind = QStringLiteral("url");
    action.target = url.toString();
    addTile(action, url.host(), {}, pending_slot_);
}

void TileEditorPage::chooseIcon() {
    auto* tile = currentTile();
    if (tile == nullptr || controller_ == nullptr) return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择图标图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.svg)"));
    if (path.isEmpty()) return;
    const QString target_dir = QDir(controller_->configDir()).filePath(QStringLiteral("tile-assets"));
    QDir().mkpath(target_dir);
    const QString file_name = QFileInfo(path).fileName();
    QString target = QDir(target_dir).filePath(file_name);
    if (QFileInfo::exists(target)) {
        const QString stem = QFileInfo(file_name).completeBaseName();
        const QString suffix = QFileInfo(file_name).suffix();
        target = QDir(target_dir).filePath(
            QStringLiteral("%1-%2.%3").arg(stem).arg(QDateTime::currentMSecsSinceEpoch()).arg(suffix));
    }
    if (!QFile::copy(path, target)) {
        QMessageBox::warning(this, QStringLiteral("图标导入失败"), QStringLiteral("无法复制图标文件"));
        return;
    }
    pushUndo();
    tile->icon = QStringLiteral("asset:") + QFileInfo(target).fileName();
    markDirty();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}


}  // namespace fennec::ui
