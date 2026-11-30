#include "tile_editor_page.h"

#include <QApplication>
#include <QColorDialog>
#include <QDateTime>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QIcon>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSize>
#include <QSpinBox>
#include <QStyleOption>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

#include "st/domain/tiles/tile_layout.h"
#include "st/host/app_controller.h"
#include "st/protocol/constants.h"

namespace st::ui {
namespace {

constexpr int kCell = 74;
constexpr int kGap = 8;
constexpr int kPadding = 16;
constexpr int kMinRows = 8;
constexpr const char* kTileMime = "application/x-simpletouch-tile";

QString color_css(std::uint32_t argb) {
    const auto color = QColor::fromRgba(argb);
    return color.name(QColor::HexRgb);
}

QString contrast_css(std::uint32_t argb) {
    const auto color = QColor::fromRgba(argb);
    return color.lightness() > 160 ? QStringLiteral("#1A1A1A") : QStringLiteral("#FFFFFF");
}

QString default_color(int index) {
    static const std::uint32_t kColors[] = {
        0xFF0078D4u, 0xFF8764B8u, 0xFF00B294u, 0xFFFF9F0Au,
        0xFFE3008Cu, 0xFF4C4A48u, 0xFF744DA9u, 0xFF018574u,
    };
    return color_css(kColors[index % (sizeof(kColors) / sizeof(kColors[0]))]);
}

QString tile_size_label(int span_w, int span_h) {
    if (span_w == 2 && span_h == 2) return QStringLiteral("2×2");
    if (span_w == 2) return QStringLiteral("2×1");
    if (span_h == 2) return QStringLiteral("1×2");
    return QStringLiteral("1×1");
}

}  // namespace

class TileButton final : public QToolButton {
    Q_OBJECT

public:
    TileButton(int board, int tile, std::uint16_t tile_id, QWidget* parent)
        : QToolButton(parent), board_(board), tile_(tile), tile_id_(tile_id) {
        setCursor(Qt::PointingHandCursor);
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        setIconSize(QSize(30, 30));
        setAutoRaise(false);
    }

    void set_selected(bool selected) {
        selected_ = selected;
        update_style();
    }

    void update_style() {
        const auto border = selected_ ? QStringLiteral("#3482FF") : QStringLiteral("rgba(255,255,255,40)");
        setStyleSheet(QStringLiteral(
                          "QToolButton { background-color: %1; color: %2; border: 2px solid %3; "
                          "border-radius: 6px; padding: 2px; font-size: 11px; }"
                          "QToolButton:hover { border-color: #3482FF; }")
                          .arg(color_css(color_), contrast_css(color_), border));
    }

    void set_color(std::uint32_t color) {
        color_ = color;
        update_style();
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) press_pos_ = event->position().toPoint();
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if ((event->buttons() & Qt::LeftButton) == 0) {
            QToolButton::mouseMoveEvent(event);
            return;
        }
        if ((event->position().toPoint() - press_pos_).manhattanLength() <
            QApplication::startDragDistance()) {
            return;
        }
        auto* drag = new QDrag(this);
        auto* mime = new QMimeData();
        mime->setData(kTileMime,
                      QStringLiteral("%1:%2").arg(board_).arg(tile_id_).toUtf8());
        drag->setMimeData(mime);
        drag->setPixmap(grab());
        drag->exec(Qt::MoveAction);
    }

private:
    int board_ = -1;
    int tile_ = -1;
    std::uint16_t tile_id_ = 0;
    bool selected_ = false;
    std::uint32_t color_ = 0xFF0078D4u;
    QPoint press_pos_;
};

class TileCanvas final : public QWidget {
    Q_OBJECT

public:
    using IconResolver = std::function<void(QToolButton*, const st::domain::TileItem&)>;

    explicit TileCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setAcceptDrops(true);
        setMouseTracking(true);
        setObjectName(QStringLiteral("tileCanvas"));
    }

    void set_board(const st::domain::TileBoard& board, int board_index, int selected_tile,
                   const IconResolver& resolver) {
        QWidget::setUpdatesEnabled(false);
        for (auto* child : findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
            delete child;
        }
        board_ = board;
        board_index_ = board_index;
        columns_ = std::clamp(board.columns, 2, 6);
        rows_ = kMinRows;
        for (const auto& tile : board.tiles) {
            rows_ = std::max(rows_, tile.row + tile.span_h);
        }
        hover_row_ = -1;
        hover_col_ = -1;
        hover_valid_ = false;

        for (int ti = 0; ti < board.tiles.size(); ++ti) {
            const auto& tile = board.tiles[ti];
            auto* button = new TileButton(board_index, ti, tile.id, this);
            button->setText(tile.label.isEmpty() ? QStringLiteral("磁贴") : tile.label);
            button->set_color(tile.color_argb);
            button->set_selected(ti == selected_tile);
            button->setGeometry(kPadding + tile.col * (kCell + kGap),
                                kPadding + tile.row * (kCell + kGap),
                                kCell * tile.span_w + kGap * (tile.span_w - 1),
                                kCell * tile.span_h + kGap * (tile.span_h - 1));
            button->show();
            connect(button, &QToolButton::clicked, this, [this, board_index, ti]() {
                emit tileSelected(board_index, ti);
            });
            if (resolver) resolver(button, tile);
        }
        const int width = kPadding * 2 + columns_ * (kCell + kGap) - kGap;
        const int height = kPadding * 2 + rows_ * (kCell + kGap) - kGap;
        setMinimumSize(width, height);
        resize(width, height);
        QWidget::setUpdatesEnabled(true);
        update();
    }

