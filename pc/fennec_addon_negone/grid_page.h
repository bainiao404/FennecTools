// One scrollable page of the 4-column widget grid. GridCanvas owns card geometry,
// drag/drop and edit callbacks; GridPage supplies the scroll viewport.
#pragma once

#include <QJsonObject>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <vector>

#include "widget_context.h"

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;

namespace fennec::negone {

class NegoneLayout;
class WidgetFrame;

class GridCanvas final : public QWidget {
public:
    GridCanvas(NegoneLayout* layout, int page, WidgetEnvironment environment,
               std::function<void()> save, std::function<void(int)> on_wheel,
               std::function<void()> on_pages_changed, QWidget* parent = nullptr);

    void rebuild();
    void set_dark(bool dark);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void layout_cards();
    void resize_to_content();
    [[nodiscard]] bool cell_at(const QPoint& pos, int* x, int* y) const;
    [[nodiscard]] QRect cell_rect(int x, int y, int w, int h) const;
    void clear_drop();
    void drop_external_items(const QStringList& paths, int x, int y);
    void merge_widgets(const QString& dragged_id, const QString& target_id);
    void remove_widget(const QString& id, bool confirm = true);
    void resize_widget(const QString& id, int w, int h);
    void update_config(const QString& id, const QJsonObject& config);
    void move_widget(const QString& id, int x, int y);

    NegoneLayout* layout_ = nullptr;
    int page_ = 0;
    WidgetEnvironment environment_;
    std::function<void()> save_;
    std::function<void(int)> on_wheel_;
    std::function<void()> on_pages_changed_;
    std::vector<WidgetFrame*> frames_;

    int gap_ = 8;
    int cell_width_ = 0;
    int cell_height_ = 94;
    int max_rows_ = 6;

    bool drop_active_ = false;
    bool drop_valid_ = false;
    bool drop_external_ = false;
    bool drop_folder_item_ = false;
    QString drop_id_;
    int drop_x_ = 0;
    int drop_y_ = 0;
    int drop_w_ = 1;
    int drop_h_ = 1;
};

class GridPage final : public QScrollArea {
public:
    GridPage(NegoneLayout* layout, int page, WidgetEnvironment environment,
             std::function<void()> save, std::function<void(int)> on_wheel,
             std::function<void()> on_pages_changed, QWidget* parent = nullptr);

    void rebuild();
    void set_dark(bool dark);
    [[nodiscard]] GridCanvas* canvas() const { return canvas_; }

private:
    GridCanvas* canvas_ = nullptr;
};

}  // namespace fennec::negone