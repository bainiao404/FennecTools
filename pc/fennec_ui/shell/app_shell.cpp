#include "app_shell.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QPixmapCache>
#include <QSettings>
#include <QTimer>

#include <cstdio>

#include "fennec/addon_host/addon_manager.h"
#include "fennec/favicon/favicon_service.h"
#include "fennec/host/app/app_controller.h"
#include "fennec/host/connection/connection_controller.h"
#include "components/addon_host_services.h"
#include "gate_window.h"
#include "tray_host.h"

namespace fennec::ui {
namespace {

qint64 processWorkingSetKb() {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters))) {
        return -1;
    }
    return static_cast<qint64>(counters.WorkingSetSize / 1024);
}

qint64 processPrivateKb() {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters))) {
        return -1;
    }
    return static_cast<qint64>(counters.PrivateUsage / 1024);
}

void trimWorkingSet() {
    // Best-effort: return freed pages to the OS now instead of under pressure.
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1),
                             static_cast<SIZE_T>(-1));
}

}  // namespace

AppShell::AppShell(fennec::host::AppController* controller, QObject* parent)
    : QObject(parent), controller_(controller) {
    if (controller_ != nullptr) {
        favicons_ = std::make_unique<fennec::favicon::FaviconService>(
            QDir(controller_->configDir()).filePath(QStringLiteral("favicon-cache")));
        const QString addons_dir =
            QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("addons"));
        addon_manager_ = std::make_unique<fennec::addon_host::AddonManager>(
            addons_dir, controller_->configDir());
        addon_manager_->setServicesFactory(
            [this](const fennec::addon_host::AddonDescriptor& descriptor) {
                AddonHostServices::Context context;
                context.controller = controller_;
                context.addon_id = descriptor.id;
                context.favicons = favicons_.get();
                context.addon_id = descriptor.id;
                context.data_dir = QDir(controller_->configDir())
                                       .filePath(QStringLiteral("addons/") + descriptor.id);
                context.cache_dir =
                    QDir(context.data_dir).filePath(QStringLiteral("cache"));
                context.show_main = [this]() { showWindow(); };
                context.open_page = [this](const QString& page) { showPage(page); };
                context.open_chat = [this](const QString& peer) {
                    showWindow();
                    if (window_ != nullptr) window_->focusChat(peer);
                };
                context.start_connection = [this]() { startConnection(); };
                context.stop_connection = [this]() { stopConnection(); };
                context.dark_theme = []() {
                    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                                       QStringLiteral("FennecTools"),
                                       QStringLiteral("AgentUi"));
                    return settings.value(QStringLiteral("dark"), false).toBool();
                };
                auto services = std::make_unique<AddonHostServices>(context);
                auto* raw = services.get();
                fennec::addon_host::AddonManager::ServicesBundle bundle;
                bundle.services = std::move(services);
                bundle.publish = [raw](const QString& event, const QJsonObject& payload) {
                    raw->publishEvent(event, payload);
                };
                return bundle;
            });
    }

    tray_ = new TrayHost(controller_, this);
    connect(tray_, &TrayHost::showRequested, this, &AppShell::showWindow);
    connect(tray_, &TrayHost::chatRequested, this, [this](const QString& peer_key) {
        showWindow();
        if (window_ != nullptr) window_->focusChat(peer_key);
    });
    connect(tray_, &TrayHost::backgroundRequested, this, &AppShell::enterBackground);
    connect(tray_, &TrayHost::startRequested, this, &AppShell::startConnection);
    connect(tray_, &TrayHost::stopRequested, this, &AppShell::stopConnection);
    connect(tray_, &TrayHost::quitRequested, this, &AppShell::quit);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        quitting_ = true;
        if (addon_manager_) addon_manager_->shutdown();
    });
}

AppShell::~AppShell() {
    if (addon_manager_) addon_manager_->shutdown();
    window_.reset();
}

bool AppShell::trayAvailable() const {
    return tray_ != nullptr && tray_->available();
}

void AppShell::start(bool background, int initial_page, const QString& theme) {
    pending_page_ = initial_page;
    theme_override_ = theme;
    if (addon_manager_ != nullptr) addon_manager_->loadEnabled();
    if (background && controller_ != nullptr && trayAvailable()) return;
    if (background && !trayAvailable()) {
        std::printf("shell: tray unavailable; showing the main window instead\n");
        std::fflush(stdout);
    }
    showWindow();
}

void AppShell::showWindow() {
    if (window_ != nullptr) {
        if (window_->isMinimized()) window_->showNormal();
        window_->show();
        window_->raise();
        window_->activateWindow();
        return;
    }
    createWindow();
}