signals:
    void tileSelected(int board, int tile);
    void tileMoved(int board, int tile_id, int row, int col);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData()->hasFormat(kTileMime)) event->acceptProposedAction();
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (!event->mimeData()->hasFormat(kTileMime)) return;
        int board = -1;
        int tile_id = 0;
        if (!parse_mime(event->mimeData(), &board, &tile_id) || board != board_index_) return;
        const auto cell = cell_at(event->position().toPoint());
        hover_row_ = cell.y();
        hover_col_ = cell.x();
        hover_valid_ = cell.y() >= 0 && drop_valid(tile_id, cell.y(), cell.x());
        update();
        if (hover_valid_) event->acceptProposedAction();
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        Q_UNUSED(event);
        hover_row_ = -1;
        hover_col_ = -1;
        hover_valid_ = false;
        update();
    }

    void dropEvent(QDropEvent* event) override {
        int board = -1;
        int tile_id = 0;
        const bool parsed = parse_mime(event->mimeData(), &board, &tile_id);
        const auto cell = cell_at(event->position().toPoint());
        hover_row_ = -1;
        hover_col_ = -1;
        hover_valid_ = false;
        update();
        if (!parsed || board != board_index_) return;
        if (cell.y() < 0 || !drop_valid(tile_id, cell.y(), cell.x())) return;
        const auto* tile = find_tile(static_cast<std::uint16_t>(tile_id));
        if (tile != nullptr && tile->row == cell.y() && tile->col == cell.x()) return;
        emit tileMoved(board, tile_id, cell.y(), cell.x());
        event->acceptProposedAction();
    }

    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF grid(kPadding - 4, kPadding - 4,
                          columns_ * (kCell + kGap) - kGap + 8,
                          rows_ * (kCell + kGap) - kGap + 8);
        painter.setPen(QPen(QColor(0, 0, 0, 22), 1));
        painter.setBrush(QColor(0, 0, 0, 5));
        painter.drawRoundedRect(grid, 8, 8);
        // 网格吸附参考线（单元格边界画在 gap 中线）
        painter.setPen(QPen(QColor(0, 0, 0, 18), 1));
        for (int c = 1; c < columns_; ++c) {
            const int x = kPadding + c * (kCell + kGap) - kGap / 2;
            painter.drawLine(x, kPadding, x, height() - kPadding);
        }
        for (int r = 1; r < rows_; ++r) {
            const int y = kPadding + r * (kCell + kGap) - kGap / 2;
            painter.drawLine(kPadding, y, width() - kPadding, y);
        }
        if (hover_row_ >= 0 && hover_col_ >= 0) {
            const auto* tile = find_tile(static_cast<std::uint16_t>(drop_tile_id_));
            const int span_w = tile != nullptr ? tile->span_w : 1;
            const int span_h = tile != nullptr ? tile->span_h : 1;
            const QRectF highlight(kPadding + hover_col_ * (kCell + kGap),
                                   kPadding + hover_row_ * (kCell + kGap),
                                   kCell * span_w + kGap * (span_w - 1),
                                   kCell * span_h + kGap * (span_h - 1));
            const QColor tint = hover_valid_ ? QColor(52, 130, 255, 48)
                                              : QColor(235, 59, 48, 48);
            painter.setPen(QPen(hover_valid_ ? QColor("#3482FF") : QColor("#EB3B30"), 2,
                                Qt::DashLine));
            painter.setBrush(tint);
            painter.drawRoundedRect(highlight.adjusted(1, 1, -1, -1), 8, 8);
        }
    }

