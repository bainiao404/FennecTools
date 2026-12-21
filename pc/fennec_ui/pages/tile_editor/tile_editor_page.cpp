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
namespace {

constexpr int kCell = 78;
constexpr int kGap = 8;
constexpr int kPad = 12;
constexpr int kHeader = 34;
constexpr int kMinRows = 5;
constexpr const char* kTileMime = "application/x-fennectools-tile";
constexpr const char* kAppMime = "application/x-fennectools-tile-app";
constexpr const char* kAccent = "#3482FF";
constexpr int kUndoLimit = 30;

constexpr std::array<std::uint32_t, 10> kSwatches = {
    0xFF3482FFu, 0xFF0E8C7Fu, 0xFF2F7A57u, 0xFF7A5AA6u, 0xFF4B5DB8u,
    0xFFC2417Au, 0xFFD9653Bu, 0xFFB7791Fu, 0xFF3B3F46u, 0xFF2F6FB2u,
};

constexpr std::array<std::uint32_t, 8> kDefaultColors = {
    0xFF0078D4u, 0xFF8764B8u, 0xFF00B294u, 0xFFFF9F0Au,
    0xFFE3008Cu, 0xFF4C4A48u, 0xFF744DA9u, 0xFF018574u,
};

QString color_css(std::uint32_t argb) {
    return QColor::fromRgba(argb).name(QColor::HexRgb);
}

QColor tile_foreground(std::uint32_t argb) {
    return QColor::fromRgba(argb).lightness() > 168 ? QColor(QStringLiteral("#17181C"))
                                                    : QColor(Qt::white);
}

QString default_color(int index) {
    const auto slot = static_cast<std::size_t>(std::max(0, index)) % kDefaultColors.size();
    return color_css(kDefaultColors[slot]);
}

QString action_subtitle(const fennec::domain::TileItem& tile) {
    if (tile.action.kind == QLatin1String("path")) {
        if (tile.action.target.isEmpty()) return {};
        const QFileInfo info(tile.action.target);
        if (info.isDir() || info.suffix().isEmpty()) {
            const QString name = info.fileName();
            return QStringLiteral("文件夹 · %1").arg(name.isEmpty() ? tile.action.target : name);
        }
        return info.fileName();
    }
    if (tile.action.kind == QLatin1String("url")) {
        const QUrl url(tile.action.target);
        return url.host().isEmpty() ? tile.action.target : url.host();
    }
    if (tile.action.kind == QLatin1String("app")) {
        // The exe basename repeats most labels (记事本 / notepad) and adds noise.
        return {};
    }
    return {};
}

/** 图标加载前的色块占位（只画磁贴底色圆角块，不画标题首字）。 */
QPixmap initial_pixmap(const QColor& color, int size) {
    const qreal dpr = qApp != nullptr ? qApp->devicePixelRatio() : 1.0;
    QPixmap pixmap(QSize(qRound(size * dpr), qRound(size * dpr)));
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(color);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(QRectF(0, 0, size, size), size * 0.28, size * 0.28);
    return pixmap;
}

QPixmap pixmap_from_png(const std::string& png) {
    QPixmap pixmap;
    if (!pixmap.loadFromData(reinterpret_cast<const uchar*>(png.data()),
                             static_cast<int>(png.size()))) {
        return {};
    }
    return pixmap;
}

void add_shadow(QWidget* widget, int blur = 28, int dy = 10) {
    auto* effect = new QGraphicsDropShadowEffect(widget);
    effect->setBlurRadius(blur);
    effect->setOffset(0, dy);
    effect->setColor(QColor(0, 0, 0, 70));
    widget->setGraphicsEffect(effect);
}

void clear_layout(QLayout* layout) {
    while (auto* item = layout->takeAt(0)) {
        if (auto* widget = item->widget()) widget->deleteLater();
        if (auto* child = item->layout()) clear_layout(child);
        delete item;
    }
}

QString elide(const QFontMetrics& metrics, const QString& text, int width) {
    return metrics.elidedText(text, Qt::ElideRight, std::max(0, width));
}

void paint_tile(QPainter& painter, const QRectF& widget_rect, const fennec::domain::TileItem& tile,
                const QPixmap& icon, bool selected, bool hovered) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF body = widget_rect.adjusted(3.5, 3.5, -3.5, -3.5);
    if (body.width() < 8 || body.height() < 8) {
        painter.restore();
        return;
    }

    const bool wide = tile.span_w > 1;
    const bool tall = tile.span_h > 1;
    const bool large = wide && tall;
    const qreal radius = large ? 14 : (tall ? 12 : 11);

    // A soft drop shadow lifts the tile off the board without per-widget effects.
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 60));
    painter.drawRoundedRect(body.translated(0, 2), radius, radius);

    QColor background = QColor::fromRgba(tile.color_argb);
    if (hovered) background = background.lighter(107);
    painter.setBrush(background);
    painter.drawRoundedRect(body, radius, radius);

    QLinearGradient sheen(body.topLeft(),
                          QPointF(body.left(), body.top() + body.height() * 0.6));
    sheen.setColorAt(0.0, QColor(255, 255, 255, 30));
    sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
    QPainterPath clip;
    clip.addRoundedRect(body, radius, radius);
    painter.save();
    painter.setClipPath(clip);
    painter.fillRect(body, sheen);
    painter.restore();

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(255, 255, 255, hovered ? 46 : 24), 1));
    painter.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);

    const QColor foreground = tile_foreground(tile.color_argb);
    const QString label = tile.label.isEmpty() ? QStringLiteral("磁贴") : tile.label;
    // One-column tiles are too narrow for a second line; it only elides to noise.
    const QString subtitle = wide ? action_subtitle(tile) : QString();
    const auto draw_icon = [&](const QRectF& rect) {
        if (icon.isNull()) return;
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawPixmap(rect.toRect(), icon);
    };

    painter.setPen(foreground);
    if (wide && !large) {
        // Wide short tiles: icon on the left, text block on the right.
        const int icon_size = 32;
        const int padding = 13;
        const QRectF icon_rect(body.left() + padding, body.center().y() - icon_size / 2.0,
                               icon_size, icon_size);
        draw_icon(icon_rect);

        // 无图标时不给图标位留空，文字直接从内边距起排
        const qreal text_left = icon.isNull() ? body.left() + padding : icon_rect.right() + 11;
        const QRectF text_rect(text_left, body.top() + 9, body.right() - text_left - padding,
                               body.height() - 18);
        const int text_width = std::max(0, static_cast<int>(text_rect.width()));
        QFont label_font = painter.font();
        label_font.setPixelSize(12);
        label_font.setWeight(QFont::DemiBold);
        painter.setFont(label_font);
        const QFontMetrics label_metrics(label_font);
        if (subtitle.isEmpty()) {
            painter.setPen(foreground);
            painter.drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter,
                             elide(label_metrics, label, text_width));
        } else {
            const int label_height =
                std::max(16, static_cast<int>(text_rect.height() * 0.52));
            const QRectF label_rect(text_rect.left(), text_rect.top(), text_rect.width(),
                                    label_height);
            painter.setPen(foreground);
            painter.drawText(label_rect, Qt::AlignLeft | Qt::AlignVCenter,
                             elide(label_metrics, label, text_width));
            QFont sub_font = painter.font();
            sub_font.setPixelSize(9);
            sub_font.setWeight(QFont::Normal);
            painter.setFont(sub_font);
            QColor sub_color = foreground;
            sub_color.setAlpha(176);
            painter.setPen(sub_color);
            painter.drawText(
                QRectF(text_rect.left(), label_rect.bottom() + 2, text_rect.width(),
                       text_rect.bottom() - label_rect.bottom() - 2),
                Qt::AlignLeft | Qt::AlignTop,
                elide(QFontMetrics(sub_font), subtitle, text_width));
        }
    } else {
        // Square and tall tiles: a vertically centered icon + label group reads
        // better than the old left-icon layout on 2x2 tiles.
        const int icon_size = large ? 46 : (tall ? 40 : 28);
        const int label_px = large ? 14 : 11;
        const int gap = large ? 10 : (tall ? 8 : 6);
        QFont label_font = painter.font();
        label_font.setPixelSize(label_px);
        label_font.setWeight(QFont::DemiBold);
        QFontMetrics label_metrics(label_font);
        QFont sub_font = label_font;
        sub_font.setPixelSize(9);
        sub_font.setWeight(QFont::Normal);
        const int label_height = label_metrics.height();
        const int sub_height = subtitle.isEmpty() ? 0 : QFontMetrics(sub_font).height() + 2;
        // 只有真实图标才占图标位：无图标时标签组垂直居中，不留首字占位
        const bool has_icon = !icon.isNull();
        const qreal icon_block = has_icon ? icon_size + gap : 0;
        const qreal group_height = icon_block + label_height + sub_height;
        const qreal top = body.center().y() - group_height / 2.0;

        const QRectF icon_rect(body.center().x() - icon_size / 2.0, top, icon_size,
                               icon_size);
        draw_icon(icon_rect);

        const int side_pad = large ? 12 : 4;
        const QRectF label_rect(body.left() + side_pad, top + icon_block,
                                body.width() - side_pad * 2, label_height);
        painter.setFont(label_font);
        painter.setPen(foreground);
        painter.drawText(label_rect, Qt::AlignCenter,
                         elide(label_metrics, label, static_cast<int>(label_rect.width())));
        if (sub_height > 0) {
            painter.setFont(sub_font);
            QColor sub_color = foreground;
            sub_color.setAlpha(176);
            painter.setPen(sub_color);
            painter.drawText(
                QRectF(label_rect.left(), label_rect.bottom() + 2, label_rect.width(),
                       sub_height),
                Qt::AlignCenter,
                elide(QFontMetrics(sub_font), subtitle,
                      static_cast<int>(label_rect.width())));
        }
    }

    if (selected) {
        // Keep the ring and handles inside the widget so cell edges never clip them.
        const QRectF ring = body.adjusted(-1, -1, 1, 1);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(kAccent), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawRoundedRect(ring, radius + 2, radius + 2);
        painter.setBrush(Qt::white);
        painter.setPen(QPen(QColor(kAccent), 1.5));
        const qreal handle = 6;
        const QPointF points[4] = {
            body.topLeft(), body.topRight(), body.bottomLeft(), body.bottomRight(),
        };
        for (const auto& point : points) {
            painter.drawRoundedRect(QRectF(point.x() - handle / 2, point.y() - handle / 2,
                                           handle, handle),
                                    2, 2);
        }
    } else if (hovered) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(255, 255, 255, 70), 1));
        painter.drawRoundedRect(body, radius, radius);
    }
    painter.restore();
}
void paint_thumb(QPainter& painter, const QRectF& rect, const fennec::domain::TileBoard& board) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(QColor(QStringLiteral("#17181C")));
    painter.setPen(QPen(QColor(255, 255, 255, 18), 1));
    painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);

    const int columns = std::clamp(board.columns, 2, 6);
    int rows = 4;
    for (const auto& tile : board.tiles) rows = std::max(rows, tile.row + tile.span_h);
    const QRectF inner = rect.adjusted(4, 4, -4, -4);
    const qreal gap = 2;
    const qreal cell_w = (inner.width() - gap * (columns - 1)) / columns;
    const qreal cell_h = (inner.height() - gap * (rows - 1)) / rows;
    if (cell_w <= 0 || cell_h <= 0) {
        painter.restore();
        return;
    }
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {
            const QRectF cell(inner.left() + col * (cell_w + gap),
                              inner.top() + row * (cell_h + gap), cell_w, cell_h);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 12));
            painter.drawRoundedRect(cell, 1.5, 1.5);
        }
    }
    for (const auto& tile : board.tiles) {
        const QRectF cell(inner.left() + tile.col * (cell_w + gap),
                          inner.top() + tile.row * (cell_h + gap),
                          cell_w * tile.span_w + gap * (tile.span_w - 1),
                          cell_h * tile.span_h + gap * (tile.span_h - 1));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor::fromRgba(tile.color_argb));
        painter.drawRoundedRect(cell, 1.6, 1.6);
    }
    painter.restore();
}

}  // namespace

class TileButton final : public QAbstractButton {
public:
    explicit TileButton(fennec::domain::TileItem tile, QWidget* parent = nullptr)
        : QAbstractButton(parent), tile_(std::move(tile)) {
        setObjectName(QStringLiteral("TileButton"));
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setAccessibleName(tile_.label);
        setToolTip(tile_.label);
        setMouseTracking(true);
    }

    [[nodiscard]] int tile_id() const { return static_cast<int>(tile_.id); }

    void set_tile(const fennec::domain::TileItem& tile) {
        tile_ = tile;
        setAccessibleName(tile_.label);
        setToolTip(tile_.label);
        update();
    }

    void set_tile_icon(const QPixmap& icon) {
        icon_ = icon;
        update();
    }

    void set_selected(bool selected) {
        selected_ = selected;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        paint_tile(painter, QRectF(rect()), tile_, icon_, selected_, hovered_);
    }

    void enterEvent(QEnterEvent* event) override {
        hovered_ = true;
        update();
        QAbstractButton::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        hovered_ = false;
        update();
        QAbstractButton::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) press_pos_ = event->position().toPoint();
        QAbstractButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if ((event->buttons() & Qt::LeftButton) != 0 &&
            (event->position().toPoint() - press_pos_).manhattanLength() >=
                QApplication::startDragDistance()) {
            auto* drag = new QDrag(this);
            auto* mime = new QMimeData();
            mime->setData(kTileMime, QByteArray::number(tile_id()));
            drag->setMimeData(mime);
            drag->setPixmap(grab());
            setDown(false);
            drag->exec(Qt::MoveAction);
            return;
        }
        QAbstractButton::mouseMoveEvent(event);
    }

private:
    fennec::domain::TileItem tile_;
    QPixmap icon_;
    bool selected_ = false;
    bool hovered_ = false;
    QPoint press_pos_;
};

class TileCanvas final : public QWidget {
    Q_OBJECT

public:
    using IconResolver = std::function<void(TileButton*, const fennec::domain::TileItem&)>;