void AppShell::createWindow() {
    window_ = std::make_unique<GateWindow>(controller_, addon_manager_.get());
    connect(window_.get(), &GateWindow::closeRequested, this,
            &AppShell::handleCloseRequested);
    connect(window_.get(), &GateWindow::themeChanged, this, [this](bool dark) {
        if (addon_manager_ != nullptr) {
            addon_manager_->broadcast(QStringLiteral("theme"),
                                      QJsonObject{{QStringLiteral("dark"), dark}});
        }
    });
    connect(window_.get(), &GateWindow::notificationRequested, this,
            [this](const QString& title, const QString& body) {
                tray_->showMessage(title, body);
            });

    if (!geometry_.isEmpty()) window_->restoreGeometry(geometry_);
    if (maximized_) window_->setWindowState(Qt::WindowMaximized);

    const int page = pending_page_ >= 0 ? pending_page_ : last_page_;
    pending_page_ = -1;
    window_->showPage(page);
    if (!theme_override_.isEmpty()) {
        window_->setDarkTheme(theme_override_ == QStringLiteral("dark"));
        theme_override_.clear();
    }

    window_->show();
    window_->raise();
    window_->activateWindow();
    tray_->setWindowActive(true);
}

void AppShell::enterBackground() {
    if (window_ == nullptr) return;
    if (QApplication::activeModalWidget() != nullptr) {
        tray_->showMessage(QStringLiteral("FennecTools"),
                           QStringLiteral("请先关闭当前对话框，再进入后台。"));
        return;
    }

    saveWindowState();
    const qint64 working_before = processWorkingSetKb();
    const qint64 private_before = processPrivateKb();

    window_.reset();
    tray_->setWindowActive(false);
    QPixmapCache::clear();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

    // Report the working set after UI destruction but before the optional trim, so
    // the number reflects real page release rather than the near-empty post-trim state.
    const qint64 working_after = processWorkingSetKb();
    const qint64 private_after = processPrivateKb();
    trimWorkingSet();

    std::printf("shell: background ui released workingSet=%lldKB -> %lldKB "
                "private=%lldKB -> %lldKB\n",
                static_cast<long long>(working_before),
                static_cast<long long>(working_after),
                static_cast<long long>(private_before),
                static_cast<long long>(private_after));
    std::fflush(stdout);
}

void AppShell::saveWindowState() {
    if (window_ == nullptr) return;
    last_page_ = window_->currentPage();
    geometry_ = window_->saveGeometry();
    maximized_ = window_->isMaximized();
}

void AppShell::handleCloseRequested() {
    if (window_ == nullptr || quitting_ || QCoreApplication::closingDown()) return;
    if (controller_ != nullptr && backgroundOnClose() && trayAvailable()) {
        // Never destroy the window inside its own closeEvent call stack.
        QTimer::singleShot(0, this, &AppShell::enterBackground);
        return;
    }
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}

bool AppShell::backgroundOnClose() const {
    if (controller_ == nullptr) return false;
    QSettings ui_settings(QSettings::IniFormat, QSettings::UserScope,
                          QStringLiteral("FennecTools"), QStringLiteral("AgentUi"));
    return ui_settings.value(QStringLiteral("backgroundOnClose"), true).toBool();
}

void AppShell::startConnection() {
    if (window_ != nullptr) {
        window_->startConnection();
        return;
    }
    if (controller_ == nullptr) return;
    auto* connection = controller_->connectionController();
    const auto target = connection->target();
    connection->startLink(target.device_name, target.address, target.reconnect_retries);
}

void AppShell::stopConnection() {
    if (window_ != nullptr) {
        window_->stopConnection();
        return;
    }
    if (controller_ == nullptr) return;
    controller_->connectionController()->stopLink();
}

void AppShell::showPage(const QString& key) {
    showWindow();
    if (window_ == nullptr) return;
    static const QHash<QString, int> pages{
        {QStringLiteral("connection"), 0}, {QStringLiteral("settings"), 1},
        {QStringLiteral("messages"), 2},   {QStringLiteral("shared"), 3},
        {QStringLiteral("clipboard"), 4},  {QStringLiteral("tiles"), 5},
        {QStringLiteral("screenTime"), 6}, {QStringLiteral("logs"), 7},
    };
    window_->showPage(pages.value(key, 0));
}

QJsonObject AppShell::addonSummary() const {
    if (addon_manager_ == nullptr) {
        return QJsonObject{{QStringLiteral("addons"), QJsonArray{}}};
    }
    return addon_manager_->summary();
}

void AppShell::showAddonSurface(const QString& id) {
    if (addon_manager_ == nullptr) {
        std::printf("addons: host unavailable\n");
        std::fflush(stdout);
        return;
    }
    QString error;
    const bool ok = addon_manager_->showSurface(id, &error);
    std::printf("addons: show %s -> %s%s\n", id.toUtf8().constData(),
                ok ? "PASS" : "FAIL", error.isEmpty() ? "" : error.toUtf8().constData());
    std::fflush(stdout);
}

void AppShell::quit() {
    quitting_ = true;
    if (addon_manager_ != nullptr) addon_manager_->shutdown();
    QCoreApplication::quit();
}

}  // namespace fennec::ui