private:
    bool parse_mime(const QMimeData* mime, int* board, int* tile_id) {
        if (mime == nullptr || !mime->hasFormat(kTileMime)) return false;
        const auto parts = QString::fromUtf8(mime->data(kTileMime)).split(QLatin1Char(':'));
        if (parts.size() != 2) return false;
        bool ok = false;
        *board = parts[0].toInt(&ok);
        if (!ok) return false;
        *tile_id = parts[1].toInt(&ok);
        if (!ok || *tile_id <= 0) return false;
        drop_tile_id_ = *tile_id;
        return true;
    }

    QPoint cell_at(const QPoint& pos) const {
        if (pos.x() < kPadding || pos.y() < kPadding) return QPoint(-1, -1);
        const int col = (pos.x() - kPadding) / (kCell + kGap);
        const int row = (pos.y() - kPadding) / (kCell + kGap);
        if (col < 0 || col >= columns_ || row < 0 || row >= rows_) return QPoint(-1, -1);
        return QPoint(col, row);
    }

    const st::domain::TileItem* find_tile(std::uint16_t id) const {
        for (const auto& tile : board_.tiles) {
            if (tile.id == id) return &tile;
        }
        return nullptr;
    }

    bool drop_valid(int tile_id, int row, int col) {
        const auto* tile = find_tile(static_cast<std::uint16_t>(tile_id));
        if (tile == nullptr) return false;
        return st::domain::tile_area_free(board_, row, col, tile->span_w, tile->span_h,
                                          static_cast<std::uint16_t>(tile_id));
    }

    st::domain::TileBoard board_;
    int board_index_ = -1;
    int columns_ = 4;
    int rows_ = kMinRows;
    int hover_row_ = -1;
    int hover_col_ = -1;
    bool hover_valid_ = false;
    int drop_tile_id_ = 0;
};

TileEditorPage::TileEditorPage(st::host::AppController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setObjectName(QStringLiteral("page-5"));
    buildUi();
    if (controller_ == nullptr) {
        setEnabled(false);
        if (statusLabel_ != nullptr) statusLabel_->setText(QStringLiteral("Phase-0 Gate 模式（无控制器）"));
    } else {
        connect(controller_, &st::host::AppController::tilesChanged, this, [this]() {
            if (!dirty_) refresh();
        });
        refresh();
    }
}