    explicit TileCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("tileCanvas"));
        setAcceptDrops(true);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
    }

    void set_board(const fennec::domain::TileBoard& board, bool is_default, const QString& sync_text,
                   std::uint16_t selected_tile, const IconResolver& resolver) {
        board_ = board;
        is_default_ = is_default;
        sync_text_ = sync_text;
        selected_tile_ = selected_tile;
        resolver_ = resolver;
        columns_ = std::clamp(board_.columns, 2, 6);
        rows_ = kMinRows;
        for (const auto& tile : board_.tiles) {
            rows_ = std::max(rows_, tile.row + tile.span_h);
        }
        for (auto* button : buttons_) {
            if (button != nullptr) {
                button->hide();
                button->deleteLater();
            }
        }
        buttons_.clear();
        for (const auto& tile : board_.tiles) {
            auto* button = new TileButton(tile, this);
            button->set_selected(tile.id == selected_tile_);
            connect(button, &QAbstractButton::clicked, this, [this, id = tile.id]() {
                emit tileSelected(static_cast<int>(id));
            });
            button->show();
            buttons_.push_back(button);
            if (resolver_) resolver_(button, tile);
        }
        hover_row_ = -1;
        hover_col_ = -1;
        drag_kind_ = DragKind::None;
        recalc();
        update();
    }

    void set_selected_tile(std::uint16_t tile_id) {
        selected_tile_ = tile_id;
        for (auto* button : buttons_) {
            if (button != nullptr) button->set_selected(button->tile_id() == tile_id);
        }
        update();
    }

    void update_tile(const fennec::domain::TileItem& tile) {
        for (auto* button : buttons_) {
            if (button != nullptr && button->tile_id() == static_cast<int>(tile.id)) {
                button->set_tile(tile);
                break;
            }
        }
        for (auto& item : board_.tiles) {
            if (item.id == tile.id) {
                item = tile;
                break;
            }
        }
        update();
    }

    void set_board_name(const QString& name) {
        board_.name = name;
        update();
    }

    void set_default(bool is_default) {
        is_default_ = is_default;
        update();
    }

    void set_sync_text(const QString& text) {
        sync_text_ = text;
        update();
    }

    void set_show_grid(bool show) {
        show_grid_ = show;
        update();
    }

    void set_zoom(qreal zoom) {
        zoom_ = std::clamp(zoom, 0.8, 1.3);
        recalc();
        update();
    }

    [[nodiscard]] qreal zoom() const { return zoom_; }

    [[nodiscard]] qreal fit_zoom(int viewport_w, int viewport_h) const {
        if (viewport_w <= 0 || viewport_h <= 0) return zoom_;
        const qreal base_w = kPad * 2 + columns_ * kCell + (columns_ - 1) * kGap;
        const qreal base_h =
            kHeader + kPad * 2 + rows_ * kCell + (rows_ - 1) * kGap;
        const qreal horizontal = (viewport_w - 24) / base_w;
        const qreal vertical = (viewport_h - 24) / base_h;
        return std::clamp(std::min(horizontal, vertical), 0.8, 1.3);
    }

signals:
    void tileSelected(int tile_id);
    void tileMoved(int tile_id, int row, int col);
    void slotActivated(int row, int col);
    void appDropped(int app_index, int row, int col);

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        QLinearGradient backdrop(rect().topLeft(), rect().bottomLeft());
        backdrop.setColorAt(0.0, QColor(QStringLiteral("#18191E")));
        backdrop.setColorAt(1.0, QColor(QStringLiteral("#111216")));
        painter.fillRect(rect(), backdrop);
        if (board_rect_.width() <= 0) recalc();

        painter.setRenderHint(QPainter::Antialiasing, true);
        // A faint dot grid keeps the empty workbench feeling intentional.
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 9));
        for (int x = 18; x < width(); x += 26) {
            for (int y = 18; y < height(); y += 26) {
                painter.drawEllipse(QPointF(x, y), 1.1, 1.1);
            }
        }

        for (int i = 4; i >= 1; --i) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, 11));
            painter.drawRoundedRect(board_rect_.adjusted(-i, -i + 2, i, i + 2), 16 + i,
                                    16 + i);
        }
        painter.setBrush(QColor(255, 255, 255, 10));
        painter.setPen(QPen(QColor(255, 255, 255, 22), 1));
        painter.drawRoundedRect(board_rect_.adjusted(0.5, 0.5, -0.5, -0.5), 16, 16);

        if (show_grid_) {
            const QRectF grid = grid_rect();
            for (int row = 0; row < rows_; ++row) {
                for (int col = 0; col < columns_; ++col) {
                    if (!tile_area_free(board_, row, col, 1, 1)) continue;
                    const QRectF cell(grid.left() + col * (cell_ + gap_),
                                      grid.top() + row * (cell_ + gap_), cell_, cell_);
                    painter.setBrush(QColor(255, 255, 255, 5));
                    painter.setPen(QPen(QColor(255, 255, 255, 9), 1));
                    painter.drawRoundedRect(cell.adjusted(1, 1, -1, -1), 9, 9);
                }
            }
            painter.setPen(QPen(QColor(255, 255, 255, 9), 1));
            painter.setBrush(Qt::NoBrush);
            for (int col = 1; col < columns_; ++col) {
                const qreal x = grid.left() + col * (cell_ + gap_) - gap_ / 2.0;
                painter.drawLine(QPointF(x, grid.top()), QPointF(x, grid.bottom()));
            }
            for (int row = 1; row < rows_; ++row) {
                const qreal y = grid.top() + row * (cell_ + gap_) - gap_ / 2.0;
                painter.drawLine(QPointF(grid.left(), y), QPointF(grid.right(), y));
            }
        }

        paint_header(painter);
        paint_hover(painter);
        paint_drag(painter);
    }

    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        recalc();
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (drag_kind_ != DragKind::None) return;
        const QPoint cell = cell_at(event->position().toPoint());
        if (cell.x() != hover_col_ || cell.y() != hover_row_) {
            hover_row_ = cell.y();
            hover_col_ = cell.x();
            update();
        }
        setCursor(cell.x() >= 0 && tile_area_free(board_, cell.y(), cell.x(), 1, 1)
                      ? Qt::PointingHandCursor
                      : Qt::ArrowCursor);
    }

    void leaveEvent(QEvent* event) override {
        hover_row_ = -1;
        hover_col_ = -1;
        update();
        QWidget::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() != Qt::LeftButton) return;
        const QPoint cell = cell_at(event->position().toPoint());
        if (cell.x() >= 0 && tile_area_free(board_, cell.y(), cell.x(), 1, 1)) {
            emit slotActivated(cell.y(), cell.x());
        }
    }

    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData()->hasFormat(kTileMime) ||
            event->mimeData()->hasFormat(kAppMime)) {
            event->acceptProposedAction();
        }
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        Q_UNUSED(event);
        drag_kind_ = DragKind::None;
        drag_valid_ = false;
        update();
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        const auto cell = cell_at(event->position().toPoint());
        hover_row_ = cell.y();
        hover_col_ = cell.x();
        drag_valid_ = false;
        drag_kind_ = DragKind::None;
        if (cell.x() < 0) {
            update();
            return;
        }
        if (event->mimeData()->hasFormat(kTileMime)) {
            bool ok = false;
            const int id = QString::fromUtf8(event->mimeData()->data(kTileMime)).toInt(&ok);
            const auto* tile = find_tile(static_cast<std::uint16_t>(id));
            if (ok && tile != nullptr) {
                drag_kind_ = DragKind::Tile;
                drag_tile_id_ = static_cast<std::uint16_t>(id);
                drag_valid_ = tile_area_free(board_, cell.y(), cell.x(), tile->span_w,
                                             tile->span_h, drag_tile_id_);
            }
        } else if (event->mimeData()->hasFormat(kAppMime)) {
            bool ok = false;
            const int app = QString::fromUtf8(event->mimeData()->data(kAppMime)).toInt(&ok);
            if (ok && app >= 0) {
                drag_kind_ = DragKind::App;
                drag_app_index_ = app;
                drag_valid_ = tile_area_free(board_, cell.y(), cell.x(), 1, 1);
            }
        }
        update();
        if (drag_valid_) event->acceptProposedAction();
    }

    void dropEvent(QDropEvent* event) override {
        const int row = hover_row_;
        const int col = hover_col_;
        const bool valid = drag_valid_;
        const auto kind = drag_kind_;
        const std::uint16_t tile_id = drag_tile_id_;
        const int app = drag_app_index_;
        drag_kind_ = DragKind::None;
        drag_valid_ = false;
        hover_row_ = -1;
        hover_col_ = -1;
        update();
        if (!valid || row < 0 || col < 0) return;
        if (kind == DragKind::Tile) {
            emit tileMoved(static_cast<int>(tile_id), row, col);
            event->acceptProposedAction();
        } else if (kind == DragKind::App) {
            emit appDropped(app, row, col);
            event->acceptProposedAction();
        }
    }

private:
    enum class DragKind { None, Tile, App };

    [[nodiscard]] const fennec::domain::TileItem* find_tile(std::uint16_t id) const {
        for (const auto& tile : board_.tiles) {
            if (tile.id == id) return &tile;
        }
        return nullptr;
    }

    [[nodiscard]] QRectF grid_rect() const {
        return QRectF(board_rect_.left() + kPad, board_rect_.top() + kHeader + kPad,
                      columns_ * cell_ + (columns_ - 1) * gap_,
                      rows_ * cell_ + (rows_ - 1) * gap_);
    }

    [[nodiscard]] QPoint cell_at(const QPoint& pos) const {
        const QRectF grid = grid_rect();
        if (!grid.contains(pos)) return QPoint(-1, -1);
        const int col = static_cast<int>((pos.x() - grid.left()) / (cell_ + gap_));
        const int row = static_cast<int>((pos.y() - grid.top()) / (cell_ + gap_));
        if (col < 0 || col >= columns_ || row < 0 || row >= rows_) return QPoint(-1, -1);
        return QPoint(col, row);
    }

    void recalc() {
        cell_ = qRound(kCell * zoom_);
        gap_ = kGap;
        const int board_w = kPad * 2 + columns_ * cell_ + (columns_ - 1) * gap_;
        const int board_h = kHeader + kPad * 2 + rows_ * cell_ + (rows_ - 1) * gap_;
        const int x = std::max(kPad, (width() - board_w) / 2);
        board_rect_ = QRectF(x, kPad, board_w, board_h);
        setMinimumSize(board_w + kPad * 2, board_h + kPad * 2);

        const QRectF grid = grid_rect();
        for (auto* button : buttons_) {
            if (button == nullptr) continue;
            const auto* tile = find_tile(static_cast<std::uint16_t>(button->tile_id()));
            if (tile == nullptr) continue;
            const QRectF rect(grid.left() + tile->col * (cell_ + gap_),
                              grid.top() + tile->row * (cell_ + gap_),
                              tile->span_w * cell_ + (tile->span_w - 1) * gap_,
                              tile->span_h * cell_ + (tile->span_h - 1) * gap_);
            button->setGeometry(rect.toRect());
        }
    }

    void paint_header(QPainter& painter) const {
        const QRectF header(board_rect_.left() + kPad, board_rect_.top() + 6,
                            board_rect_.width() - kPad * 2, kHeader - 8);
        QFont title = painter.font();
        title.setPixelSize(12);
        title.setWeight(QFont::DemiBold);
        painter.setFont(title);
        painter.setPen(QColor(255, 255, 255, 220));
        const QString name = board_.name.isEmpty() ? QStringLiteral("未命名板") : board_.name;
        painter.drawText(header, Qt::AlignLeft | Qt::AlignVCenter, name);
        const int name_width = QFontMetrics(title).horizontalAdvance(name);

        qreal x = header.left() + name_width + 8;
        if (is_default_) {
            QFont badge = painter.font();
            badge.setPixelSize(9);
            badge.setWeight(QFont::DemiBold);
            painter.setFont(badge);
            const QString text = QStringLiteral("默认板");
            const int width = QFontMetrics(badge).horizontalAdvance(text) + 10;
            const QRectF badge_rect(x, header.center().y() - 9, width, 18);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 159, 10, 32));
            painter.drawRoundedRect(badge_rect, 9, 9);
            painter.setPen(QColor(QStringLiteral("#F3C66A")));
            painter.drawText(badge_rect, Qt::AlignCenter, text);
            x += width + 7;
        }

        QFont meta = painter.font();
        meta.setPixelSize(10);
        meta.setWeight(QFont::Normal);
        painter.setFont(meta);
        painter.setPen(QColor(255, 255, 255, 100));
        painter.drawText(QPointF(x, header.center().y() + 3),
                         QStringLiteral("%1 列 · %2 磁贴").arg(columns_).arg(board_.tiles.size()));

        QFont sync = painter.font();
        sync.setPixelSize(9);
        painter.setFont(sync);
        const QString sync_text = sync_text_;
        const int sync_width = QFontMetrics(sync).horizontalAdvance(sync_text);
        painter.setPen(QColor(255, 255, 255, 100));
        painter.drawText(QPointF(header.right() - sync_width, header.center().y() + 3),
                         sync_text);
        painter.setBrush(QColor(QStringLiteral("#49DC87")));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(header.right() - sync_width - 8, header.center().y()), 2.5, 2.5);
    }

    void paint_hover(QPainter& painter) const {
        if (hover_row_ < 0 || hover_col_ < 0 || drag_kind_ != DragKind::None) return;
        if (!tile_area_free(board_, hover_row_, hover_col_, 1, 1)) return;
        const QRectF grid = grid_rect();
        const QRectF cell(grid.left() + hover_col_ * (cell_ + gap_),
                          grid.top() + hover_row_ * (cell_ + gap_), cell_, cell_);
        painter.setBrush(QColor(52, 130, 255, 24));
        painter.setPen(QPen(QColor(kAccent), 1.5, Qt::DashLine));
        painter.drawRoundedRect(cell.adjusted(3, 3, -3, -3), 10, 10);
        painter.setPen(QColor(255, 255, 255, 190));
        QFont plus = painter.font();
        plus.setPixelSize(18);
        plus.setWeight(QFont::Normal);
        painter.setFont(plus);
        painter.drawText(cell, Qt::AlignCenter, QStringLiteral("+"));
    }

    void paint_drag(QPainter& painter) const {
        if (drag_kind_ == DragKind::None || hover_row_ < 0 || hover_col_ < 0) return;
        int span_w = 1;
        int span_h = 1;
        if (drag_kind_ == DragKind::Tile) {
            const auto* tile = find_tile(drag_tile_id_);
            if (tile != nullptr) {
                span_w = tile->span_w;
                span_h = tile->span_h;
            }
        }
        const QRectF grid = grid_rect();
        const QRectF cell(grid.left() + hover_col_ * (cell_ + gap_),
                          grid.top() + hover_row_ * (cell_ + gap_),
                          span_w * cell_ + (span_w - 1) * gap_,
                          span_h * cell_ + (span_h - 1) * gap_);
        painter.setBrush(drag_valid_ ? QColor(52, 130, 255, 46) : QColor(235, 59, 48, 46));
        painter.setPen(QPen(drag_valid_ ? QColor(kAccent) : QColor(QStringLiteral("#EB3B30")),
                            2, Qt::DashLine));
        painter.drawRoundedRect(cell.adjusted(2, 2, -2, -2), 10, 10);
    }

    fennec::domain::TileBoard board_;
    bool is_default_ = false;
    QString sync_text_;
    std::uint16_t selected_tile_ = 0;
    IconResolver resolver_;
    QVector<TileButton*> buttons_;
    int columns_ = 4;
    int rows_ = kMinRows;
    int cell_ = kCell;
    int gap_ = kGap;
    qreal zoom_ = 1.0;
    bool show_grid_ = true;
    QRectF board_rect_;
    int hover_row_ = -1;
    int hover_col_ = -1;
    DragKind drag_kind_ = DragKind::None;
    std::uint16_t drag_tile_id_ = 0;
    int drag_app_index_ = -1;
    bool drag_valid_ = false;
};

