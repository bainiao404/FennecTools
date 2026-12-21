// Persistent tray owner for the Qt agent. Unlike the old GateWindow-owned tray,
// this object survives window destruction so background mode keeps a UI entry
// point while every page/control is released.
#pragma once

#include <QObject>
#include <QString>

class QAction;
class QMenu;
class QSystemTrayIcon;

namespace fennec::domain {
struct ScreenTimeNotice;
}

namespace fennec::host {
class AppController;
}

namespace fennec::ui {

class TrayHost : public QObject {
    Q_OBJECT

public:
    explicit TrayHost(fennec::host::AppController* controller, QObject* parent = nullptr);
    ~TrayHost() override;

    TrayHost(const TrayHost&) = delete;
    TrayHost& operator=(const TrayHost&) = delete;

    [[nodiscard]] bool available() const;
    // When a GateWindow exists its pages own chat/connection balloons; suppress the
    // duplicates here. Screen-time notices always go through the tray.
    void setWindowActive(bool active);
    void showMessage(const QString& title, const QString& body, int msec = 3000);

signals:
    void showRequested();
    void chatRequested(const QString& peer_key);
    void backgroundRequested();
    void startRequested();
    void stopRequested();
    void quitRequested();

private:
    void buildMenu();
    void updateStatus();
    void showScreenTimeNotice(const fennec::domain::ScreenTimeNotice& notice);

    fennec::host::AppController* controller_ = nullptr;
    QSystemTrayIcon* tray_ = nullptr;
    QMenu* menu_ = nullptr;
    QAction* show_action_ = nullptr;
    QAction* background_action_ = nullptr;
    QAction* start_action_ = nullptr;
    QAction* stop_action_ = nullptr;
    bool window_active_ = false;
    QString pending_chat_peer_;
};

}  // namespace fennec::ui