// Card chrome: title, edit handles, drag source and widget content host.
#pragma once

#include <QFrame>
#include <QJsonObject>
#include <QString>

#include <functional>

#include "widget_context.h"
#include "widget_descriptor.h"

class QLabel;
class QTimer;
class QVBoxLayout;

namespace fennec::negone {

class WidgetFrame final : public QFrame {
public:
    using ResizeFn = std::function<void(const QString&, int, int)>;
    using RemoveFn = std::function<void(const QString&, bool)>;
    using ConfigFn = std::function<void(const QJsonObject&)>;

    WidgetFrame(QString id, WidgetDescriptor descriptor, QJsonObject config,
                const WidgetEnvironment& environment, ResizeFn on_resize,
                RemoveFn on_remove, ConfigFn on_config, QWidget* parent = nullptr);
    ~WidgetFrame() override;

    [[nodiscard]] const QString& widget_id() const { return id_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void build_ui(const WidgetEnvironment& environment);
    void rebuild_content();
    void open_config_dialog();
    void start_drag();
    void set_delete_zone(bool visible);

    QString id_;
    WidgetDescriptor descriptor_;
    QJsonObject config_;
    WidgetEnvironment environment_;
    ResizeFn on_resize_;
    RemoveFn on_remove_;
    ConfigFn on_config_;
    bool compact_ = false;

    QVBoxLayout* layout_ = nullptr;
    QWidget* header_bar_ = nullptr;
    QLabel* title_ = nullptr;
    QWidget* content_ = nullptr;
    QPoint press_pos_;
    QPoint press_local_pos_;
    QTimer* long_press_timer_ = nullptr;
    bool long_press_activated_ = false;
};

}  // namespace fennec::negone