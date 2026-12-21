// Top-level, edge-docked panel. It is a Tool window (no taskbar entry) that can show
// as a non-activating preview or as an activated surface. All behavior is controlled
// by the add-on; the host only asks for showSurface().
#pragma once

#include <QImage>
#include <QJsonObject>
#include <QPixmap>
#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

class QEnterEvent;
class QEvent;
class QHBoxLayout;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPaintEvent;
class QPropertyAnimation;
class QPushButton;
class QResizeEvent;
class QScreen;
class QStackedWidget;
class QTimer;

namespace fennec::addon {
class IHostServices;
}

namespace fennec::negone {

class GridPage;
class NegoneLayoutStore;
class WidgetRegistry;
struct WidgetDescriptor;

class PanelWindow final : public QWidget {
    Q_OBJECT

public:
    PanelWindow(NegoneLayoutStore* layout, fennec::addon::IHostServices* services,
                WidgetRegistry* widgets, QWidget* parent = nullptr);
    ~PanelWindow() override;

    void setDark(bool dark);
    int setPanelWidth(int width);
    void setBackground(const QString& path, const QString& fit, int dim, int blur);
    void setBackgroundEdgeFade(int opacity);
    void setTileGlass(bool enabled, int opacity);
    void setSiteIconsEnabled(bool enabled);
    [[nodiscard]] int minimumWidth() const;
    void setEdge(const QString& edge);
    void setBehavior(bool preview_without_focus, bool hide_on_leave,
                     bool hide_on_focus_loss, bool animations);
    void setSettingsCallback(std::function<void()> callback);
    void setManageWidgetsCallback(std::function<void()> callback);
    void refreshWidgets();
    void setAutoHideSuppressed(bool suppressed);

    void showOnScreen(QScreen* screen, bool activate, bool preview);
    void showActive(QScreen* screen);
    void toggle(QScreen* screen);
    void hidePanel(bool force = false);

    [[nodiscard]] bool panelVisible() const { return isVisible(); }
    [[nodiscard]] bool previewMode() const { return preview_; }
    [[nodiscard]] bool pinned() const { return pinned_; }
    void setPinned(bool pinned);

    [[nodiscard]] QString settingsStyleSheet() const;

public slots:
    void change_page_by(int delta);

signals:
    void hidden();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void buildUi();
    void rebuild_pages();
    void update_dots();
    void set_page(int index);
    [[nodiscard]] int current_page() const;
    void update_footer_buttons();
    void open_gallery();
    void add_widget(const WidgetDescriptor& info, const QJsonObject& config);
    void save_layout();
    std::function<void()> manage_widgets_;
    void show_toast(const QString& text);
    void position_toast();
    void update_search(const QString& query);
    void activate_search_item();
    void hide_search();
    void position_search_popup();
    void applyTheme();
    void updateClock();
    void updatePinButton();
    void activatePanel();
    void rememberForegroundWindow();
    void setNoActivate(bool enabled);
    void setEventFilterEnabled(bool enabled);
    void finishHide();
    [[nodiscard]] QRect targetGeometry(QScreen* screen) const;
    [[nodiscard]] QPoint hiddenPosition(QScreen* screen) const;
    [[nodiscard]] bool reducedMotion() const;
    [[nodiscard]] QPixmap backgroundPixmap(const QSize& size);

    bool dark_ = false;
    int width_ = 440;
    QString background_path_;
    QString background_fit_ = QStringLiteral("cover");
    int background_dim_ = 35;
    int background_blur_ = 0;
    int background_edge_fade_ = 92;
    bool tile_glass_ = false;
    int tile_glass_opacity_ = 60;
    bool site_icons_enabled_ = true;
    QImage background_image_;
    QPixmap background_scaled_;
    QSize background_scaled_size_;
    qreal background_scaled_dpr_ = 1.0;
    QString edge_ = QStringLiteral("left");
    bool preview_ = false;
    bool edge_opened_ = false;
    bool pinned_ = false;
    bool had_focus_ = false;
    bool auto_hide_suppressed_ = false;
    bool preview_without_focus_ = true;
    bool hide_on_leave_ = true;
    bool hide_on_focus_loss_ = true;
    bool animations_ = true;
    bool hiding_ = false;
    bool event_filter_installed_ = false;
    quintptr previous_foreground_ = 0;

    NegoneLayoutStore* layout_ = nullptr;
    fennec::addon::IHostServices* services_ = nullptr;
    WidgetRegistry* registry_ = nullptr;
    QScreen* current_screen_ = nullptr;
    QTimer* clock_timer_ = nullptr;
    QTimer* visibility_timer_ = nullptr;
    QPropertyAnimation* animation_ = nullptr;
    qint64 outside_since_ms_ = -1;

    QLabel* time_label_ = nullptr;
    QLabel* date_label_ = nullptr;
    QPushButton* pin_button_ = nullptr;
    QPushButton* settings_button_ = nullptr;
    QPushButton* close_button_ = nullptr;

    QStackedWidget* page_stack_ = nullptr;
    QLineEdit* search_ = nullptr;
    QWidget* search_popup_ = nullptr;
    QListWidget* search_list_ = nullptr;
    QHBoxLayout* dots_layout_ = nullptr;
    QLabel* delete_hint_ = nullptr;
    QPushButton* add_widget_button_ = nullptr;
    QPushButton* add_page_button_ = nullptr;
    QPushButton* remove_page_button_ = nullptr;
    QLabel* toast_ = nullptr;
    QTimer* toast_timer_ = nullptr;
    std::vector<GridPage*> pages_;

    std::function<void()> settings_callback_;
};

}  // namespace fennec::negone