class TileThumbWidget final : public QWidget {
public:
    explicit TileThumbWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void set_board(const fennec::domain::TileBoard& board) {
        board_ = board;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        paint_thumb(painter, QRectF(rect()), board_);
    }

private:
    fennec::domain::TileBoard board_;
};

class TilePreviewWidget final : public QWidget {
public:
    explicit TilePreviewWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setMinimumSize(150, 128);
    }

    void set_tile(const fennec::domain::TileItem& tile) {
        tile_ = tile;
        update();
    }

    void set_tile_icon(const QPixmap& icon) {
        icon_ = icon;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const qreal unit = 62;
        const qreal w = tile_.span_w * unit + (tile_.span_w - 1) * 8;
        const qreal h = tile_.span_h * unit + (tile_.span_h - 1) * 8;
        const qreal scale = std::min(1.0, std::min((width() - 10) / std::max<qreal>(1, w),
                                                   (height() - 10) / std::max<qreal>(1, h)));
        const QRectF rect((width() - w * scale) / 2.0, (height() - h * scale) / 2.0,
                          w * scale, h * scale);
        painter.save();
        painter.translate(rect.topLeft());
        paint_tile(painter, QRectF(0, 0, rect.width(), rect.height()), tile_, icon_, false, false);
        painter.restore();
    }

private:
    fennec::domain::TileItem tile_;
    QPixmap icon_;
};

class BoardCardWidget final : public QWidget {
public:
    using ClickHandler = std::function<void()>;
    using MenuHandler = std::function<void(QPoint)>;

    BoardCardWidget(const fennec::domain::TileBoard& board, bool is_default, bool dark,
                    QWidget* parent = nullptr)
        : QWidget(parent), dark_(dark) {
        setFixedHeight(64);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_StyledBackground, false);
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(8, 7, 7, 7);
        layout->setSpacing(9);

        thumb_ = new TileThumbWidget(this);
        thumb_->setFixedSize(58, 44);
        layout->addWidget(thumb_);

        auto* info = new QVBoxLayout();
        info->setContentsMargins(0, 0, 0, 0);
        info->setSpacing(2);
        auto* name_row = new QHBoxLayout();
        name_row->setContentsMargins(0, 0, 0, 0);
        name_row->setSpacing(5);
        name_ = new QLabel(this);
        name_->setObjectName(QStringLiteral("tileBoardName"));
        badge_ = new QLabel(QStringLiteral("默认"), this);
        badge_->setObjectName(QStringLiteral("tileDefaultBadge"));
        name_row->addWidget(name_, 1);
        name_row->addWidget(badge_, 0);
        info->addLayout(name_row);
        meta_ = new QLabel(this);
        meta_->setObjectName(QStringLiteral("tileBoardMeta"));
        info->addWidget(meta_);
        layout->addLayout(info, 1);

        menu_ = new QToolButton(this);
        menu_->setObjectName(QStringLiteral("tileBoardMenuButton"));
        menu_->setText(QStringLiteral("⋯"));
        menu_->setToolTip(QStringLiteral("磁贴板操作"));
        menu_->setAccessibleName(QStringLiteral("磁贴板操作"));
        menu_->setCursor(Qt::PointingHandCursor);
        layout->addWidget(menu_, 0, Qt::AlignVCenter);

        connect(menu_, &QToolButton::clicked, this, [this]() {
            if (menu_handler_) menu_handler_(menu_->mapToGlobal(QPoint(0, menu_->height())));
        });
        set_board(board, is_default);
    }

    void set_board(const fennec::domain::TileBoard& board, bool is_default) {
        board_ = board;
        is_default_ = is_default;
        thumb_->set_board(board);
        name_->setText(board.name.isEmpty() ? QStringLiteral("未命名板") : board.name);
        meta_->setText(QStringLiteral("%1 列 · %2 磁贴").arg(board.columns).arg(board.tiles.size()));
        badge_->setVisible(is_default);
        setAccessibleName(board.name);
        setToolTip(board.name);
        update();
    }

    void set_selected(bool selected) {
        selected_ = selected;
        update();
    }

    void set_click_handler(ClickHandler handler) { click_handler_ = std::move(handler); }
    void set_menu_handler(MenuHandler handler) { menu_handler_ = std::move(handler); }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QColor background = Qt::transparent;
        if (selected_) {
            background = dark_ ? QColor(52, 130, 255, 46) : QColor(QStringLiteral("#EAF2FF"));
        } else if (hovered_) {
            background = dark_ ? QColor(255, 255, 255, 12) : QColor(QStringLiteral("#F6F7FA"));
        }
        painter.setBrush(background);
        painter.setPen(selected_ ? QPen(QColor(kAccent), 1.6) : QPen(Qt::NoPen));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && click_handler_) click_handler_();
    }

    void enterEvent(QEnterEvent* event) override {
        hovered_ = true;
        update();
        QWidget::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        hovered_ = false;
        update();
        QWidget::leaveEvent(event);
    }

private:
    fennec::domain::TileBoard board_;
    bool is_default_ = false;
    bool dark_ = false;
    bool selected_ = false;
    bool hovered_ = false;
    TileThumbWidget* thumb_ = nullptr;
    QLabel* name_ = nullptr;
    QLabel* meta_ = nullptr;
    QLabel* badge_ = nullptr;
    QToolButton* menu_ = nullptr;
    ClickHandler click_handler_;
    MenuHandler menu_handler_;
};

class PaletteAppRow final : public QPushButton {
public:
    PaletteAppRow(int app_index, const QString& name, const QColor& color, bool draggable,
                  QWidget* parent = nullptr)
        : QPushButton(parent), app_index_(app_index), name_(name), draggable_(draggable) {
        setObjectName(QStringLiteral("tilePaletteAppRow"));
        setText(name);
        setIconSize(QSize(24, 24));
        setIcon(QIcon(initial_pixmap(color, 24)));
        setAccessibleName(name);
        setCursor(Qt::PointingHandCursor);
        setFlat(true);
        setFocusPolicy(Qt::NoFocus);
        setMinimumHeight(34);
    }

    void set_app_icon(const QPixmap& pixmap) {
        if (!pixmap.isNull()) setIcon(QIcon(pixmap));
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) press_pos_ = event->position().toPoint();
        QPushButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (draggable_ && (event->buttons() & Qt::LeftButton) != 0 &&
            (event->position().toPoint() - press_pos_).manhattanLength() >=
                QApplication::startDragDistance()) {
            auto* drag = new QDrag(this);
            auto* mime = new QMimeData();
            mime->setData(kAppMime, QByteArray::number(app_index_));
            drag->setMimeData(mime);
            drag->setPixmap(grab());
            drag->exec(Qt::CopyAction);
            return;
        }
        QPushButton::mouseMoveEvent(event);
    }

private:
    int app_index_ = -1;
    QString name_;
    bool draggable_ = true;
    QPoint press_pos_;
};

class TilePalette final : public QFrame {
    Q_OBJECT

public:
    explicit TilePalette(fennec::host::TileController* controller, QWidget* parent = nullptr)
        : QFrame(parent), controller_(controller) {
        setObjectName(QStringLiteral("tilePalette"));
        setFrameShape(QFrame::NoFrame);
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(13, 12, 13, 10);
        root->setSpacing(8);

        auto* head = new QHBoxLayout();
        head->setContentsMargins(0, 0, 0, 0);
        auto* title = new QLabel(QStringLiteral("添加磁贴"), this);
        title->setObjectName(QStringLiteral("tilePaletteTitle"));
        head->addWidget(title, 1);
        auto* close = new QToolButton(this);
        close->setObjectName(QStringLiteral("tileToolbarButton"));
        close->setText(QStringLiteral("✕"));
        close->setToolTip(QStringLiteral("关闭"));
        close->setAccessibleName(QStringLiteral("关闭添加磁贴"));
        close->setCursor(Qt::PointingHandCursor);
        head->addWidget(close, 0);
        root->addLayout(head);
        connect(close, &QToolButton::clicked, this, &TilePalette::closed);

        search_ = new QLineEdit(this);
        search_->setObjectName(QStringLiteral("tilePaletteSearch"));
        search_->setPlaceholderText(QStringLiteral("搜索应用、文件或网址…"));
        search_->setClearButtonEnabled(true);
        root->addWidget(search_);

        auto* tabs = new QHBoxLayout();
        tabs->setContentsMargins(0, 0, 0, 0);
        tabs->setSpacing(4);
        auto* group = new QButtonGroup(this);
        group->setExclusive(true);
        const QStringList names = {QStringLiteral("应用"), QStringLiteral("文件"),
                                   QStringLiteral("网址"), QStringLiteral("动态")};
        for (int i = 0; i < names.size(); ++i) {
            auto* button = new QPushButton(names[i], this);
            button->setObjectName(QStringLiteral("tilePaletteTab"));
            button->setCheckable(true);
            button->setCursor(Qt::PointingHandCursor);
            button->setProperty("tabIndex", i);
            button->setAccessibleName(names[i]);
            group->addButton(button, i);
            tabs->addWidget(button, 1);
            if (i == 0) button->setChecked(true);
        }
        root->addLayout(tabs);
        connect(group, &QButtonGroup::idClicked, this, [this](int id) {
            tab_ = id;
            rebuild_rows();
        });

        scroll_ = new QScrollArea(this);
        scroll_->setObjectName(QStringLiteral("tilePaletteScroll"));
        scroll_->setWidgetResizable(true);
        scroll_->setFrameShape(QFrame::NoFrame);
        scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* content = new QWidget(scroll_);
        content->setObjectName(QStringLiteral("tilePaletteContent"));
        rows_ = new QVBoxLayout(content);
        rows_->setContentsMargins(0, 0, 2, 2);
        rows_->setSpacing(1);
        scroll_->setWidget(content);
        root->addWidget(scroll_, 1);

        auto* foot = new QFrame(this);
        foot->setObjectName(QStringLiteral("tilePaletteFoot"));
        auto* foot_layout = new QHBoxLayout(foot);
        foot_layout->setContentsMargins(8, 7, 8, 7);
        auto* hint = new QLabel(
            QStringLiteral("拖到画布空格，或单击落到最近的空位。"), this);
        hint->setObjectName(QStringLiteral("tilePaletteHint"));
        hint->setWordWrap(true);
        foot_layout->addWidget(hint, 1);
        root->addWidget(foot);

        connect(search_, &QLineEdit::textChanged, this, [this]() { rebuild_rows(); });
        setMinimumWidth(280);
    }

    void set_apps(const QVector<fennec::host::TileAppChoice>& apps, const QStringList& recent) {
        apps_ = apps;
        recent_ = recent;
        rebuild_rows();
    }