void TileEditorPage::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(22, 18, 22, 18);
    root->setSpacing(12);

    auto* title = new QLabel(QStringLiteral("磁贴"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    root->addWidget(title);
    auto* subtitle = new QLabel(
        QStringLiteral("PC 端编辑 Win10 式磁贴画布：磁贴可拖放到任意网格位置并自动吸附，"
                       "空格保留；磁贴内容、尺寸、图标与动作在此配置，手机只负责绑定、展示与点按。"),
        this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(subtitle);

    auto* body = new QHBoxLayout();
    body->setSpacing(14);
    root->addLayout(body, 1);

    // ---- Left: boards ----
    auto* left = new QFrame(this);
    left->setObjectName(QStringLiteral("tileCard"));
    left->setFixedWidth(232);
    auto* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(12, 12, 12, 12);
    left_layout->setSpacing(8);
    auto* board_title = new QLabel(QStringLiteral("磁贴板"), left);
    board_title->setObjectName(QStringLiteral("rowTitle"));
    left_layout->addWidget(board_title);
    boardList_ = new QListWidget(left);
    boardList_->setObjectName(QStringLiteral("tileBoardList"));
    boardList_->setAccessibleName(QStringLiteral("磁贴板列表"));
    left_layout->addWidget(boardList_, 1);
    auto* board_buttons = new QHBoxLayout();
    auto* new_board = new QPushButton(QStringLiteral("新建"), left);
    new_board->setObjectName(QStringLiteral("tileNewBoard"));
    auto* dup_board = new QPushButton(QStringLiteral("复制"), left);
    auto* del_board = new QPushButton(QStringLiteral("删除"), left);
    board_buttons->addWidget(new_board);
    board_buttons->addWidget(dup_board);
    board_buttons->addWidget(del_board);
    left_layout->addLayout(board_buttons);
    auto* rename_board = new QPushButton(QStringLiteral("重命名"), left);
    auto* default_board = new QPushButton(QStringLiteral("设为默认板"), left);
    left_layout->addWidget(rename_board);
    left_layout->addWidget(default_board);
    auto* columns_row = new QHBoxLayout();
    columns_row->addWidget(new QLabel(QStringLiteral("列数"), left));
    columnsSpin_ = new QSpinBox(left);
    columnsSpin_->setRange(2, 6);
    columnsSpin_->setAccessibleName(QStringLiteral("磁贴板列数"));
    columns_row->addWidget(columnsSpin_, 1);
    left_layout->addLayout(columns_row);
    boardMeta_ = new QLabel(left);
    boardMeta_->setObjectName(QStringLiteral("rowSub"));
    boardMeta_->setWordWrap(true);
    left_layout->addWidget(boardMeta_);
    body->addWidget(left);

    // ---- Center: canvas ----
    auto* center = new QFrame(this);
    center->setObjectName(QStringLiteral("tileCard"));
    auto* center_layout = new QVBoxLayout(center);
    center_layout->setContentsMargins(12, 12, 12, 12);
    center_layout->setSpacing(8);
    auto* toolbar = new QHBoxLayout();
    auto* add_tile = new QToolButton(center);
    add_tile->setText(QStringLiteral("＋ 磁贴"));
    add_tile->setPopupMode(QToolButton::InstantPopup);
    auto* add_menu = new QMenu(add_tile);
    add_menu->addAction(QStringLiteral("应用…"), this, &TileEditorPage::chooseAppTile);
    add_menu->addAction(QStringLiteral("文件…"), this, &TileEditorPage::chooseFileTile);
    add_menu->addAction(QStringLiteral("文件夹…"), this, &TileEditorPage::chooseFolderTile);
    add_menu->addAction(QStringLiteral("网址…"), this, &TileEditorPage::chooseUrlTile);
    add_menu->addAction(QStringLiteral("空白磁贴"), this, [this]() {
        addTileToBoard(st::domain::TileAction{}, QStringLiteral("磁贴"));
    });
    add_tile->setMenu(add_menu);
    add_tile->setObjectName(QStringLiteral("tileAddButton"));
    toolbar->addWidget(add_tile);
    toolbar->addStretch();
    statusLabel_ = new QLabel(center);
    statusLabel_->setObjectName(QStringLiteral("rowSub"));
    toolbar->addWidget(statusLabel_);
    saveButton_ = new QPushButton(QStringLiteral("保存并下发"), center);
    saveButton_->setObjectName(QStringLiteral("tileSaveButton"));
    saveButton_->setAccessibleName(QStringLiteral("保存并下发磁贴板"));
    connect(saveButton_, &QPushButton::clicked, this, &TileEditorPage::saveDraft);
    toolbar->addWidget(saveButton_);
    center_layout->addLayout(toolbar);

    auto* scroll = new QScrollArea(center);
    scroll->setObjectName(QStringLiteral("tileCanvasScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    canvas_ = new TileCanvas(scroll);
    scroll->setWidget(canvas_);
    center_layout->addWidget(scroll, 1);
    connect(canvas_, &TileCanvas::tileSelected, this, &TileEditorPage::setSelection);
    connect(canvas_, &TileCanvas::tileMoved, this,
            [this](int board, int tile_id, int row, int col) {
                moveTileToBoard(board, static_cast<std::uint16_t>(tile_id), row, col);
            });
    body->addWidget(center, 1);

    // ---- Right: inspector ----
    auto* right = new QFrame(this);
    right->setObjectName(QStringLiteral("tileCard"));
    right->setFixedWidth(292);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(12, 12, 12, 12);
    right_layout->setSpacing(8);
    auto* inspector_title = new QLabel(QStringLiteral("磁贴属性"), right);
    inspector_title->setObjectName(QStringLiteral("rowTitle"));
    right_layout->addWidget(inspector_title);
    labelEdit_ = new QLineEdit(right);
    labelEdit_->setAccessibleName(QStringLiteral("磁贴标题"));
    labelEdit_->setPlaceholderText(QStringLiteral("磁贴标题"));
    right_layout->addWidget(labelEdit_);
    sizeCombo_ = new QComboBox(right);
    sizeCombo_->addItem(QStringLiteral("1×1"), QSize(1, 1));
    sizeCombo_->addItem(QStringLiteral("2×1"), QSize(2, 1));
    sizeCombo_->addItem(QStringLiteral("1×2"), QSize(1, 2));
    sizeCombo_->addItem(QStringLiteral("2×2"), QSize(2, 2));
    right_layout->addWidget(sizeCombo_);
    colorButton_ = new QPushButton(QStringLiteral("背景颜色…"), right);
    right_layout->addWidget(colorButton_);
    actionKind_ = new QComboBox(right);
    actionKind_->addItem(QStringLiteral("无动作"), QStringLiteral("none"));
    actionKind_->addItem(QStringLiteral("启动应用/激活窗口"), QStringLiteral("app"));
    actionKind_->addItem(QStringLiteral("打开文件/文件夹"), QStringLiteral("path"));
    actionKind_->addItem(QStringLiteral("打开网址"), QStringLiteral("url"));
    right_layout->addWidget(actionKind_);
    targetEdit_ = new QLineEdit(right);
    targetEdit_->setPlaceholderText(QStringLiteral("目标（应用路径 / 文件路径 / URL）"));
    right_layout->addWidget(targetEdit_);
    browseButton_ = new QPushButton(QStringLiteral("浏览目标…"), right);
    right_layout->addWidget(browseButton_);
    iconEdit_ = new QLineEdit(right);
    iconEdit_->setPlaceholderText(QStringLiteral("图标来源（留空=自动）"));
    right_layout->addWidget(iconEdit_);
    iconButton_ = new QPushButton(QStringLiteral("选择自定义图标…"), right);
    right_layout->addWidget(iconButton_);
    tileMeta_ = new QLabel(right);
    tileMeta_->setObjectName(QStringLiteral("rowSub"));
    tileMeta_->setWordWrap(true);
    right_layout->addWidget(tileMeta_);
    deleteTileButton_ = new QPushButton(QStringLiteral("删除磁贴"), right);
    right_layout->addWidget(deleteTileButton_);
    right_layout->addStretch();
    body->addWidget(right);

    connect(boardList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= draft_.boards.size()) return;
        setSelection(row, -1);
    });
    connect(new_board, &QPushButton::clicked, this, [this]() {
        st::domain::TileBoard board;
        board.id = st::domain::new_tile_board_id();
        board.name = QStringLiteral("新磁贴板");
        board.columns = 4;
        draft_.boards.push_back(board);
        selection_ = {static_cast<int>(draft_.boards.size()) - 1, -1};
        if (draft_.default_board_id.isEmpty()) draft_.default_board_id = board.id;
        markDirty();
    });
    connect(dup_board, &QPushButton::clicked, this, &TileEditorPage::duplicateSelectedBoard);
    connect(del_board, &QPushButton::clicked, this, &TileEditorPage::deleteSelectedBoard);
    connect(rename_board, &QPushButton::clicked, this, &TileEditorPage::renameSelectedBoard);
    connect(default_board, &QPushButton::clicked, this, &TileEditorPage::setDefaultBoard);
    connect(columnsSpin_, &QSpinBox::valueChanged, this, [this](int value) {
        auto* board = currentBoard();
        if (board == nullptr) return;
        board->columns = value;
        // 列数变化可能使右侧越界/重叠：按当前顺序修复位置（保留其余自定义摆放）
        st::domain::normalize_tile_layout(draft_);
        markDirty();
    });
    connect(labelEdit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        updateSelectedTile([&](st::domain::TileItem& tile) { tile.label = text; });
    });
    connect(sizeCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        const auto size = sizeCombo_->itemData(index).toSize();
        updateSelectedTile([&](st::domain::TileItem& tile) {
            tile.span_w = size.width();
            tile.span_h = size.height();
        });
        // 放大后可能与邻格重叠：修复到最近空位
        st::domain::normalize_tile_layout(draft_);
        markDirty();
    });
    connect(colorButton_, &QPushButton::clicked, this, [this]() {
        auto* tile = currentTile();
        if (tile == nullptr) return;
        const auto color = QColorDialog::getColor(QColor::fromRgba(tile->color_argb), this,
                                                  QStringLiteral("磁贴背景色"));
        if (!color.isValid()) return;
        updateSelectedTile([&](st::domain::TileItem& item) {
            item.color_argb = color.rgb() | 0xFF000000u;
        });
    });
    connect(actionKind_, &QComboBox::currentIndexChanged, this, [this](int index) {
        const auto kind = actionKind_->itemData(index).toString();
        updateSelectedTile([&](st::domain::TileItem& tile) { tile.action.kind = kind; });
    });
    connect(targetEdit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        updateSelectedTile([&](st::domain::TileItem& tile) { tile.action.target = text.trimmed(); });
    });
    connect(browseButton_, &QPushButton::clicked, this, [this]() {
        auto* tile = currentTile();
        if (tile == nullptr) return;
        QString path;
        if (tile->action.kind == QLatin1String("path")) {
            path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择文件或文件夹"),
                                                     tile->action.target);
            if (path.isEmpty()) {
                path = QFileDialog::getOpenFileName(this, QStringLiteral("选择文件"),
                                                    tile->action.target);
            }
        } else {
            path = QFileDialog::getOpenFileName(this, QStringLiteral("选择应用或文件"),
                                                tile->action.target,
                                                QStringLiteral("应用 (*.exe *.lnk);;所有文件 (*.*)"));
        }
        if (path.isEmpty()) return;
        updateSelectedTile([&](st::domain::TileItem& item) {
            item.action.target = QDir::toNativeSeparators(path);
            if (item.label.isEmpty()) item.label = QFileInfo(path).completeBaseName();
        });
    });
    connect(iconEdit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        updateSelectedTile([&](st::domain::TileItem& tile) { tile.icon = text.trimmed(); });
    });
    connect(iconButton_, &QPushButton::clicked, this, &TileEditorPage::chooseIcon);
    connect(deleteTileButton_, &QPushButton::clicked, this, &TileEditorPage::deleteSelectedTile);
}

