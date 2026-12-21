#include "negone_addon.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <shellapi.h>

#include <QApplication>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QKeySequence>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "hotkey.h"
#include "negone_layout.h"
#include "panel_window.h"
#include "settings_widget.h"
#include "widget_builtin_providers.h"
#include "widget_registry.h"
#include "widget_package_dialog.h"
#include "widget_package_manager.h"

namespace fennec::negone {
namespace {

bool taskbar_on_edge(const QString& edge) {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    if (!SHAppBarMessage(ABM_GETTASKBARPOS, &data)) return false;
    if (edge == QStringLiteral("left")) return data.uEdge == ABE_LEFT;
    if (edge == QStringLiteral("right")) return data.uEdge == ABE_RIGHT;
    return false;
}

bool foreground_is_fullscreen() {
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&state))) {
        if (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_BUSY ||
            state == QUNS_PRESENTATION_MODE) {
            return true;
        }
    }

    const HWND foreground = GetForegroundWindow();
    if (foreground == nullptr || IsIconic(foreground) || !IsWindowVisible(foreground)) {
        return false;
    }
    wchar_t class_name[64]{};
    GetClassNameW(foreground, class_name, 64);
    const QString klass = QString::fromWCharArray(class_name);
    if (klass == QStringLiteral("Progman") || klass == QStringLiteral("WorkerW") ||
        klass == QStringLiteral("Shell_TrayWnd")) {
        return false;
    }

    RECT window_rect{};
    if (!GetWindowRect(foreground, &window_rect)) return false;
    const HMONITOR monitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST);
    MONITORINFO monitor_info{};
    monitor_info.cbSize = sizeof(monitor_info);
    if (!GetMonitorInfoW(monitor, &monitor_info)) return false;
    const RECT& screen_rect = monitor_info.rcMonitor;
    return window_rect.left <= screen_rect.left && window_rect.top <= screen_rect.top &&
           window_rect.right >= screen_rect.right &&
           window_rect.bottom >= screen_rect.bottom;
}

bool is_internal_screen_seam(const QRect& available, const QPoint& cursor,
                             const QString& edge) {
    const QPoint outside = edge == QStringLiteral("left")
                               ? QPoint(available.left() - 3, cursor.y())
                               : QPoint(available.right() + 3, cursor.y());
    return QGuiApplication::screenAt(outside) != nullptr;
}

}  // namespace

NegoneAddon::NegoneAddon() = default;

NegoneAddon::~NegoneAddon() { shutdown(); }

bool NegoneAddon::initialize(fennec::addon::IHostServices* services, QString* error) {
    if (services == nullptr) {
        if (error != nullptr) *error = QStringLiteral("宿主服务为空");
        return false;
    }
    services_ = services;
    const auto info = services_->hostInfo();
    host_dark_ = info.dark_theme;

    QString data_dir = info.data_dir;
    if (data_dir.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("组件数据目录为空");
        return false;
    }
    QDir().mkpath(data_dir);
    settings_ = std::make_unique<NegoneSettingsStore>(
        QDir(data_dir).filePath(QStringLiteral("settings.json")));
    QString load_error;
    if (!settings_->load(&load_error) && !load_error.isEmpty()) {
        services_->log(fennec::addon::LogLevel::Warning,
                       QStringLiteral("读取设置失败，使用默认值：") + load_error);
    }

    const QString layout_path = QDir(data_dir).filePath(QStringLiteral("layout.json"));
    layout_ = std::make_unique<NegoneLayoutStore>(layout_path);
    QString layout_error;
    if (!layout_->load(&layout_error) && !layout_error.isEmpty()) {
        services_->log(fennec::addon::LogLevel::Warning,
                       QStringLiteral("读取布局失败：") + layout_error);
    }
    if (!QFileInfo::exists(layout_path)) {
        QString save_error;
        if (!layout_->save(&save_error) && !save_error.isEmpty()) {
            services_->log(fennec::addon::LogLevel::Warning,
                           QStringLiteral("写入默认布局失败：") + save_error);
        }
    }

    widgets_ = std::make_unique<WidgetRegistry>();
    QString widget_error;
    if (!register_builtin_widgets(*widgets_, &widget_error)) {
        services_->log(fennec::addon::LogLevel::Error,
                       QStringLiteral("内置组件注册失败：") + widget_error);
        widgets_.reset();
        if (error != nullptr) *error = widget_error;
        return false;
    }
    packages_ = std::make_unique<WidgetPackageManager>(
        *widgets_, QDir(data_dir).filePath(QStringLiteral("widgets")), data_dir);
    QString package_error;
    if (!packages_->initialize(&package_error)) {
        services_->log(fennec::addon::LogLevel::Warning,
                       QStringLiteral("组件包状态读取失败：") + package_error);
    }
    packages_->set_changed_callback([this]() {
        if (panel_ != nullptr) panel_->refreshWidgets();
    });
    return true;
}