    void focus_search() {
        search_->setFocus(Qt::OtherFocusReason);
        search_->selectAll();
    }

signals:
    void appChosen(int index);
    void filesRequested();
    void foldersRequested();
    void urlRequested(const QString& url);
    void closed();

private:
    void rebuild_rows() {
        if (rows_ == nullptr) return;
        clear_layout(rows_);
        const QString keyword = search_->text().trimmed().toLower();

        if (tab_ == 0) {
            auto add_section = [this](const QString& text) {
                auto* label = new QLabel(text, scroll_->widget());
                label->setObjectName(QStringLiteral("tilePaletteSection"));
                rows_->addWidget(label);
            };
            auto add_app = [this](int index) {
                if (index < 0 || index >= apps_.size()) return;
                const auto& app = apps_[index];
                const auto color_slot = static_cast<std::size_t>(std::max(0, index)) %
                                        kDefaultColors.size();
                const QColor color = QColor::fromRgba(kDefaultColors[color_slot]);
                auto* row = new PaletteAppRow(index, app.name, color, true, scroll_->widget());
                connect(row, &QPushButton::clicked, this,
                        [this, index]() { emit appChosen(index); });
                if (controller_ != nullptr && controller_->tileIconPreviewAvailable()) {
                    fennec::domain::TileItem temp;
                    temp.label = app.name;
                    temp.action.kind = QStringLiteral("app");
                    temp.action.target = app.identity;
                    const QString icon_id = fennec::domain::tile_icon_id(temp);
                    const QString source = fennec::domain::tile_icon_source(temp);
                    QPointer<PaletteAppRow> guard(row);
                    controller_->requestTileIconPreview(
                        icon_id, source,
                        [guard](std::optional<std::string> png, bool error) {
                            if (!guard || error || !png.has_value()) return;
                            const QPixmap pixmap = pixmap_from_png(*png);
                            if (!pixmap.isNull()) guard->set_app_icon(pixmap);
                        });
                }
                rows_->addWidget(row);
            };

            QVector<int> recent_indices;
            for (const auto& identity : recent_) {
                for (int i = 0; i < apps_.size(); ++i) {
                    if (apps_[i].identity == identity) {
                        recent_indices.push_back(i);
                        break;
                    }
                }
            }
            if (keyword.isEmpty() && !recent_indices.isEmpty()) {
                add_section(QStringLiteral("最近使用"));
                for (int index : recent_indices) add_app(index);
                add_section(QStringLiteral("全部应用"));
            } else if (!keyword.isEmpty()) {
                add_section(QStringLiteral("搜索结果"));
            } else {
                add_section(QStringLiteral("应用"));
            }

            bool any = false;
            for (int i = 0; i < apps_.size(); ++i) {
                if (!keyword.isEmpty() && !apps_[i].name.toLower().contains(keyword)) continue;
                if (keyword.isEmpty() && recent_indices.contains(i)) continue;
                add_app(i);
                any = true;
            }
            if (!any && apps_.isEmpty()) {
                auto* empty = new QLabel(
                    QStringLiteral("未扫描到开始菜单应用；可用「文件」磁贴选择 exe。"),
                    scroll_->widget());
                empty->setObjectName(QStringLiteral("tilePaletteHint"));
                empty->setWordWrap(true);
                rows_->addWidget(empty);
            } else if (!any) {
                auto* empty = new QLabel(QStringLiteral("没有匹配的应用。"), scroll_->widget());
                empty->setObjectName(QStringLiteral("tilePaletteHint"));
                rows_->addWidget(empty);
            }
        } else if (tab_ == 1) {
            auto* files = new QPushButton(QStringLiteral("选择文件…"), scroll_->widget());
            files->setObjectName(QStringLiteral("tilePaletteAction"));
            files->setAccessibleName(QStringLiteral("选择文件"));
            connect(files, &QPushButton::clicked, this, &TilePalette::filesRequested);
            rows_->addWidget(files);
            auto* folders = new QPushButton(QStringLiteral("选择文件夹…"), scroll_->widget());
            folders->setObjectName(QStringLiteral("tilePaletteAction"));
            folders->setAccessibleName(QStringLiteral("选择文件夹"));
            connect(folders, &QPushButton::clicked, this, &TilePalette::foldersRequested);
            rows_->addWidget(folders);
        } else if (tab_ == 2) {
            auto* input = new QLineEdit(scroll_->widget());
            input->setObjectName(QStringLiteral("tilePaletteSearch"));
            input->setPlaceholderText(QStringLiteral("https://…"));
            rows_->addWidget(input);
            auto* add = new QPushButton(QStringLiteral("添加网址"), scroll_->widget());
            add->setObjectName(QStringLiteral("tilePaletteAction"));
            connect(add, &QPushButton::clicked, this, [this, input]() {
                const QString text = input->text().trimmed();
                const QUrl url(text);
                if (!url.isValid() || url.host().isEmpty() ||
                    (url.scheme() != QLatin1String("http") &&
                     url.scheme() != QLatin1String("https"))) {
                    input->setFocus(Qt::OtherFocusReason);
                    return;
                }
                emit urlRequested(url.toString());
            });
            rows_->addWidget(add);
            auto* hint = new QLabel(QStringLiteral("仅支持 http / https；图标自动取 favicon。"),
                                    scroll_->widget());
            hint->setObjectName(QStringLiteral("tilePaletteHint"));
            hint->setWordWrap(true);
            rows_->addWidget(hint);
        } else {
            auto* title = new QLabel(QStringLiteral("动态磁贴 · 0.48"), scroll_->widget());
            title->setObjectName(QStringLiteral("tilePaletteSection"));
            rows_->addWidget(title);
            auto* note = new QLabel(
                QStringLiteral("时钟、应用状态、系统指标、媒体与天气将在 0.48 接入。"
                               "当前可先添加静态磁贴。"),
                scroll_->widget());
            note->setObjectName(QStringLiteral("tilePaletteHint"));
            note->setWordWrap(true);
            rows_->addWidget(note);
        }
        rows_->addStretch(1);
    }

    fennec::host::TileController* controller_ = nullptr;
    QLineEdit* search_ = nullptr;
    QScrollArea* scroll_ = nullptr;
    QVBoxLayout* rows_ = nullptr;
    QVector<fennec::host::TileAppChoice> apps_;
    QStringList recent_;
    int tab_ = 0;
};

QString page_qss(bool dark) {
    const QString card = dark ? QStringLiteral("#1D1F24") : QStringLiteral("#FFFFFF");
    const QString card2 = dark ? QStringLiteral("#26282E") : QStringLiteral("#F6F7FA");
    const QString border = dark ? QStringLiteral("#33363D") : QStringLiteral("#ECEDF2");
    const QString text = dark ? QStringLiteral("#ECEDF0") : QStringLiteral("#17181C");
    const QString sub = dark ? QStringLiteral("#9A9DA6") : QStringLiteral("#8A8D96");
    const QString accent_tint = dark ? QStringLiteral("rgba(52,130,255,0.18)")
                                     : QStringLiteral("#EAF2FF");
    const QString gold = dark ? QStringLiteral("#F3C66A") : QStringLiteral("#B87300");
    const QString gold_tint = dark ? QStringLiteral("rgba(255,159,10,0.14)")
                                   : QStringLiteral("#FFF3DD");
    const QString danger = dark ? QStringLiteral("#FF645C") : QStringLiteral("#E23B32");
    QString qss = QStringLiteral(R"(
QLabel#tilePageChip { font-size: 10px; font-weight: 600; color: @ACCENT@;
                     background: @ACCENT_TINT@; border-radius: 9px; padding: 3px 8px; }
QPushButton#tileSaveButton { background: @ACCENT@; color: #FFFFFF; border: none;
                             border-radius: 9px; padding: 8px 15px; font-size: 12px;
                             font-weight: 600; }
QPushButton#tileSaveButton:hover { background: #4A90FF; }
QPushButton#tileSaveButton:disabled { background: #B9C7DA; color: #FFFFFF; }

QToolButton#tileAddButton { background: @ACCENT@; color: #FFFFFF; border: none;
                            border-radius: 9px; padding: 6px 11px; font-size: 12px;
                            font-weight: 600; }
QToolButton#tileAddButton:hover { background: #4A90FF; }
QToolButton#tileToolbarButton { background: transparent; border: none; border-radius: 8px;
                                color: @SUB@; padding: 4px 7px; font-size: 14px; }
QToolButton#tileToolbarButton:hover { background: @CARD2@; color: @TEXT@; }
QToolButton#tileToolbarButton:checked { background: @ACCENT_TINT@; color: @ACCENT@; }
QToolButton#tileToolbarButton:disabled { color: @BORDER@; }
QLabel#tileToolbarState { color: @SUB@; font-size: 10px; }
QLabel#tileStatusBar { color: @SUB@; font-size: 10px; }
QLabel#tileStatusHint { color: @SUB@; font-size: 10px; }

QLabel#tileBoardName { font-size: 12px; font-weight: 600; color: @TEXT@; }
QLabel#tileBoardMeta { font-size: 10px; color: @SUB@; }
QLabel#tileDefaultBadge { font-size: 9px; font-weight: 600; color: @GOLD@;
                          background: @GOLD_TINT@; border-radius: 8px; padding: 1px 6px; }
QPushButton#tileBoardMenuButton { background: transparent; color: @SUB@; border: none;
                                  font-size: 16px; border-radius: 6px; padding: 0 4px; }
QPushButton#tileBoardMenuButton:hover { background: @CARD2@; color: @TEXT@; }
QListWidget#tileBoardList { background: transparent; border: none; outline: 0; }
QListWidget#tileBoardList::item { border: none; padding: 0; background: transparent; }
QListWidget#tileBoardList::item:selected { background: transparent; }
QPushButton#tileNewBoard { background: @CARD2@; color: @SUB@; border: none;
                           border-radius: 8px; font-size: 16px; padding: 0; }
QPushButton#tileNewBoard:hover { background: @ACCENT_TINT@; color: @ACCENT@; }
QPushButton#tileNewBoardBottom { background: transparent; color: @SUB@; border: 1px dashed @BORDER@;
                                 border-radius: 11px; padding: 7px 10px; font-size: 11px; }
QPushButton#tileNewBoardBottom:hover { border-color: @ACCENT@; color: @ACCENT@;
                                       background: @ACCENT_TINT@; }

QLabel#tileHeading { font-size: 14px; font-weight: 600; color: @TEXT@; }
QLabel#tileFieldLabel { font-size: 11px; font-weight: 600; color: @SUB@; }
QLabel#tileFieldNote { font-size: 10px; color: @SUB@; }
QFrame#tilePreviewStage { background: #15161A; border: 1px solid rgba(255,255,255,0.07);
                          border-radius: 12px; }
QPushButton#tileSwatch { border: 2px solid transparent; border-radius: 8px; }
QPushButton#tileOutline { background: @CARD@; color: @ACCENT@; border: 1.5px solid @ACCENT@;
                          border-radius: 16px; padding: 7px 14px; font-size: 12px;
                          font-weight: 600; }
QPushButton#tileOutline:hover { background: @ACCENT_TINT@; }
QPushButton#tileTestLink { text-align: left; background: transparent; color: @ACCENT@;
                           border: none; font-size: 11px; font-weight: 600; padding: 3px 0; }
QPushButton#tileTestLink:disabled { color: @SUB@; }
QPushButton#tileDangerLink { text-align: left; background: transparent; color: @DANGER@;
                             border: none; font-size: 11px; font-weight: 600; padding: 3px 0; }
QFrame#tileDivider { background: @BORDER@; max-height: 1px; min-height: 1px; }
QFrame#tileStatBox { background: @CARD2@; border-radius: 10px; }
QLabel#tileStatKey { color: @SUB@; font-size: 9px; }
QLabel#tileStatValue { color: @TEXT@; font-size: 14px; font-weight: 600; }

QFrame#tilePalette { background: @CARD@; border: 1px solid @BORDER@; border-radius: 16px; }
QLabel#tilePaletteTitle { font-size: 14px; font-weight: 600; color: @TEXT@; }
QLineEdit#tilePaletteSearch { background: @CARD2@; border: 1px solid transparent;
                              border-radius: 10px; padding: 8px 10px; font-size: 12px;
                              color: @TEXT@; }
QLineEdit#tilePaletteSearch:focus { border-color: @ACCENT@; background: @CARD@; }
QPushButton#tilePaletteTab { background: @CARD2@; color: @SUB@; border: none;
                             border-radius: 8px; padding: 5px 8px; font-size: 11px; }
QPushButton#tilePaletteTab:checked { background: @ACCENT@; color: #FFFFFF; font-weight: 600; }
QPushButton#tilePaletteAppRow { background: transparent; border: none; text-align: left;
                                padding: 6px 7px; border-radius: 9px; color: @TEXT@;
                                font-size: 12px; }
QPushButton#tilePaletteAppRow:hover { background: @ACCENT_TINT@; }
QPushButton#tilePaletteAction { background: @CARD2@; color: @TEXT@; border: 1px solid @BORDER@;
                                border-radius: 10px; padding: 9px 10px; text-align: left;
                                font-size: 12px; }
QPushButton#tilePaletteAction:hover { border-color: @ACCENT@; background: @ACCENT_TINT@; }
QLabel#tilePaletteSection { color: @SUB@; font-size: 10px; font-weight: 600;
                            padding: 7px 6px 2px; }
QLabel#tilePaletteHint { color: @SUB@; font-size: 10px; }
QFrame#tilePaletteFoot { background: @CARD2@; border-radius: 8px; }

QFrame#tileEmptyPanel { background: #1B1C21; border: 1px solid rgba(255,255,255,0.10);
                        border-radius: 16px; }
QLabel#tileEmptyTitle { color: rgba(255,255,255,0.88); font-size: 17px; font-weight: 600; }
QLabel#tileEmptyBody { color: rgba(255,255,255,0.48); font-size: 11px; }
QLabel#tileEmptyHint { color: rgba(255,255,255,0.30); font-size: 10px; }
QPushButton#tileEmptyPrimary { background: @ACCENT@; color: #FFFFFF; border: none;
                               border-radius: 16px; padding: 8px 16px; font-size: 12px;
                               font-weight: 600; }
QPushButton#tileEmptyPrimary:hover { background: #4A90FF; }
QPushButton#tileEmptyOutline { background: transparent; color: #FFFFFF;
                               border: 1.5px solid rgba(255,255,255,0.34); border-radius: 16px;
                               padding: 7px 15px; font-size: 12px; font-weight: 600; }
QPushButton#tileEmptyOutline:hover { border-color: @ACCENT@; color: @ACCENT@; }

QFrame#tileToast { background: #181A1F; border: 1px solid rgba(255,255,255,0.12);
                   border-radius: 18px; }
QLabel#tileToastText { color: rgba(255,255,255,0.90); font-size: 11px; }
QPushButton#tileToastAction { background: transparent; color: #8FBAFF; border: none;
                              font-size: 11px; font-weight: 600; padding: 0 2px; }