void TileEditorPage::refresh() {
    if (controller_ == nullptr) return;
    if (dirty_) return;
    loadDraft();
}

void TileEditorPage::loadDraft() {
    draft_ = controller_->tileLayout();
    base_revision_ = controller_->tileRevision();
    selection_ = {draft_.boards.isEmpty() ? -1 : 0, -1};
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    statusLabel_->setText(QStringLiteral("revision %1").arg(base_revision_));
}

void TileEditorPage::rebuildBoards() {
    if (boardList_ == nullptr) return;
    const QSignalBlocker blocker(boardList_);
    boardList_->clear();
    for (int i = 0; i < draft_.boards.size(); ++i) {
        const auto& board = draft_.boards[i];
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  ·  %2 列 / %3 磁贴").arg(board.name).arg(board.columns).arg(board.tiles.size()),
            boardList_);
        item->setData(Qt::UserRole, i);
        if (board.id == draft_.default_board_id) item->setText(item->text() + QStringLiteral("  ★默认"));
    }
    if (selection_.board >= 0 && selection_.board < boardList_->count()) {
        boardList_->setCurrentRow(selection_.board);
    }
    auto* board = currentBoard();
    if (board != nullptr) {
        const QSignalBlocker spin_blocker(columnsSpin_);
        columnsSpin_->setValue(board->columns);
        boardMeta_->setText(QStringLiteral("默认板：%1").arg(
            draft_.default_board_id == board->id ? QStringLiteral("是") : QStringLiteral("否")));
    } else {
        boardMeta_->setText(QStringLiteral("尚未创建磁贴板"));
    }
}

