// Window lifecycle owner for the tray/background mode. The AppController and all
// services live in main(), so destroying the GateWindow here only releases UI
// resources; the tray and single-instance listener stay alive.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <memory>

namespace fennec::host {
class AppController;
}

namespace fennec::addon_host {
class AddonManager;
}

namespace fennec::favicon {
class FaviconService;
}

namespace fennec::ui {

class GateWindow;
class TrayHost;

class AppShell : public QObject {
    Q_OBJECT

public:
    explicit AppShell(fennec::host::AppController* controller, QObject* parent = nullptr);
    ~AppShell() override;

    AppShell(const AppShell&) = delete;
    AppShell& operator=(const AppShell&) = delete;

    // background=true starts with no GateWindow at all (tray only). --page/--theme
    // are remembered and applied when the first window is created.
    void start(bool background, int initial_page = 0, const QString& theme = QString());
    void showWindow();
    void enterBackground();
    void startConnection();
    void stopConnection();
    void quit();

    [[nodiscard]] GateWindow* window() const { return window_.get(); }
    [[nodiscard]] bool windowOpen() const { return window_ != nullptr; }
    [[nodiscard]] bool trayAvailable() const;
    [[nodiscard]] fennec::addon_host::AddonManager* addons() const {
        return addon_manager_.get();
    }
    [[nodiscard]] QJsonObject addonSummary() const;
    void showAddonSurface(const QString& id);

private:
    void createWindow();
    void handleCloseRequested();
    void saveWindowState();
    void showPage(const QString& key);
    [[nodiscard]] bool backgroundOnClose() const;

    fennec::host::AppController* controller_ = nullptr;
    std::unique_ptr<GateWindow> window_;
    std::unique_ptr<fennec::favicon::FaviconService> favicons_;
    std::unique_ptr<fennec::addon_host::AddonManager> addon_manager_;
    TrayHost* tray_ = nullptr;
    QByteArray geometry_;
    int last_page_ = 0;
    int pending_page_ = -1;
    QString theme_override_;
    bool maximized_ = false;
    bool quitting_ = false;
};

}  // namespace fennec::ui