QPushButton#tileToastClose { background: transparent; color: rgba(255,255,255,0.45);
                             border: none; font-size: 11px; padding: 0 2px; }
)");
    qss.replace(QStringLiteral("@CARD2@"), card2);
    qss.replace(QStringLiteral("@CARD@"), card);
    qss.replace(QStringLiteral("@BORDER@"), border);
    qss.replace(QStringLiteral("@TEXT@"), text);
    qss.replace(QStringLiteral("@SUB@"), sub);
    qss.replace(QStringLiteral("@ACCENT_TINT@"), accent_tint);
    qss.replace(QStringLiteral("@ACCENT@"), QStringLiteral("#3482FF"));
    qss.replace(QStringLiteral("@GOLD@"), gold);
    qss.replace(QStringLiteral("@GOLD_TINT@"), gold_tint);
    qss.replace(QStringLiteral("@DANGER@"), danger);
    return qss;
}

namespace {

QWidget* make_labeled_field(QWidget* parent, const QString& label, QWidget* field) {
    auto* holder = new QWidget(parent);
    auto* layout = new QVBoxLayout(holder);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    auto* title = new QLabel(label, holder);
    title->setObjectName(QStringLiteral("tileFieldLabel"));
    layout->addWidget(title);
    layout->addWidget(field);
    return holder;
}

QLabel* make_section_title(QWidget* parent, const QString& text) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("tileHeading"));
    return label;
}

QWidget* make_stat_box(QWidget* parent, const QString& key, QLabel** value) {
    auto* box = new QFrame(parent);
    box->setObjectName(QStringLiteral("tileStatBox"));
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(1);
    auto* key_label = new QLabel(key, box);
    key_label->setObjectName(QStringLiteral("tileStatKey"));
    auto* value_label = new QLabel(QStringLiteral("0"), box);
    value_label->setObjectName(QStringLiteral("tileStatValue"));
    layout->addWidget(key_label);
    layout->addWidget(value_label);
    *value = value_label;
    return box;
}

}  // namespace

// PART2

TileEditorPage::TileEditorPage(fennec::host::TileController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setObjectName(QStringLiteral("page-5"));
    autosave_timer_ = new QTimer(this);
    autosave_timer_->setSingleShot(true);
    autosave_timer_->setInterval(900);
    connect(autosave_timer_, &QTimer::timeout, this, &TileEditorPage::saveDraftNow);
    toast_timer_ = new QTimer(this);
    toast_timer_->setSingleShot(true);
    toast_timer_->setInterval(3200);
    connect(toast_timer_, &QTimer::timeout, this, [this]() {
        if (toast_ != nullptr) toast_->hide();
    });

    buildUi();
    applyPageStyle();
    setupShortcuts();
    if (controller_ == nullptr) {
        setEnabled(false);
        if (toolbar_state_label_ != nullptr) {
            toolbar_state_label_->setText(QStringLiteral("Phase-0 Gate 模式（无控制器）"));
        }
        return;
    }
    connect(controller_, &fennec::host::TileController::changed, this, [this]() {
        if (!dirty_) refresh();
    });
    loadDraft();
}

TileEditorPage::~TileEditorPage() {
    if (autosave_timer_ != nullptr) autosave_timer_->stop();
    flushDraft();
}

void TileEditorPage::setDarkTheme(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;
    applyPageStyle();
    rebuildBoards();
}

void TileEditorPage::applyPageStyle() {
    setStyleSheet(page_qss(dark_));
}

void TileEditorPage::refresh() {
    if (controller_ == nullptr || dirty_) return;
    loadDraft();
}

void TileEditorPage::flushDraft() {
    if (dirty_ && controller_ != nullptr) saveDraftNow();
}

void TileEditorPage::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(22, 16, 22, 16);
    root->setSpacing(12);
    buildPageHeader(this);

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(14);
    buildBoardRail(this);
    body->addWidget(findChild<QWidget*>(QStringLiteral("tileRail")));
    buildCanvas(this);
    body->addWidget(canvas_card_, 1);
    buildInspector(this);
    body->addWidget(inspector_card_);
    root->addLayout(body, 1);
    buildPalette();
    buildEmptyPanel();
    buildToast();
}

void TileEditorPage::setupShortcuts() {
    const auto text_editing = []() {
        return qobject_cast<QLineEdit*>(QApplication::focusWidget()) != nullptr;
    };
    auto add_shortcut = [this](const QKeySequence& sequence, std::function<void()> handler) {
        auto* shortcut = new QShortcut(sequence, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this,
                [handler = std::move(handler)]() { handler(); });
    };
    add_shortcut(QKeySequence::Undo, [this, text_editing]() {
        if (text_editing()) return;
        undo();
    });
    add_shortcut(QKeySequence::Redo, [this, text_editing]() {
        if (text_editing()) return;
        redo();
    });
    add_shortcut(QKeySequence::Save, [this]() { publish(); });
    add_shortcut(QKeySequence(Qt::Key_Delete), [this, text_editing]() {
        if (text_editing()) return;
        if (currentTile() != nullptr) deleteTile();
    });
    add_shortcut(QKeySequence(Qt::Key_Escape), [this]() {
        if (palette_is_open_) closePalette();
    });
}

void TileEditorPage::buildPageHeader(QWidget* root) {
    Q_UNUSED(root);
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("tilePageHeader"));
    auto* layout = new QHBoxLayout(header);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    layout->addStretch(1);

    auto* hint = new QLabel(QStringLiteral("双端同源 · 手机只读"), header);
    hint->setObjectName(QStringLiteral("tilePageChip"));
    layout->addWidget(hint, 0, Qt::AlignVCenter);

    save_button_ = new QPushButton(QStringLiteral("保存并下发"), header);
    save_button_->setObjectName(QStringLiteral("tileSaveButton"));
    save_button_->setAccessibleName(QStringLiteral("保存并下发磁贴板"));
    save_button_->setCursor(Qt::PointingHandCursor);
    connect(save_button_, &QPushButton::clicked, this, &TileEditorPage::publish);
    layout->addWidget(save_button_, 0, Qt::AlignVCenter);
    if (auto* page_layout = QWidget::layout()) page_layout->addWidget(header);
}

void TileEditorPage::buildBoardRail(QWidget* root) {
    Q_UNUSED(root);
    auto* rail = new QFrame(this);
    rail->setObjectName(QStringLiteral("tileRail"));
    rail->setFrameShape(QFrame::NoFrame);
    rail->setFixedWidth(238);
    auto* layout = new QVBoxLayout(rail);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setContentsMargins(2, 0, 2, 0);
    auto* title = new QLabel(QStringLiteral("磁贴板"), rail);
    title->setObjectName(QStringLiteral("tileHeading"));
    head->addWidget(title);
    head->addStretch(1);
    new_board_button_ = new QPushButton(QStringLiteral("＋"), rail);
    new_board_button_->setObjectName(QStringLiteral("tileNewBoard"));
    new_board_button_->setAccessibleName(QStringLiteral("新建磁贴板"));
    new_board_button_->setToolTip(QStringLiteral("新建空磁贴板"));
    new_board_button_->setFixedSize(28, 28);
    new_board_button_->setCursor(Qt::PointingHandCursor);
    connect(new_board_button_, &QPushButton::clicked, this, &TileEditorPage::addBoard);
    head->addWidget(new_board_button_);
    layout->addLayout(head);

    board_count_label_ = new QLabel(QStringLiteral("0 块 · 双端同源"), rail);
    board_count_label_->setObjectName(QStringLiteral("tileBoardMeta"));
    layout->addWidget(board_count_label_);

    board_list_ = new QListWidget(rail);
    board_list_->setObjectName(QStringLiteral("tileBoardList"));
    board_list_->setAccessibleName(QStringLiteral("磁贴板列表"));
    board_list_->setFrameShape(QFrame::NoFrame);
    board_list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    board_list_->setSelectionMode(QAbstractItemView::SingleSelection);
    board_list_->setSpacing(4);
    layout->addWidget(board_list_, 1);
    connect(board_list_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= draft_.boards.size()) return;
        setSelection(draft_.boards[row].id, 0);
    });

    auto* new_bottom = new QPushButton(QStringLiteral("＋  新建空磁贴板"), rail);
    new_bottom->setObjectName(QStringLiteral("tileNewBoardBottom"));
    new_bottom->setAccessibleName(QStringLiteral("新建空磁贴板"));
    new_bottom->setCursor(Qt::PointingHandCursor);
    connect(new_bottom, &QPushButton::clicked, this, &TileEditorPage::addBoard);
    layout->addWidget(new_bottom);
}

