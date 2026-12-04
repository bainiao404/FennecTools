#include "app_shell.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QEventLoop>
#include <QPixmapCache>
#include <QSettings>
#include <QTimer>

#include <cstdio>

#include "st/host/app_controller.h"
#include "st/host/connection_controller.h"
#include "gate_window.h"
#include "tray_host.h"

namespace st::ui {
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

AppShell::AppShell(st::host::AppController* controller, QObject* parent)
    : QObject(parent), controller_(controller) {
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
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { quitting_ = true; });
}

AppShell::~AppShell() {
    window_.reset();
}

bool AppShell::trayAvailable() const {
    return tray_ != nullptr && tray_->available();
}

void AppShell::start(bool background, int initial_page, const QString& theme) {
    pending_page_ = initial_page;
    theme_override_ = theme;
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
    window_ = std::make_unique<GateWindow>(controller_);
    connect(window_.get(), &GateWindow::closeRequested, this,
            &AppShell::handleCloseRequested);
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
        tray_->showMessage(QStringLiteral("SimpleTouch Agent"),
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
                          QStringLiteral("SimpleTouch"), QStringLiteral("AgentUi"));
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

void AppShell::quit() {
    quitting_ = true;
    QCoreApplication::quit();
}

}  // namespace st::ui