bool NegoneAddon::activate(QString* error) {
    if (active_) return true;
    if (services_ == nullptr || settings_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("组件尚未初始化");
        return false;
    }
    active_ = true;
    createPanel();
    applySettings();

    if (services_ != nullptr) {
        theme_subscription_ = services_->subscribe(
            QStringLiteral("theme"), [this](const QJsonObject& payload) {
                host_dark_ = payload.value(QStringLiteral("dark")).toBool(host_dark_);
                if (panel_ != nullptr) panel_->setDark(resolveDarkTheme());
            });
    }
    return true;
}

void NegoneAddon::deactivate() {
    if (!active_) return;
    active_ = false;
    stopEdgeTimer();
    if (hotkey_ != nullptr) {
        hotkey_->unregister();
        delete hotkey_;
        hotkey_ = nullptr;
    }
    hotkey_registered_.clear();
    hotkey_error_.clear();
    if (services_ != nullptr && theme_subscription_ != 0) {
        services_->unsubscribe(theme_subscription_);
        theme_subscription_ = 0;
    }
    destroyPanel();
}

void NegoneAddon::shutdown() {
    deactivate();
    layout_.reset();
    packages_.reset();
    widgets_.reset();
    settings_.reset();
    services_ = nullptr;
}

void NegoneAddon::createPanel() {
    if (panel_ != nullptr) return;
    panel_ = new PanelWindow(layout_.get(), services_, widgets_.get());
    panel_->setSettingsCallback([this]() { showSettingsDialog(panel_); });
    panel_->setManageWidgetsCallback([this]() { showPackageManagerDialog(panel_); });
    connect(panel_, &PanelWindow::hidden, this, [this]() {
        cooldown_until_ms_ = QDateTime::currentMSecsSinceEpoch() + 700;
        edge_armed_ = false;
        hover_since_ms_ = -1;
    });
}

void NegoneAddon::destroyPanel() {
    if (panel_ == nullptr) return;
    panel_->setSettingsCallback({});
    panel_->setManageWidgetsCallback({});
    panel_->hidePanel(true);
    delete panel_;
    panel_ = nullptr;
}

QString NegoneAddon::applySettingsWithError() {
    applySettings();
    return hotkey_error_;
}