void TileEditorPage::buildCanvas(QWidget* root) {
    Q_UNUSED(root);
    canvas_card_ = new QFrame(this);
    canvas_card_->setObjectName(QStringLiteral("tileCard"));
    canvas_card_->setFrameShape(QFrame::NoFrame);
    auto* layout = new QVBoxLayout(canvas_card_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* toolbar = new QWidget(canvas_card_);
    toolbar->setFixedHeight(48);
    auto* tools = new QHBoxLayout(toolbar);
    tools->setContentsMargins(10, 0, 10, 0);
    tools->setSpacing(3);

    add_button_ = new QToolButton(toolbar);
    add_button_->setObjectName(QStringLiteral("tileAddButton"));
    add_button_->setText(QStringLiteral("＋ 添加"));
    add_button_->setAccessibleName(QStringLiteral("添加磁贴"));
    add_button_->setCursor(Qt::PointingHandCursor);
    add_button_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    connect(add_button_, &QToolButton::clicked, this, [this]() { openPalette(); });
    tools->addWidget(add_button_);

    auto make_sep = [toolbar]() {
        auto* sep = new QFrame(toolbar);
        sep->setObjectName(QStringLiteral("tileDivider"));
        sep->setFixedSize(1, 18);
        return sep;
    };
    tools->addSpacing(5);
    tools->addWidget(make_sep());
    tools->addSpacing(3);

    undo_button_ = new QToolButton(toolbar);
    undo_button_->setObjectName(QStringLiteral("tileToolbarButton"));
    undo_button_->setText(QStringLiteral("↶"));
    undo_button_->setToolTip(QStringLiteral("撤销 Ctrl+Z"));
    undo_button_->setAccessibleName(QStringLiteral("撤销"));
    undo_button_->setCursor(Qt::PointingHandCursor);
    connect(undo_button_, &QToolButton::clicked, this, &TileEditorPage::undo);
    tools->addWidget(undo_button_);

    redo_button_ = new QToolButton(toolbar);
    redo_button_->setObjectName(QStringLiteral("tileToolbarButton"));
    redo_button_->setText(QStringLiteral("↷"));
    redo_button_->setToolTip(QStringLiteral("重做 Ctrl+Y"));
    redo_button_->setAccessibleName(QStringLiteral("重做"));
    redo_button_->setCursor(Qt::PointingHandCursor);
    connect(redo_button_, &QToolButton::clicked, this, &TileEditorPage::redo);
    tools->addWidget(redo_button_);

    tools->addSpacing(5);
    tools->addWidget(make_sep());
    tools->addSpacing(3);

    auto* minus = new QToolButton(toolbar);
    minus->setObjectName(QStringLiteral("tileToolbarButton"));
    minus->setText(QStringLiteral("−"));
    minus->setAccessibleName(QStringLiteral("缩小"));
    minus->setCursor(Qt::PointingHandCursor);
    connect(minus, &QToolButton::clicked, this, [this]() {
        if (canvas_ == nullptr) return;
        canvas_->set_zoom(canvas_->zoom() - 0.1);
        zoom_label_->setText(QStringLiteral("%1%").arg(qRound(canvas_->zoom() * 100)));
    });
    tools->addWidget(minus);
    zoom_label_ = new QLabel(QStringLiteral("100%"), toolbar);
    zoom_label_->setObjectName(QStringLiteral("tileToolbarState"));
    zoom_label_->setFixedWidth(34);
    zoom_label_->setAlignment(Qt::AlignCenter);
    tools->addWidget(zoom_label_);
    auto* plus = new QToolButton(toolbar);
    plus->setObjectName(QStringLiteral("tileToolbarButton"));
    plus->setText(QStringLiteral("＋"));
    plus->setAccessibleName(QStringLiteral("放大"));
    plus->setCursor(Qt::PointingHandCursor);
    connect(plus, &QToolButton::clicked, this, [this]() {
        if (canvas_ == nullptr) return;
        canvas_->set_zoom(canvas_->zoom() + 0.1);
        zoom_label_->setText(QStringLiteral("%1%").arg(qRound(canvas_->zoom() * 100)));
    });
    tools->addWidget(plus);
    auto* fit = new QToolButton(toolbar);
    fit->setObjectName(QStringLiteral("tileToolbarButton"));
    fit->setText(QStringLiteral("适应"));
    fit->setAccessibleName(QStringLiteral("适应画布"));
    fit->setCursor(Qt::PointingHandCursor);
    connect(fit, &QToolButton::clicked, this, [this]() {
        if (canvas_ == nullptr) return;
        auto* scroll = findChild<QScrollArea*>(QStringLiteral("tileCanvasScroll"));
        const QSize viewport = scroll != nullptr ? scroll->viewport()->size() : QSize();
        const qreal fitted = canvas_->fit_zoom(viewport.width(), viewport.height());
        canvas_->set_zoom(fitted);
        zoom_label_->setText(QStringLiteral("%1%").arg(qRound(fitted * 100)));
    });
    tools->addWidget(fit);

    tools->addSpacing(5);
    tools->addWidget(make_sep());
    tools->addSpacing(3);
    grid_button_ = new QToolButton(toolbar);
    grid_button_->setObjectName(QStringLiteral("tileToolbarButton"));
    grid_button_->setIcon(tintedIcon(QStringLiteral("grid"), QColor(QStringLiteral("#8A8D96"))));
    grid_button_->setToolTip(QStringLiteral("网格参考线"));
    grid_button_->setAccessibleName(QStringLiteral("网格参考线"));
    grid_button_->setCheckable(true);
    grid_button_->setChecked(true);
    grid_button_->setCursor(Qt::PointingHandCursor);
    connect(grid_button_, &QToolButton::toggled, this, [this](bool checked) {
        if (canvas_ != nullptr) canvas_->set_show_grid(checked);
    });
    tools->addWidget(grid_button_);
    tools->addStretch(1);
    toolbar_state_label_ = new QLabel(QStringLiteral("草稿已保存"), toolbar);
    toolbar_state_label_->setObjectName(QStringLiteral("tileToolbarState"));
    tools->addWidget(toolbar_state_label_);
    layout->addWidget(toolbar);

    auto* scroll = new QScrollArea(canvas_card_);
    scroll->setObjectName(QStringLiteral("tileCanvasScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    canvas_ = new TileCanvas(scroll);
    scroll->setWidget(canvas_);
    layout->addWidget(scroll, 1);
    connect(canvas_, &TileCanvas::tileSelected, this, [this](int tile_id) {
        selectTile(static_cast<std::uint16_t>(tile_id));
    });
    connect(canvas_, &TileCanvas::tileMoved, this, [this](int tile_id, int row, int col) {
        moveTile(static_cast<std::uint16_t>(tile_id), row, col);
    });
    connect(canvas_, &TileCanvas::slotActivated, this, [this](int row, int col) {
        openPalette(QPoint(col, row));
    });
    connect(canvas_, &TileCanvas::appDropped, this, [this](int index, int row, int col) {
        if (index >= 0 && index < apps_.size()) {
            addAppAt(apps_[index], QPoint(col, row));
        }
    });

    auto* status = new QWidget(canvas_card_);
    status->setFixedHeight(34);
    auto* status_layout = new QHBoxLayout(status);
    status_layout->setContentsMargins(12, 0, 12, 0);
    status_layout->setSpacing(9);
    status_label_ = new QLabel(status);
    status_label_->setObjectName(QStringLiteral("tileStatusBar"));
    status_layout->addWidget(status_label_);
    auto* sep = new QFrame(status);
    sep->setObjectName(QStringLiteral("tileDivider"));
    sep->setFixedSize(1, 12);
    status_layout->addWidget(sep);
    canvas_meta_label_ = new QLabel(status);
    canvas_meta_label_->setObjectName(QStringLiteral("tileStatusBar"));
    status_layout->addWidget(canvas_meta_label_);
    status_layout->addStretch(1);
    auto* hint = new QLabel(QStringLiteral("拖拽移动 · 点击选中 · Ctrl+Z 撤销"), status);
    hint->setObjectName(QStringLiteral("tileStatusHint"));
    status_layout->addWidget(hint);
    layout->addWidget(status);

    canvas_card_->installEventFilter(this);
}

void TileEditorPage::buildInspector(QWidget* root) {
    Q_UNUSED(root);
    inspector_card_ = new QFrame(this);
    inspector_card_->setObjectName(QStringLiteral("tileCard"));
    inspector_card_->setFrameShape(QFrame::NoFrame);
    inspector_card_->setFixedWidth(300);
    auto* layout = new QVBoxLayout(inspector_card_);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(0);

    inspector_stack_ = new QStackedWidget(inspector_card_);
    layout->addWidget(inspector_stack_, 1);
    buildBoardInspector();
    buildTileInspector();
}

void TileEditorPage::buildBoardInspector() {
    auto* scroll = new QScrollArea(inspector_stack_);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    board_page_ = new QWidget(scroll);
    auto* layout = new QVBoxLayout(board_page_);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(10);

    layout->addWidget(make_section_title(board_page_, QStringLiteral("磁贴板属性")));
    auto* thumb_frame = new QFrame(board_page_);
    thumb_frame->setObjectName(QStringLiteral("tilePreviewStage"));
    auto* thumb_layout = new QVBoxLayout(thumb_frame);
    thumb_layout->setContentsMargins(8, 8, 8, 8);
    board_thumb_ = new TileThumbWidget(thumb_frame);
    board_thumb_->setFixedHeight(100);
    thumb_layout->addWidget(board_thumb_);
    layout->addWidget(thumb_frame);

    board_name_edit_ = new QLineEdit(board_page_);
    board_name_edit_->setAccessibleName(QStringLiteral("磁贴板名称"));
    board_name_edit_->setPlaceholderText(QStringLiteral("磁贴板名称"));
    connect(board_name_edit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        auto* board = currentBoard();
        if (board == nullptr) return;
        if (!text_snapshot_open_) {
            pushUndo();
            text_snapshot_open_ = true;
        }
        board->name = text;
        markDirty(true);
        if (canvas_ != nullptr) canvas_->set_board_name(text);
        rebuildBoards();
    });
    connect(board_name_edit_, &QLineEdit::editingFinished, this,
            [this]() { text_snapshot_open_ = false; });
    layout->addWidget(make_labeled_field(board_page_, QStringLiteral("磁贴板名称"),
                                         board_name_edit_));

    auto* columns_holder = new QWidget(board_page_);
    auto* columns_layout = new QVBoxLayout(columns_holder);
    columns_layout->setContentsMargins(0, 0, 0, 0);
    columns_layout->setSpacing(4);
    columns_segment_ = makeSegmented(
        columns_holder,
        {{QStringLiteral("2"), QStringLiteral("2")}, {QStringLiteral("3"), QStringLiteral("3")},
         {QStringLiteral("4"), QStringLiteral("4")}, {QStringLiteral("5"), QStringLiteral("5")},
         {QStringLiteral("6"), QStringLiteral("6")}},
        QStringLiteral("4"), QStringLiteral("tileColumnsSegment"),
        QStringLiteral("磁贴板列数"), [this](const QString& value) { setColumns(value.toInt()); });
    columns_layout->addWidget(columns_segment_);
    layout->addWidget(make_labeled_field(board_page_, QStringLiteral("列数"), columns_holder));

    default_check_ = new QCheckBox(QStringLiteral("设为 PC 默认板"), board_page_);
    default_check_->setAccessibleName(QStringLiteral("设为 PC 默认板"));
    connect(default_check_, &QCheckBox::clicked, this, [this](bool checked) {
        setDefaultBoard(checked);
    });
    layout->addWidget(make_labeled_field(board_page_, QStringLiteral("默认板"), default_check_));

    auto* stats = new QWidget(board_page_);
    auto* stats_layout = new QGridLayout(stats);
    stats_layout->setContentsMargins(0, 0, 0, 0);
    stats_layout->setHorizontalSpacing(6);
    stats_layout->setVerticalSpacing(6);
    const QStringList keys = {QStringLiteral("磁贴"), QStringLiteral("列"),
                              QStringLiteral("行"), QStringLiteral("上限")};
    for (int i = 0; i < keys.size(); ++i) {
        stats_layout->addWidget(make_stat_box(stats, keys[i], &board_stats_[i]), i / 2, i % 2);
    }
    layout->addWidget(stats);

    delete_board_button_ = new QPushButton(QStringLiteral("删除磁贴板"), board_page_);
    delete_board_button_->setObjectName(QStringLiteral("tileDangerLink"));
    delete_board_button_->setCursor(Qt::PointingHandCursor);
    connect(delete_board_button_, &QPushButton::clicked, this, &TileEditorPage::deleteBoard);
    layout->addWidget(delete_board_button_);
    layout->addStretch(1);
    scroll->setWidget(board_page_);
    inspector_stack_->addWidget(scroll);
}

void TileEditorPage::buildTileInspector() {
    auto* scroll = new QScrollArea(inspector_stack_);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tile_page_ = new QWidget(scroll);
    auto* layout = new QVBoxLayout(tile_page_);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(10);

    layout->addWidget(make_section_title(tile_page_, QStringLiteral("磁贴属性")));
    auto* preview = new QFrame(tile_page_);
    preview->setObjectName(QStringLiteral("tilePreviewStage"));
    preview->setFixedHeight(172);
    auto* preview_layout = new QVBoxLayout(preview);
    preview_layout->setContentsMargins(6, 6, 6, 6);
    tile_preview_ = new TilePreviewWidget(preview);
    preview_layout->addWidget(tile_preview_, 1);
    layout->addWidget(preview);
    tile_pos_label_ = new QLabel(tile_page_);
    tile_pos_label_->setObjectName(QStringLiteral("tileFieldNote"));
    layout->addWidget(tile_pos_label_);

    label_edit_ = new QLineEdit(tile_page_);
    label_edit_->setObjectName(QStringLiteral("tileLabelEdit"));
    label_edit_->setAccessibleName(QStringLiteral("磁贴标题"));
    label_edit_->setPlaceholderText(QStringLiteral("磁贴标题"));
    connect(label_edit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        auto* tile = currentTile();
        if (tile == nullptr) return;
        if (!text_snapshot_open_) {
            pushUndo();
            text_snapshot_open_ = true;
        }
        tile->label = text;
        markDirty(true);
        if (canvas_ != nullptr) canvas_->update_tile(*tile);
        if (tile_preview_ != nullptr) tile_preview_->set_tile(*tile);
    });
    connect(label_edit_, &QLineEdit::editingFinished, this,
            [this]() { text_snapshot_open_ = false; });
    layout->addWidget(make_labeled_field(tile_page_, QStringLiteral("标题"), label_edit_));

    size_segment_ = makeSegmented(
        tile_page_,
        {{QStringLiteral("1×1"), QStringLiteral("1x1")},
         {QStringLiteral("2×1"), QStringLiteral("2x1")},
         {QStringLiteral("1×2"), QStringLiteral("1x2")},
         {QStringLiteral("2×2"), QStringLiteral("2x2")}},
        QStringLiteral("1x1"), QStringLiteral("tileSizeSegment"), QStringLiteral("磁贴尺寸"),
        [this](const QString& value) {
            const QStringList parts = value.split(QLatin1Char('x'));
            if (parts.size() == 2) resizeTile(parts[0].toInt(), parts[1].toInt());
        });
    layout->addWidget(make_labeled_field(tile_page_, QStringLiteral("尺寸"), size_segment_));

    auto* swatch_holder = new QWidget(tile_page_);
    auto* swatch_layout = new QGridLayout(swatch_holder);
    swatch_layout->setContentsMargins(0, 0, 0, 0);
    swatch_layout->setHorizontalSpacing(5);
    swatch_layout->setVerticalSpacing(5);
    for (int i = 0; i < static_cast<int>(kSwatches.size()); ++i) {
        auto* swatch = new QPushButton(swatch_holder);
        swatch->setObjectName(QStringLiteral("tileSwatch"));
        swatch->setFixedSize(24, 24);
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setCheckable(false);
        swatch->setToolTip(color_css(kSwatches[static_cast<std::size_t>(i)]));
        swatch->setAccessibleName(color_css(kSwatches[static_cast<std::size_t>(i)]));
        const auto argb = kSwatches[static_cast<std::size_t>(i)];
        connect(swatch, &QPushButton::clicked, this, [this, argb]() { setTileColor(argb); });
        swatches_.push_back(swatch);
        swatch_layout->addWidget(swatch, i / 6, i % 6);
    }
    layout->addWidget(make_labeled_field(tile_page_, QStringLiteral("背景颜色"), swatch_holder));

    auto* icon_row = new QWidget(tile_page_);
    auto* icon_layout = new QHBoxLayout(icon_row);
    icon_layout->setContentsMargins(0, 0, 0, 0);
    icon_layout->setSpacing(8);
    icon_preview_ = new QLabel(icon_row);
    icon_preview_->setFixedSize(36, 36);
    icon_preview_->setAlignment(Qt::AlignCenter);
    icon_layout->addWidget(icon_preview_);
    auto* icon_copy = new QVBoxLayout();
    icon_copy->setContentsMargins(0, 0, 0, 0);
    icon_copy->setSpacing(1);
    auto* icon_title = new QLabel(QStringLiteral("图标"), icon_row);
    icon_title->setObjectName(QStringLiteral("tileFieldLabel"));
    icon_copy->addWidget(icon_title);
    icon_source_ = new QLabel(icon_row);
    icon_source_->setObjectName(QStringLiteral("tileFieldNote"));
    icon_source_->setWordWrap(true);
    icon_copy->addWidget(icon_source_);
    icon_layout->addLayout(icon_copy, 1);
    icon_button_ = new QPushButton(QStringLiteral("更换"), icon_row);
    icon_button_->setObjectName(QStringLiteral("tileOutline"));
    icon_button_->setCursor(Qt::PointingHandCursor);
    icon_button_->setFixedHeight(30);
    connect(icon_button_, &QPushButton::clicked, this, &TileEditorPage::chooseIcon);
    icon_layout->addWidget(icon_button_, 0, Qt::AlignVCenter);
    layout->addWidget(make_labeled_field(tile_page_, QStringLiteral("图标"), icon_row));

    action_segment_ = makeSegmented(
        tile_page_,
        {{QStringLiteral("应用"), QStringLiteral("app")},
         {QStringLiteral("文件"), QStringLiteral("path")},
         {QStringLiteral("网址"), QStringLiteral("url")},
         {QStringLiteral("无"), QStringLiteral("none")}},
        QStringLiteral("none"), QStringLiteral("tileActionSegment"), QStringLiteral("磁贴动作"),
        [this](const QString& value) { setActionKind(value); });
    layout->addWidget(make_labeled_field(tile_page_, QStringLiteral("动作"), action_segment_));

    auto* target_row = new QWidget(tile_page_);
    auto* target_layout = new QHBoxLayout(target_row);
    target_layout->setContentsMargins(0, 0, 0, 0);
    target_layout->setSpacing(6);
    target_edit_ = new QLineEdit(target_row);
    target_edit_->setAccessibleName(QStringLiteral("动作目标"));
    connect(target_edit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        auto* tile = currentTile();
        if (tile == nullptr) return;
        if (!text_snapshot_open_) {
            pushUndo();
            text_snapshot_open_ = true;
        }
        tile->action.target = text.trimmed();
        markDirty(true);
        if (canvas_ != nullptr) canvas_->update_tile(*tile);
        if (tile_preview_ != nullptr) tile_preview_->set_tile(*tile);
    });
    connect(target_edit_, &QLineEdit::editingFinished, this,
            [this]() { text_snapshot_open_ = false; });
    target_layout->addWidget(target_edit_, 1);
    browse_button_ = new QPushButton(QStringLiteral("浏览"), target_row);
    browse_button_->setObjectName(QStringLiteral("tileOutline"));
    browse_button_->setCursor(Qt::PointingHandCursor);
    browse_button_->setFixedHeight(30);
    connect(browse_button_, &QPushButton::clicked, this, [this]() {
        auto* tile = currentTile();
        if (tile == nullptr) return;
        if (tile->action.kind == QLatin1String("path")) {
            const QString path = QFileDialog::getExistingDirectory(
                this, QStringLiteral("选择文件夹"), tile->action.target);
            if (!path.isEmpty()) {
                tile->action.target = QDir::toNativeSeparators(path);
                if (tile->label.isEmpty()) tile->label = QFileInfo(path).fileName();
                markDirty();
                rebuildInspector();
                rebuildCanvas();
            }
            return;
        }
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择应用或文件"), tile->action.target,
            QStringLiteral("应用 (*.exe *.lnk);;所有文件 (*.*)"));
        if (!path.isEmpty()) {
            tile->action.target = QDir::toNativeSeparators(path);
            if (tile->label.isEmpty()) tile->label = QFileInfo(path).completeBaseName();
            markDirty();
            rebuildInspector();
            rebuildCanvas();
        }
    });
    target_layout->addWidget(browse_button_);
    layout->addWidget(make_labeled_field(tile_page_, QStringLiteral("目标"), target_row));

    test_button_ = new QPushButton(QStringLiteral("▶  在 PC 上试运行"), tile_page_);
    test_button_->setObjectName(QStringLiteral("tileTestLink"));
    test_button_->setAccessibleName(QStringLiteral("在 PC 上试运行"));
    test_button_->setCursor(Qt::PointingHandCursor);
    connect(test_button_, &QPushButton::clicked, this, [this]() {
        auto* tile = currentTile();
        if (tile == nullptr || controller_ == nullptr) return;
        const auto result = controller_->testTileAction(tile->action);
        QString text;
        switch (result) {
            case 0: text = QStringLiteral("已在 PC 上执行「%1」").arg(tile->label); break;
            case 1: text = QStringLiteral("目标不存在，请检查路径或应用"); break;
            case 2: text = QStringLiteral("动作被拒绝（仅允许配置内的应用/文件/HTTP(S)）"); break;
            case 4: text = QStringLiteral("PC 忙，请稍后重试"); break;
            default: text = QStringLiteral("执行失败"); break;
        }
        showToast(text);
    });
    layout->addWidget(test_button_);

    live_teaser_ = new QLabel(
        QStringLiteral("动态磁贴 · 0.48\n时钟 / 应用状态 / 系统指标 / 媒体 / 天气；"
                       "无数据时回退静态外观。"),
        tile_page_);
    live_teaser_->setObjectName(QStringLiteral("tileFieldNote"));
    live_teaser_->setWordWrap(true);
    layout->addWidget(live_teaser_);

    delete_tile_button_ = new QPushButton(QStringLiteral("删除磁贴"), tile_page_);
    delete_tile_button_->setObjectName(QStringLiteral("tileDangerLink"));
    delete_tile_button_->setCursor(Qt::PointingHandCursor);
    connect(delete_tile_button_, &QPushButton::clicked, this, &TileEditorPage::deleteTile);
    layout->addWidget(delete_tile_button_);
    layout->addStretch(1);
    scroll->setWidget(tile_page_);
    inspector_stack_->addWidget(scroll);
}

