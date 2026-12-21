#include "tray_host.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QStyle>
#include <QSystemTrayIcon>

#include <algorithm>
#include <cstdint>

#include "fennec/domain/screen_time/screen_time_model.h"
#include "fennec/host/app/app_controller.h"
#include "fennec/host/chat/chat_controller.h"
#include "fennec/host/connection/connection_controller.h"

namespace fennec::ui {
namespace {

QString durationText(qint64 ms) {
    const qint64 minutes = std::max<qint64>(0, ms) / 60000;
    if (minutes >= 60) {
        return QStringLiteral("%1 小时 %2 分").arg(minutes / 60).arg(minutes % 60);
    }
    return QStringLiteral("%1 分钟").arg(minutes);
}

}  // namespace

TrayHost::TrayHost(fennec::host::AppController* controller, QObject* parent)
    : QObject(parent), controller_(controller) {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    tray_ = new QSystemTrayIcon(this);
    tray_->setIcon(qApp->style()->standardIcon(QStyle::SP_ComputerIcon));
    tray_->setToolTip(controller_ != nullptr ? QStringLiteral("FennecTools")
                                             : QStringLiteral("FennecTools (Qt Gate)"));
    buildMenu();
    connect(tray_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger ||
                    reason == QSystemTrayIcon::DoubleClick) {
                    emit showRequested();
                }
            });
    connect(tray_, &QSystemTrayIcon::messageClicked, this, [this]() {
        if (!pending_chat_peer_.isEmpty()) {
            const QString peer = pending_chat_peer_;
            pending_chat_peer_.clear();
            emit chatRequested(peer);
            return;
        }
        emit showRequested();
    });

    if (controller_ != nullptr) {
        auto* connection = controller_->connectionController();
        connect(connection, &fennec::host::ConnectionController::stateChanged, this,
                [this]() { updateStatus(); });
        connect(connection, &fennec::host::ConnectionController::connected, this,
                [this](const QString& peer, std::uint16_t, std::uint32_t) {
                    updateStatus();
                    if (!window_active_) {
                        showMessage(QStringLiteral("FennecTools"),
                                    QStringLiteral("已连接 %1").arg(peer));
                    }
                });
        connect(connection, &fennec::host::ConnectionController::linkEnded, this,
                [this](const QString& reason) {
                    updateStatus();
                    if (!window_active_) {
                        showMessage(QStringLiteral("FennecTools"),
                                    QStringLiteral("连接已断开：%1").arg(reason));
                    }
                });
        connect(connection, &fennec::host::ConnectionController::errorOccurred, this,
                [this](const QString& message) {
                    if (!window_active_) {
                        showMessage(QStringLiteral("FennecTools"), message);
                    }
                });
        connect(controller_, &fennec::host::AppController::screenTimeNotice, this,
                [this](fennec::domain::ScreenTimeNotice notice) {
                    showScreenTimeNotice(notice);
                });
        if (auto* chat = controller_->chatController()) {
            connect(chat, &fennec::host::ChatController::messageReceived, this,
                    [this](const QString& peer_key, const QString& peer_name,
                           const QString& preview) {
                        if (window_active_) return;
                        pending_chat_peer_ = peer_key;
                        const QString body =
                            preview.startsWith(QStringLiteral("收到附件"))
                                ? QStringLiteral("收到一个附件")
                                : QStringLiteral("收到一条新消息");
                        showMessage(QStringLiteral("FennecTools · ") + peer_name, body,
                                    4000);
                    });
        }
    }

    updateStatus();
    tray_->show();
}

TrayHost::~TrayHost() {
    // QSystemTrayIcon does not take ownership of its context menu.
    if (tray_ != nullptr) {
        tray_->hide();
        tray_->setContextMenu(nullptr);
    }
    delete menu_;
    menu_ = nullptr;
}

bool TrayHost::available() const {
    return tray_ != nullptr;
}

void TrayHost::buildMenu() {
    menu_ = new QMenu();
    show_action_ = menu_->addAction(QStringLiteral("打开主窗口"));
    connect(show_action_, &QAction::triggered, this, &TrayHost::showRequested);

    if (controller_ != nullptr) {
        background_action_ = menu_->addAction(QStringLiteral("进入后台"));
        background_action_->setEnabled(false);
        connect(background_action_, &QAction::triggered, this,
                &TrayHost::backgroundRequested);

        menu_->addSeparator();
        start_action_ = menu_->addAction(QStringLiteral("启动连接"));
        connect(start_action_, &QAction::triggered, this, &TrayHost::startRequested);
        stop_action_ = menu_->addAction(QStringLiteral("断开连接"));
        connect(stop_action_, &QAction::triggered, this, &TrayHost::stopRequested);
    }

    menu_->addSeparator();
    auto* quit = menu_->addAction(QStringLiteral("退出"));
    connect(quit, &QAction::triggered, this, &TrayHost::quitRequested);

    tray_->setContextMenu(menu_);
}

void TrayHost::setWindowActive(bool active) {
    window_active_ = active;
    if (background_action_ != nullptr) background_action_->setEnabled(active);
}

void TrayHost::showMessage(const QString& title, const QString& body, int msec) {
    if (tray_ == nullptr || !tray_->isVisible()) return;
    tray_->showMessage(title, body, QSystemTrayIcon::Information, msec);
}

void TrayHost::updateStatus() {
    if (tray_ == nullptr) return;
    if (controller_ == nullptr) {
        tray_->setToolTip(QStringLiteral("FennecTools (Qt Gate)"));
        return;
    }
    auto* connection = controller_->connectionController();
    tray_->setToolTip(QStringLiteral("FennecTools — ") + connection->stateText());

    const auto state = connection->linkState();
    const bool busy = state == fennec::host::LinkState::Connecting ||
                      state == fennec::host::LinkState::Connected ||
                      state == fennec::host::LinkState::Reconnecting;
    if (start_action_ != nullptr) start_action_->setEnabled(!busy);
    if (stop_action_ != nullptr) stop_action_->setEnabled(busy);
}

void TrayHost::showScreenTimeNotice(const fennec::domain::ScreenTimeNotice& notice) {
    QString body;
    switch (notice.kind) {
        case fennec::domain::ScreenTimeNoticeKind::Limit80:
            body = QStringLiteral("%1 今日已用 %2，达到限额的 80%")
                       .arg(notice.app_name, durationText(notice.used_ms));
            break;
        case fennec::domain::ScreenTimeNoticeKind::Limit100:
            body = QStringLiteral("%1 今日已用 %2，已达到限额")
                       .arg(notice.app_name, durationText(notice.used_ms));
            break;
        case fennec::domain::ScreenTimeNoticeKind::DailyGoal:
            body = QStringLiteral("今日使用已达目标 %1").arg(durationText(notice.limit_ms));
            break;
        case fennec::domain::ScreenTimeNoticeKind::QuietHours:
            body = QStringLiteral("停用时间已开始，建议休息。");
            break;
        case fennec::domain::ScreenTimeNoticeKind::BreakReminder:
            body = QStringLiteral("%1 已连续使用 %2，建议休息一下。")
                       .arg(notice.app_name, durationText(notice.used_ms));
            break;
    }
    showMessage(QStringLiteral("FennecTools · 屏幕时间"), body, 4000);
}

}  // namespace fennec::ui