void NegoneAddon::applySettings() {
    if (settings_ == nullptr || panel_ == nullptr) return;
    auto& s = settings_->data();
    const int effective_width = std::clamp(
        s.width, panel_->minimumWidth(), NegoneLayout::kMaxPanelWidth);
    if (effective_width != s.width) {
        s.width = effective_width;
        QString save_error;
        settings_->save(&save_error);
    }
    panel_->setPanelWidth(effective_width);
    panel_->setEdge(s.edge);
    panel_->setBehavior(s.preview_without_focus, s.hide_on_leave, s.hide_on_focus_loss,
                        s.animations);
    panel_->setBackground(s.background, s.background_fit, s.background_dim,
                          s.background_blur);
    panel_->setBackgroundEdgeFade(s.background_edge_fade);
    panel_->setTileGlass(s.tile_glass, s.tile_glass_opacity);
    panel_->setSiteIconsEnabled(s.site_icons);
    panel_->setDark(resolveDarkTheme());

    if (!active_) return;
    if (s.edge_enabled) {
        startEdgeTimer();
    } else {
        stopEdgeTimer();
    }

    if (hotkey_ == nullptr) {
        hotkey_ = new GlobalHotkey();
        hotkey_->onPressed = [this]() {
            if (QApplication::activeModalWidget() != nullptr) return;
            if (panel_ == nullptr) return;
            if (panel_->panelVisible()) {
                panel_->hidePanel(true);
            } else {
                panel_->showActive(cursorScreen());
            }
        };
    }
    if (!s.hotkey_enabled) {
        hotkey_->unregister();
        hotkey_registered_.clear();
        hotkey_error_.clear();
        return;
    }
    if (hotkey_registered_ == s.hotkey) return;
    QString error;
    if (!hotkey_->registerSequence(s.hotkey, &error)) {
        hotkey_registered_.clear();
        hotkey_error_ = error;
        if (services_ != nullptr) {
            services_->log(fennec::addon::LogLevel::Warning, error);
        }
        return;
    }
    hotkey_registered_ = s.hotkey;
    hotkey_error_.clear();
}

bool NegoneAddon::resolveDarkTheme() const {
    if (settings_ == nullptr) return host_dark_;
    const QString theme = settings_->data().theme;
    if (theme == QStringLiteral("dark")) return true;
    if (theme == QStringLiteral("light")) return false;
    return host_dark_;
}

void NegoneAddon::startEdgeTimer() {
    if (edge_timer_ == nullptr) {
        edge_timer_ = new QTimer(this);
        edge_timer_->setInterval(60);
        connect(edge_timer_, &QTimer::timeout, this, &NegoneAddon::onEdgeTick);
    }
    if (!edge_timer_->isActive()) {
        hover_since_ms_ = -1;
        edge_armed_ = true;
        edge_timer_->start();
    }
}

void NegoneAddon::stopEdgeTimer() {
    if (edge_timer_ != nullptr) edge_timer_->stop();
    hover_since_ms_ = -1;
    edge_armed_ = true;
}

void NegoneAddon::onEdgeTick() {
    if (!active_ || panel_ == nullptr || settings_ == nullptr) return;
    const auto& s = settings_->data();
    if (!s.edge_enabled) return;
    if (panel_->panelVisible()) {
        hover_since_ms_ = -1;
        return;
    }
    if (QApplication::activeModalWidget() != nullptr) return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now < cooldown_until_ms_) return;

    const QPoint cursor = QCursor::pos();
    QScreen* screen = QGuiApplication::screenAt(cursor);
    if (screen == nullptr) return;
    const QRect available = screen->availableGeometry();
    const bool hit = s.edge == QStringLiteral("left")
                         ? (cursor.x() - available.left() <= 2 &&
                            cursor.x() >= available.left())
                         : (available.right() - cursor.x() <= 2 &&
                            cursor.x() <= available.right());
    if (!hit) {
        hover_since_ms_ = -1;
        if (!edge_armed_) {
            const bool away = s.edge == QStringLiteral("left")
                                  ? cursor.x() > available.left() + 24
                                  : cursor.x() < available.right() - 24;
            if (away) edge_armed_ = true;
        }
        return;
    }
    if (!edge_armed_) return;
    const bool left_down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool other_down =
        (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
    if (other_down || (left_down && !s.edge_while_dragging)) {
        drag_button_down_ = left_down;
        hover_since_ms_ = -1;
        return;
    }
    if (left_down && !drag_button_down_) {
        // Starting a drag at the edge must restart the dwell timer; otherwise a
        // cursor that was already hovering would open the panel immediately.
        hover_since_ms_ = -1;
        drag_button_down_ = true;
    } else if (!left_down) {
        drag_button_down_ = false;
    }
    if (s.suppress_fullscreen && foreground_is_fullscreen()) {
        hover_since_ms_ = -1;
        return;
    }
    if (taskbar_on_edge(s.edge) ||
        is_internal_screen_seam(available, cursor, s.edge)) {
        hover_since_ms_ = -1;
        return;
    }

    if (hover_since_ms_ < 0) hover_since_ms_ = now;
    const qint64 dwell_ms = s.dwell_ms + (left_down ? 350 : 0);
    if (now - hover_since_ms_ < dwell_ms) return;
    hover_since_ms_ = -1;
    edge_armed_ = false;
    panel_->showOnScreen(screen, false, true);
}