void TileEditorPage::buildPalette() {
    palette_widget_ = new TilePalette(controller_, canvas_card_);
    palette_ = palette_widget_;
    palette_->hide();
    add_shadow(palette_, 32, 12);
    connect(palette_widget_, &TilePalette::appChosen, this, [this](int index) {
        if (index < 0 || index >= apps_.size()) return;
        const auto app = apps_[index];
        const QPoint slot = pending_slot_;
        closePalette();
        addAppAt(app, slot);
    });
    connect(palette_widget_, &TilePalette::filesRequested, this, [this]() {
        const QPoint slot = pending_slot_;
        closePalette();
        chooseFileTile(slot);
    });
    connect(palette_widget_, &TilePalette::foldersRequested, this, [this]() {
        const QPoint slot = pending_slot_;
        closePalette();
        chooseFolderTile(slot);
    });
    connect(palette_widget_, &TilePalette::urlRequested, this, [this](const QString& url) {
        const QPoint slot = pending_slot_;
        closePalette();
        fennec::domain::TileAction action;
        action.kind = QStringLiteral("url");
        action.target = url;
        addTile(action, QUrl(url).host(), {}, slot);
    });
    connect(palette_widget_, &TilePalette::closed, this, &TileEditorPage::closePalette);
}

void TileEditorPage::buildEmptyPanel() {
    empty_panel_ = new QFrame(canvas_card_);
    empty_panel_->setObjectName(QStringLiteral("tileEmptyPanel"));
    empty_panel_->setFixedSize(420, 396);
    auto* layout = new QVBoxLayout(empty_panel_);
    layout->setContentsMargins(26, 24, 26, 22);
    layout->setSpacing(7);
    layout->addStretch(1);
    auto* icon = iconLabel(QStringLiteral("grid"), QColor(kAccent), 28);
    icon->setAlignment(Qt::AlignCenter);
    layout->addWidget(icon, 0, Qt::AlignHCenter);
    layout->addSpacing(5);
    empty_title_ = new QLabel(QStringLiteral("从第一块磁贴开始"), empty_panel_);
    empty_title_->setObjectName(QStringLiteral("tileEmptyTitle"));
    empty_title_->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty_title_);
    auto* body = new QLabel(
        QStringLiteral("把应用、文件或网址拖进画布；磁贴会按网格吸附，手机上实时可见。"),
        empty_panel_);
    body->setObjectName(QStringLiteral("tileEmptyBody"));
    body->setAlignment(Qt::AlignCenter);
    body->setWordWrap(true);
    layout->addWidget(body);
    layout->addSpacing(8);
    auto* actions = new QHBoxLayout();
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(8);
    actions->addStretch(1);
    empty_add_button_ = new QPushButton(QStringLiteral("＋  添加磁贴"), empty_panel_);
    empty_add_button_->setObjectName(QStringLiteral("tileEmptyPrimary"));
    empty_add_button_->setCursor(Qt::PointingHandCursor);
    connect(empty_add_button_, &QPushButton::clicked, this, [this]() { openPalette(); });
    actions->addWidget(empty_add_button_);
    empty_template_button_ = new QPushButton(QStringLiteral("使用「常用工具」模板"), empty_panel_);
    empty_template_button_->setObjectName(QStringLiteral("tileEmptyOutline"));
    empty_template_button_->setCursor(Qt::PointingHandCursor);
    connect(empty_template_button_, &QPushButton::clicked, this, &TileEditorPage::addTemplate);
    actions->addWidget(empty_template_button_);
    actions->addStretch(1);
    layout->addLayout(actions);
    auto* hint = new QLabel(QStringLiteral("也可以直接在右侧属性面板配置空磁贴。"), empty_panel_);
    hint->setObjectName(QStringLiteral("tileEmptyHint"));
    hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(hint);
    layout->addStretch(1);
    empty_panel_->hide();
    add_shadow(empty_panel_, 36, 14);
}

void TileEditorPage::buildToast() {
    toast_ = new QFrame(this);
    toast_->setObjectName(QStringLiteral("tileToast"));
    auto* layout = new QHBoxLayout(toast_);
    layout->setContentsMargins(13, 7, 10, 7);
    layout->setSpacing(8);
    toast_text_ = new QLabel(toast_);
    toast_text_->setObjectName(QStringLiteral("tileToastText"));
    layout->addWidget(toast_text_, 1);
    toast_action_ = new QPushButton(QStringLiteral("撤销"), toast_);
    toast_action_->setObjectName(QStringLiteral("tileToastAction"));
    toast_action_->setCursor(Qt::PointingHandCursor);
    toast_action_->hide();
    layout->addWidget(toast_action_);
    auto* close = new QPushButton(QStringLiteral("✕"), toast_);
    close->setObjectName(QStringLiteral("tileToastClose"));
    close->setCursor(Qt::PointingHandCursor);
    close->setAccessibleName(QStringLiteral("关闭提示"));
    connect(close, &QPushButton::clicked, this, [this]() { toast_->hide(); });
    layout->addWidget(close);
    connect(toast_action_, &QPushButton::clicked, this, [this]() {
        toast_->hide();
        undo();
    });
    toast_->hide();
    add_shadow(toast_, 24, 8);
}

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

void TileEditorPage::rebuildBoards() {
    if (board_list_ == nullptr) return;
    const QSignalBlocker blocker(board_list_);
    board_list_->clear();
    for (int i = 0; i < draft_.boards.size(); ++i) {
        const auto& board = draft_.boards[i];
        auto* item = new QListWidgetItem(
            QStringLiteral("%1 · %2 列 · %3 磁贴").arg(board.name).arg(board.columns).arg(board.tiles.size()),
            board_list_);
        item->setSizeHint(QSize(0, 64));
        item->setData(Qt::UserRole, board.id);
        auto* card = new BoardCardWidget(board, board.id == draft_.default_board_id, dark_,
                                         board_list_);
        card->set_selected(board.id == selected_board_id_);
        const QString board_id = board.id;
        card->set_click_handler([this, board_id]() {
            const int index = boardIndex(board_id);
            const QSignalBlocker signal_blocker(board_list_);
            board_list_->setCurrentRow(index);
            setSelection(board_id, 0);
        });
        card->set_menu_handler([this, board_id](QPoint global_pos) {
            const int index = boardIndex(board_id);
            const QSignalBlocker signal_blocker(board_list_);
            board_list_->setCurrentRow(index);
            setSelection(board_id, 0);
            QMenu menu(this);
            auto* rename = menu.addAction(QStringLiteral("重命名"));
            auto* duplicate = menu.addAction(QStringLiteral("复制一份"));
            auto* make_default = menu.addAction(QStringLiteral("设为默认"));
            menu.addSeparator();
            auto* remove = menu.addAction(QStringLiteral("删除"));
            const auto* chosen = menu.exec(global_pos);
            if (chosen == rename) {
                bool ok = false;
                const QString text = QInputDialog::getText(
                    this, QStringLiteral("重命名磁贴板"), QStringLiteral("名称"),
                    QLineEdit::Normal, currentBoard() != nullptr ? currentBoard()->name : QString(),
                    &ok);
                if (ok && !text.trimmed().isEmpty()) {
                    pushUndo();
                    currentBoard()->name = text.trimmed();
                    markDirty();
                    rebuildBoards();
                    rebuildCanvas();
                    rebuildInspector();
                }
            } else if (chosen == duplicate) {
                duplicateBoard();
            } else if (chosen == make_default) {
                setDefaultBoard(true);
            } else if (chosen == remove) {
                deleteBoard();
            }
        });
        board_list_->setItemWidget(item, card);
    }
    if (board_list_->count() > 0) {
        const int index = boardIndex(selected_board_id_);
        board_list_->setCurrentRow(index >= 0 ? index : 0);
    }
    if (board_count_label_ != nullptr) {
        board_count_label_->setText(
            QStringLiteral("%1 块 · 双端同源").arg(draft_.boards.size()));
    }
}

void TileEditorPage::rebuildCanvas() {
    if (canvas_ == nullptr) return;
    const auto* board = currentBoard();
    if (board == nullptr) {
        canvas_->set_board(fennec::domain::TileBoard{}, false, QStringLiteral("尚未创建磁贴板"), 0, {});
        canvas_->setProperty("tileBoardId", QString());
        if (empty_panel_ != nullptr) empty_panel_->hide();
        return;
    }

    const auto resolver = [this](TileButton* button, const fennec::domain::TileItem& tile) {
        if (controller_ == nullptr || !controller_->tileIconPreviewAvailable()) return;
        const QString icon_id = fennec::domain::tile_icon_id(tile);
        const QString source = fennec::domain::tile_icon_source(tile);
        QPointer<TileButton> guard(button);
        controller_->requestTileIconPreview(
            icon_id, source, [guard](std::optional<std::string> png, bool error) {
                if (!guard || error || !png.has_value()) return;
                const QPixmap pixmap = pixmap_from_png(*png);
                if (!pixmap.isNull()) guard->set_tile_icon(pixmap);
            });
    };
    const QString sync_text =
        dirty_ ? QStringLiteral("保存后同步到手机")
               : (base_revision_ > 0 ? QStringLiteral("已发布 rev %1").arg(base_revision_)
                                     : QStringLiteral("尚未发布"));
    canvas_->set_board(*board, board->id == draft_.default_board_id, sync_text,
                       selected_tile_id_, resolver);
    canvas_->setProperty("tileBoardId", board->id);

    if (status_label_ != nullptr) {
        int rows = kMinRows;
        for (const auto& tile : board->tiles) rows = std::max(rows, tile.row + tile.span_h);
        status_label_->setText(
            QStringLiteral("%1 · %2 列 × %3 行 · %4/64 磁贴")
                .arg(board->name.isEmpty() ? QStringLiteral("未命名板") : board->name)
                .arg(board->columns)
                .arg(rows)
                .arg(board->tiles.size()));
    }
    if (empty_panel_ != nullptr) {
        const bool show = board->tiles.isEmpty() && !palette_is_open_;
        empty_panel_->setVisible(show);
        if (show) {
            updateEmptyPanelGeometry();
            empty_panel_->raise();
        }
    }
}