void TileEditorPage::rebuildCanvas() {
    if (canvas_ == nullptr) return;
    auto* board = currentBoard();
    if (board == nullptr) {
        canvas_->set_board(st::domain::TileBoard{}, -1, -1, {});
        return;
    }
    const auto resolver = [this](QToolButton* button, const st::domain::TileItem& tile) {
        if (controller_ == nullptr || !controller_->tileIconPreviewAvailable()) return;
        const auto icon_id = st::domain::tile_icon_id(tile);
        const auto source = st::domain::tile_icon_source(tile);
        QPointer<QToolButton> guarded(button);
        controller_->requestTileIconPreview(
            icon_id, source,
            [guarded](std::optional<std::string> png, bool error) {
                if (!guarded || error || !png.has_value()) return;
                QPixmap pixmap;
                if (!pixmap.loadFromData(reinterpret_cast<const uchar*>(png->data()),
                                         static_cast<int>(png->size()))) {
                    return;
                }
                guarded->setIcon(QIcon(pixmap));
            });
    };
    canvas_->set_board(*board, selection_.board, selection_.tile, resolver);
}

void TileEditorPage::rebuildInspector() {
    auto* tile = currentTile();
    const bool enabled = tile != nullptr;
    labelEdit_->setEnabled(enabled);
    sizeCombo_->setEnabled(enabled);
    colorButton_->setEnabled(enabled);
    actionKind_->setEnabled(enabled);
    targetEdit_->setEnabled(enabled);
    browseButton_->setEnabled(enabled);
    iconEdit_->setEnabled(enabled);
    iconButton_->setEnabled(enabled);
    deleteTileButton_->setEnabled(enabled);
    if (tile == nullptr) {
        labelEdit_->clear();
        targetEdit_->clear();
        iconEdit_->clear();
        tileMeta_->setText(QStringLiteral("选中一块磁贴以编辑属性"));
        return;
    }
    const QSignalBlocker b1(labelEdit_);
    const QSignalBlocker b2(sizeCombo_);
    const QSignalBlocker b3(actionKind_);
    const QSignalBlocker b4(targetEdit_);
    const QSignalBlocker b5(iconEdit_);
    labelEdit_->setText(tile->label);
    const int size_index = sizeCombo_->findData(QSize(tile->span_w, tile->span_h));
    sizeCombo_->setCurrentIndex(size_index >= 0 ? size_index : 0);
    const int kind_index = actionKind_->findData(tile->action.kind);
    actionKind_->setCurrentIndex(kind_index >= 0 ? kind_index : 0);
    targetEdit_->setText(tile->action.target);
    iconEdit_->setText(tile->icon);
    tileMeta_->setText(QStringLiteral("位置 r%1 c%2 · 尺寸 %3 · id %4 · 图标 %5")
                           .arg(tile->row)
                           .arg(tile->col)
                           .arg(tile_size_label(tile->span_w, tile->span_h))
                           .arg(tile->id)
                           .arg(tile->icon.isEmpty() ? QStringLiteral("自动") : tile->icon));
}