QScreen* NegoneAddon::cursorScreen() const {
    if (QScreen* screen = QGuiApplication::screenAt(QCursor::pos())) return screen;
    return QGuiApplication::primaryScreen();
}

QWidget* NegoneAddon::createSettingsWidget(QWidget* parent) {
    if (settings_ == nullptr) return nullptr;
    const int required =
        layout_ != nullptr ? layout_->data().required_columns() : NegoneLayout::kMinColumns;
    const int min_width = panel_ != nullptr
                              ? panel_->minimumWidth()
                              : NegoneLayout::minimum_width_for_columns(required);
    auto* widget = new NegoneSettingsWidget(
        settings_.get(), min_width, [this]() { return applySettingsWithError(); },
        fennec::addon::favicon_service(services_), parent,
        [this, parent]() { showPackageManagerDialog(parent); });
    if (!hotkey_error_.isEmpty()) widget->showExternalError(hotkey_error_);
    return widget;
}

void NegoneAddon::showPackageManagerDialog(QWidget* parent) {
    if (packages_ == nullptr) return;
    if (panel_ != nullptr) panel_->setAutoHideSuppressed(true);
    const QString style = panel_ != nullptr ? panel_->settingsStyleSheet() : QString();
    WidgetPackageDialog dialog(packages_.get(), parent, style);
    dialog.exec();
    if (panel_ != nullptr) panel_->setAutoHideSuppressed(false);
}

void NegoneAddon::showSurface() {
    if (!active_) return;
    if (panel_ == nullptr) createPanel();
    if (panel_ != nullptr) panel_->showActive(cursorScreen());
}

void NegoneAddon::showSettingsDialog(QWidget* parent) {
    if (settings_ == nullptr || panel_ == nullptr) return;
    panel_->setAutoHideSuppressed(true);
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("负一屏设置"));
    dialog.setObjectName(QStringLiteral("negoneSettingsDialog"));
    dialog.setStyleSheet(panel_->settingsStyleSheet());
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(10, 10, 10, 10);
    auto* scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(createSettingsWidget(&dialog));
    layout->addWidget(scroll, 1);
    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(0, 0, 0, 0);
    footer->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("关闭"), &dialog);
    close->setObjectName(QStringLiteral("negoneDialogClose"));
    close->setAccessibleName(QStringLiteral("关闭"));
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    footer->addWidget(close);
    layout->addLayout(footer);
    const int screen_height =
        parent != nullptr && parent->screen() != nullptr
            ? parent->screen()->availableGeometry().height()
            : 800;
    dialog.resize(600, std::clamp(screen_height - 120, 560, 860));
    dialog.setMinimumSize(520, 480);
    if (parent != nullptr) {
        const QRect available = parent->screen()->availableGeometry();
        QPoint pos = parent->mapToGlobal(QPoint(parent->width() + 16, 96));
        pos.setX(std::clamp(pos.x(), available.left() + 8,
                            std::max(available.left() + 8,
                                     available.right() - dialog.width() - 8)));
        pos.setY(std::clamp(pos.y(), available.top() + 8,
                            std::max(available.top() + 8,
                                     available.bottom() - dialog.height() - 8)));
        dialog.move(pos);
    }
    dialog.exec();
    panel_->setAutoHideSuppressed(false);
}

}  // namespace fennec::negone