void TileEditorPage::rebuildInspector() {
    if (inspector_stack_ == nullptr) return;
    const auto* board = currentBoard();
    const auto* tile = currentTile();
    if (tile == nullptr) {
        inspector_stack_->setCurrentIndex(0);
        if (board == nullptr) {
            if (board_name_edit_ != nullptr) board_name_edit_->setEnabled(false);
            if (delete_board_button_ != nullptr) delete_board_button_->setEnabled(false);
            return;
        }
        if (board_name_edit_ != nullptr) {
            const QSignalBlocker blocker(board_name_edit_);
            board_name_edit_->setEnabled(true);
            board_name_edit_->setText(board->name);
            board_name_edit_->setCursorPosition(0);
        }
        if (board_thumb_ != nullptr) board_thumb_->set_board(*board);
        if (columns_segment_ != nullptr) {
            setSegmentedCurrent(columns_segment_, QString::number(board->columns));
        }
        if (default_check_ != nullptr) {
            const QSignalBlocker blocker(default_check_);
            default_check_->setChecked(board->id == draft_.default_board_id);
        }
        if (delete_board_button_ != nullptr) delete_board_button_->setEnabled(draft_.boards.size() > 1);
        int rows = kMinRows;
        for (const auto& item : board->tiles) rows = std::max(rows, item.row + item.span_h);
        const QString values[4] = {
            QString::number(board->tiles.size()), QString::number(board->columns),
            QString::number(rows), QStringLiteral("64")};
        for (int i = 0; i < 4; ++i) {
            if (board_stats_[i] != nullptr) board_stats_[i]->setText(values[i]);
        }
        return;
    }

    inspector_stack_->setCurrentIndex(1);
    if (tile_preview_ != nullptr) tile_preview_->set_tile(*tile);
    if (tile_pos_label_ != nullptr) {
        tile_pos_label_->setText(QStringLiteral("位置 r%1 c%2 · 尺寸 %3 · id %4")
                                     .arg(tile->row)
                                     .arg(tile->col)
                                     .arg(QStringLiteral("%1×%2").arg(tile->span_w).arg(tile->span_h))
                                     .arg(tile->id));
    }
    if (label_edit_ != nullptr) {
        const QSignalBlocker blocker(label_edit_);
        label_edit_->setText(tile->label);
        label_edit_->setCursorPosition(0);
    }
    if (size_segment_ != nullptr) {
        setSegmentedCurrent(size_segment_, QStringLiteral("%1x%2").arg(tile->span_w).arg(tile->span_h));
    }
    for (int i = 0; i < swatches_.size() && i < static_cast<int>(kSwatches.size()); ++i) {
        const bool selected_color = tile->color_argb == kSwatches[static_cast<std::size_t>(i)];
        const QString border = selected_color ? QStringLiteral("2px solid #3482FF")
                                              : QStringLiteral("2px solid transparent");
        swatches_[i]->setStyleSheet(
            QStringLiteral("QPushButton#tileSwatch { background:%1; border:%2; border-radius:8px; }")
                .arg(color_css(kSwatches[static_cast<std::size_t>(i)]), border));
    }
    if (action_segment_ != nullptr) setSegmentedCurrent(action_segment_, tile->action.kind);
    if (target_edit_ != nullptr) {
        const QSignalBlocker blocker(target_edit_);
        target_edit_->setText(tile->action.target);
        target_edit_->setCursorPosition(0);
        target_edit_->home(true);
    }
    if (icon_source_ != nullptr) {
        if (tile->icon.startsWith(QLatin1String("asset:"))) {
            icon_source_->setText(QStringLiteral("自定义图片 · %1").arg(tile->icon.mid(6)));
        } else if (tile->icon.startsWith(QLatin1String("builtin:"))) {
            icon_source_->setText(QStringLiteral("内置图标 · %1").arg(tile->icon.mid(8)));
        } else if (tile->action.kind == QLatin1String("url")) {
            icon_source_->setText(QStringLiteral("自动 · 网址 favicon"));
        } else {
            icon_source_->setText(QStringLiteral("自动 · Windows 应用/文件图标"));
        }
    }
    refreshActionControls();
    refreshInspectorIcon();
}

void TileEditorPage::refreshInspectorIcon() {
    const auto* tile = currentTile();
    if (tile == nullptr || icon_preview_ == nullptr) {
        if (tile_preview_ != nullptr) tile_preview_->set_tile(fennec::domain::TileItem{});
        return;
    }
    const QColor color = QColor::fromRgba(tile->color_argb);
    icon_preview_->setPixmap(initial_pixmap(color, 36));
    if (tile_preview_ != nullptr) {
        tile_preview_->set_tile(*tile);
        tile_preview_->set_tile_icon({});
    }
    if (controller_ == nullptr || !controller_->tileIconPreviewAvailable()) return;

    const QString icon_id = fennec::domain::tile_icon_id(*tile);
    const QString source = fennec::domain::tile_icon_source(*tile);
    QPointer<QLabel> label_guard(icon_preview_);
    QPointer<TilePreviewWidget> preview_guard(tile_preview_);
    controller_->requestTileIconPreview(
        icon_id, source, [label_guard, preview_guard](std::optional<std::string> png, bool error) {
            if (error || !png.has_value()) return;
            const QPixmap pixmap = pixmap_from_png(*png);
            if (pixmap.isNull()) return;
            if (label_guard) {
                label_guard->setPixmap(pixmap.scaled(QSize(36, 36), Qt::KeepAspectRatio,
                                                     Qt::SmoothTransformation));
            }
            if (preview_guard) preview_guard->set_tile_icon(pixmap);
        });
}

void TileEditorPage::refreshActionControls() {
    const auto* tile = currentTile();
    if (tile == nullptr) return;
    const QString kind = tile->action.kind;
    QString placeholder;
    if (kind == QLatin1String("app")) {
        placeholder = QStringLiteral("应用路径或 AUMID / 快捷方式");
    } else if (kind == QLatin1String("path")) {
        placeholder = QStringLiteral("C:\\路径\\文件或文件夹");
    } else if (kind == QLatin1String("url")) {
        placeholder = QStringLiteral("https://…（仅 http / https）");
    } else {
        placeholder = QStringLiteral("该磁贴不执行动作");
    }
    const bool has_action = kind != QLatin1String("none");
    if (target_edit_ != nullptr) {
        target_edit_->setPlaceholderText(placeholder);
        target_edit_->setEnabled(has_action);
    }
    if (browse_button_ != nullptr) {
        browse_button_->setEnabled(kind == QLatin1String("app") || kind == QLatin1String("path"));
    }
    if (test_button_ != nullptr) test_button_->setEnabled(has_action);
    if (icon_button_ != nullptr) icon_button_->setEnabled(true);
    if (live_teaser_ != nullptr) live_teaser_->setVisible(true);
}

void TileEditorPage::refreshHeader() {
    if (board_count_label_ != nullptr) {
        board_count_label_->setText(QStringLiteral("%1 块 · 双端同源").arg(draft_.boards.size()));
    }
    refreshDirtyUi();
    refreshUndoUi();
}

void TileEditorPage::refreshDirtyUi() {
    if (toolbar_state_label_ != nullptr) {
        if (dirty_) {
            toolbar_state_label_->setText(draft_saved_ ? QStringLiteral("草稿已保存 · 待下发")
                                                       : QStringLiteral("有未保存更改"));
        } else {
            toolbar_state_label_->setText(
                QStringLiteral("已保存 · rev %1").arg(base_revision_));
        }
    }
    if (save_button_ != nullptr) {
        save_button_->setText(dirty_ ? QStringLiteral("保存并下发 ●")
                                     : QStringLiteral("保存并下发"));
        save_button_->setEnabled(controller_ != nullptr);
    }
    if (canvas_meta_label_ != nullptr) {
        canvas_meta_label_->setText(
            dirty_ ? QStringLiteral("有未保存更改")
                   : QStringLiteral("已发布 revision %1").arg(base_revision_));
    }
}

void TileEditorPage::refreshUndoUi() {
    if (undo_button_ != nullptr) undo_button_->setEnabled(!undo_.empty());
    if (redo_button_ != nullptr) redo_button_->setEnabled(!redo_.empty());
}

void TileEditorPage::setSelection(const QString& board_id, std::uint16_t tile_id) {
    text_snapshot_open_ = false;
    if (board_id != selected_board_id_) {
        selected_board_id_ = board_id;
        selected_tile_id_ = tile_id;
        rebuildCanvas();
        rebuildBoards();
    } else {
        selected_tile_id_ = tile_id;
        if (canvas_ != nullptr) canvas_->set_selected_tile(tile_id);
    }
    rebuildInspector();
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

void TileEditorPage::pushUndo() {
    Snapshot snapshot;
    snapshot.layout = draft_;
    snapshot.board_id = selected_board_id_;
    snapshot.tile_id = selected_tile_id_;
    undo_.push_back(std::move(snapshot));
    if (undo_.size() > static_cast<std::size_t>(kUndoLimit)) undo_.erase(undo_.begin());
    redo_.clear();
    refreshUndoUi();
}

void TileEditorPage::snapshotTextEdit() {
    if (!text_snapshot_open_) {
        pushUndo();
        text_snapshot_open_ = true;
    }
}

void TileEditorPage::undo() {
    if (undo_.empty()) return;
    if (toast_ != nullptr) toast_->hide();
    Snapshot current;
    current.layout = draft_;
    current.board_id = selected_board_id_;
    current.tile_id = selected_tile_id_;
    redo_.push_back(std::move(current));

    const Snapshot snapshot = undo_.back();
    undo_.pop_back();
    restore(snapshot);
    dirty_ = true;
    draft_saved_ = false;
    scheduleAutosave();
    refreshDirtyUi();
    refreshUndoUi();
    showToast(QStringLiteral("已撤销上一步"));
}

void TileEditorPage::redo() {
    if (redo_.empty()) return;
    Snapshot current;
    current.layout = draft_;
    current.board_id = selected_board_id_;
    current.tile_id = selected_tile_id_;
    undo_.push_back(std::move(current));

    const Snapshot snapshot = redo_.back();
    redo_.pop_back();
    restore(snapshot);
    dirty_ = true;
    draft_saved_ = false;
    scheduleAutosave();
    refreshDirtyUi();
    refreshUndoUi();
    showToast(QStringLiteral("已重做"));
}

void TileEditorPage::restore(const Snapshot& snapshot) {
    draft_ = snapshot.layout;
    selected_board_id_ = snapshot.board_id;
    selected_tile_id_ = snapshot.tile_id;
    if (boardIndex(selected_board_id_) < 0) {
        selected_board_id_ = draft_.boards.isEmpty() ? QString() : draft_.boards.first().id;
        selected_tile_id_ = 0;
    }
    rebuildBoards();
    rebuildCanvas();
    rebuildInspector();
}

void TileEditorPage::markDirty(bool from_text) {
    Q_UNUSED(from_text);
    dirty_ = true;
    draft_saved_ = false;
    refreshDirtyUi();
    scheduleAutosave();
    if (canvas_ != nullptr && currentBoard() != nullptr) {
        const QString sync_text = QStringLiteral("保存后同步到手机");
        canvas_->set_sync_text(sync_text);
        canvas_->set_default(currentBoard()->id == draft_.default_board_id);
    }
}

void TileEditorPage::scheduleAutosave() {
    if (autosave_timer_ != nullptr) autosave_timer_->start();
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

void TileEditorPage::setActionKind(const QString& kind) {
    auto* tile = currentTile();
    if (tile == nullptr || tile->action.kind == kind) return;
    pushUndo();
    tile->action.kind = kind;
    if (kind == QLatin1String("none")) tile->action.target.clear();
    markDirty();
    if (canvas_ != nullptr) canvas_->update_tile(*tile);
    if (tile_preview_ != nullptr) tile_preview_->set_tile(*tile);
    refreshActionControls();
    refreshInspectorIcon();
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

void TileEditorPage::openPalette(QPoint slot) {
    if (controller_ == nullptr || palette_widget_ == nullptr) return;
    pending_slot_ = slot;
    if (!apps_loaded_) {
        apps_ = controller_->tileApps();
        recent_apps_.clear();
        for (const auto& board : draft_.boards) {
            for (const auto& tile : board.tiles) {
                if (tile.action.kind == QLatin1String("app")) {
                    rememberRecentApp(tile.action.target);
                }
            }
        }
        apps_loaded_ = true;
    }
    palette_widget_->set_apps(apps_, recent_apps_);
    palette_is_open_ = true;
    updatePaletteGeometry();
    palette_->show();
    palette_->raise();
    palette_widget_->focus_search();
    if (empty_panel_ != nullptr) empty_panel_->hide();
}

void TileEditorPage::closePalette() {
    palette_is_open_ = false;
    pending_slot_ = QPoint(-1, -1);
    if (palette_ != nullptr) palette_->hide();
    if (empty_panel_ != nullptr && currentBoard() != nullptr && currentBoard()->tiles.isEmpty()) {
        empty_panel_->show();
        updateEmptyPanelGeometry();
        empty_panel_->raise();
    }
}

void TileEditorPage::updatePaletteGeometry() {
    if (palette_ == nullptr || canvas_card_ == nullptr) return;
    const int top = 58;
    const int bottom = 42;
    const int height = std::max(260, canvas_card_->height() - top - bottom);
    palette_->setGeometry(12, top, 318, height);
}

void TileEditorPage::updateEmptyPanelGeometry() {
    if (empty_panel_ == nullptr || canvas_card_ == nullptr) return;
    const int top = 58;
    const int bottom = 42;
    const int available = canvas_card_->height() - top - bottom;
    const int width = std::min(420, std::max(280, canvas_card_->width() - 32));
    const int height = std::min(396, std::max(300, available - 16));
    empty_panel_->setFixedSize(width, height);
    empty_panel_->move((canvas_card_->width() - width) / 2,
                       top + std::max(0, (available - height) / 2));
}

void TileEditorPage::updateToastGeometry() {
    if (toast_ == nullptr) return;
    toast_->adjustSize();
    toast_->move((width() - toast_->width()) / 2, height() - toast_->height() - 18);
}

bool TileEditorPage::eventFilter(QObject* watched, QEvent* event) {
    if (watched == canvas_card_ && event->type() == QEvent::Resize) {
        updatePaletteGeometry();
        updateEmptyPanelGeometry();
    }
    return QWidget::eventFilter(watched, event);
}

void TileEditorPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updatePaletteGeometry();
    updateEmptyPanelGeometry();
    updateToastGeometry();
}

}  // namespace fennec::ui

#include "tile_editor_page.moc"