void TileEditorPage::setSelection(int board, int tile) {
    selection_ = {board, tile};
    if (boardList_ != nullptr && boardList_->currentRow() != board) {
        const QSignalBlocker blocker(boardList_);
        boardList_->setCurrentRow(board);
    }
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::markDirty() {
    dirty_ = true;
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    if (statusLabel_ != nullptr) {
        statusLabel_->setText(QStringLiteral("有未保存更改（当前 revision %1）").arg(base_revision_));
    }
}

void TileEditorPage::saveDraft() {
    if (controller_ == nullptr) return;
    QString error;
    if (!controller_->saveTileLayout(draft_, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             error.isEmpty() ? QStringLiteral("tiles.json 写入失败") : error);
        return;
    }
    dirty_ = false;
    base_revision_ = controller_->tileRevision();
    draft_ = controller_->tileLayout();
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
    statusLabel_->setText(QStringLiteral("已保存并下发 revision %1").arg(base_revision_));
}

void TileEditorPage::addTileToBoard(const st::domain::TileAction& action, const QString& label,
                                    const QString& icon) {
    auto* board = currentBoard();
    if (board == nullptr) {
        QMessageBox::information(this, QStringLiteral("磁贴"), QStringLiteral("请先新建磁贴板"));
        return;
    }
    if (board->tiles.size() >= st::protocol::tile::MaxTilesPerBoard) {
        QMessageBox::information(this, QStringLiteral("磁贴"),
                                 QStringLiteral("本板磁贴已达上限（64）"));
        return;
    }
    const auto slot = st::domain::first_free_slot(*board, 1, 1);
    if (slot.x() < 0) {
        QMessageBox::information(this, QStringLiteral("磁贴"), QStringLiteral("画布已无空位"));
        return;
    }
    st::domain::TileItem tile;
    tile.id = static_cast<std::uint16_t>(st::domain::next_tile_id(*board));
    tile.label = label;
    tile.color_argb = QColor(default_color(board->tiles.size())).rgb() | 0xFF000000u;
    tile.row = slot.y();
    tile.col = slot.x();
    tile.span_w = 1;
    tile.span_h = 1;
    tile.icon = icon;
    tile.action = action;
    board->tiles.push_back(tile);
    selection_ = {selection_.board, static_cast<int>(board->tiles.size()) - 1};
    markDirty();
}

void TileEditorPage::moveTileToBoard(int board_index, std::uint16_t tile_id, int row, int col) {
    if (board_index < 0 || board_index >= draft_.boards.size()) return;
    auto& board = draft_.boards[board_index];
    if (!st::domain::move_tile_to(board, tile_id, row, col)) {
        statusLabel_->setText(QStringLiteral("目标格已被占用或越界，磁贴未移动"));
        return;
    }
    for (int i = 0; i < board.tiles.size(); ++i) {
        if (board.tiles[i].id == tile_id) {
            selection_ = {board_index, i};
            break;
        }
    }
    markDirty();
}

void TileEditorPage::deleteSelectedTile() {
    auto* board = currentBoard();
    auto* tile = currentTile();
    if (board == nullptr || tile == nullptr) return;
    if (QMessageBox::question(this, QStringLiteral("删除磁贴"),
                              QStringLiteral("删除磁贴「%1」？").arg(tile->label))
        != QMessageBox::Yes) {
        return;
    }
    board->tiles.removeAt(selection_.tile);
    selection_.tile = -1;
    markDirty();
}

void TileEditorPage::deleteSelectedBoard() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    if (QMessageBox::question(this, QStringLiteral("删除磁贴板"),
                              QStringLiteral("删除磁贴板「%1」？其画布磁贴将一并删除。")
                                  .arg(board->name))
        != QMessageBox::Yes) {
        return;
    }
    draft_.boards.removeAt(selection_.board);
    if (draft_.boards.isEmpty()) {
        draft_.default_board_id.clear();
        selection_ = {-1, -1};
    } else {
        selection_ = {std::min(selection_.board, static_cast<int>(draft_.boards.size()) - 1), -1};
        const bool default_exists = std::any_of(
            draft_.boards.cbegin(), draft_.boards.cend(), [this](const st::domain::TileBoard& b) {
                return b.id == draft_.default_board_id;
            });
        if (!default_exists) draft_.default_board_id = draft_.boards.first().id;
    }
    markDirty();
}

void TileEditorPage::duplicateSelectedBoard() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    auto copy = *board;
    copy.id = st::domain::new_tile_board_id();
    copy.name = board->name + QStringLiteral(" 副本");
    draft_.boards.push_back(copy);
    selection_ = {static_cast<int>(draft_.boards.size()) - 1, -1};
    markDirty();
}

void TileEditorPage::renameSelectedBoard() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    bool ok = false;
    const auto name = QInputDialog::getText(this, QStringLiteral("重命名磁贴板"),
                                            QStringLiteral("名称"), QLineEdit::Normal, board->name,
                                            &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    board->name = name.trimmed();
    markDirty();
}

void TileEditorPage::setDefaultBoard() {
    auto* board = currentBoard();
    if (board == nullptr) return;
    draft_.default_board_id = board->id;
    markDirty();
}

void TileEditorPage::updateSelectedTile(
    const std::function<void(st::domain::TileItem&)>& transform) {
    auto* tile = currentTile();
    if (tile == nullptr) return;
    transform(*tile);
    markDirty();
}

st::domain::TileBoard* TileEditorPage::currentBoard() {
    if (selection_.board < 0 || selection_.board >= draft_.boards.size()) return nullptr;
    return &draft_.boards[selection_.board];
}

st::domain::TileItem* TileEditorPage::currentTile() {
    auto* board = currentBoard();
    if (board == nullptr || selection_.tile < 0 || selection_.tile >= board->tiles.size()) {
        return nullptr;
    }
    return &board->tiles[selection_.tile];
}

void TileEditorPage::updateTileIcon(QToolButton* button, const st::domain::TileItem& tile) {
    Q_UNUSED(button);
    Q_UNUSED(tile);
}

void TileEditorPage::chooseAppTile() {
    const auto apps = controller_ != nullptr
                          ? controller_->tileApps()
                          : QVector<st::host::TileAppChoice>{};
    if (apps.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("选择应用"),
                                 QStringLiteral("未扫描到开始菜单应用；可在“文件”磁贴中选择 exe。"));
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("选择应用"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* search = new QLineEdit(&dialog);
    search->setPlaceholderText(QStringLiteral("搜索应用…"));
    layout->addWidget(search);
    auto* list = new QListWidget(&dialog);
    list->setMinimumSize(420, 360);
    layout->addWidget(list);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    auto fill = [list, &apps](const QString& text) {
        list->clear();
        for (int i = 0; i < apps.size(); ++i) {
            if (!text.isEmpty() && !apps[i].name.contains(text, Qt::CaseInsensitive)) continue;
            auto* item = new QListWidgetItem(apps[i].name, list);
            item->setData(Qt::UserRole, i);
            item->setToolTip(apps[i].identity);
        }
        if (list->count() > 0) list->setCurrentRow(0);
    };
    connect(search, &QLineEdit::textChanged, &dialog, [fill](const QString& text) { fill(text); });
    fill(QString());
    if (dialog.exec() != QDialog::Accepted) return;
    const auto* item = list->currentItem();
    if (item == nullptr) return;
    const auto index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= apps.size()) return;
    st::domain::TileAction action;
    action.kind = QStringLiteral("app");
    action.target = apps[index].identity;
    action.args = apps[index].args;
    addTileToBoard(action, apps[index].name);
}

void TileEditorPage::chooseFileTile() {
    const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("选择文件"));
    if (path.isEmpty()) return;
    st::domain::TileAction action;
    action.kind = QStringLiteral("path");
    action.target = QDir::toNativeSeparators(path);
    addTileToBoard(action, QFileInfo(path).completeBaseName());
}

void TileEditorPage::chooseFolderTile() {
    const auto path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择文件夹"));
    if (path.isEmpty()) return;
    st::domain::TileAction action;
    action.kind = QStringLiteral("path");
    action.target = QDir::toNativeSeparators(path);
    addTileToBoard(action, QFileInfo(path).fileName());
}

void TileEditorPage::chooseUrlTile() {
    bool ok = false;
    const auto text = QInputDialog::getText(this, QStringLiteral("打开网址"),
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
    st::domain::TileAction action;
    action.kind = QStringLiteral("url");
    action.target = url.toString();
    addTileToBoard(action, url.host());
}

void TileEditorPage::chooseIcon() {
    auto* tile = currentTile();
    if (tile == nullptr || controller_ == nullptr) return;
    const auto path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择图标图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.svg)"));
    if (path.isEmpty()) return;
    QDir().mkpath(QDir(controller_->configDir()).filePath(QStringLiteral("tile-assets")));
    const auto target_dir = QDir(controller_->configDir()).filePath(QStringLiteral("tile-assets"));
    const auto file_name = QFileInfo(path).fileName();
    QString target = QDir(target_dir).filePath(file_name);
    if (QFileInfo::exists(target)) {
        const auto stem = QFileInfo(file_name).completeBaseName();
        const auto suffix = QFileInfo(file_name).suffix();
        target = QDir(target_dir).filePath(
            QStringLiteral("%1-%2.%3").arg(stem).arg(QDateTime::currentMSecsSinceEpoch()).arg(suffix));
    }
    if (!QFile::copy(path, target)) {
        QMessageBox::warning(this, QStringLiteral("图标导入失败"), QStringLiteral("无法复制图标文件"));
        return;
    }
    const auto icon = QStringLiteral("asset:") + QFileInfo(target).fileName();
    updateSelectedTile([&](st::domain::TileItem& item) { item.icon = icon; });
}

}  // namespace st::ui

#include "tile_editor_page.moc"