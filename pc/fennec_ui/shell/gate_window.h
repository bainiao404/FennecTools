// Qt Widgets shell: custom 40px title bar (WM_NCCALCSIZE/NCHITTEST), UIA-friendly
// standard controls, tray and single instance. With an AppController it is the real
// M2 agent window; with nullptr it keeps the Phase-0 gate behaviour for UIA regression.
#pragma once

#include <QWidget>

class QCloseEvent;
class QLabel;
class QResizeEvent;
class QShowEvent;
class QListWidget;
class QPushButton;
class QStackedWidget;

namespace fennec::host {
class AppController;
}

namespace fennec::addon_host {
class AddonManager;
}

namespace fennec::ui {

class ChatPage;
class ClipboardPage;
class ConnectionPage;
class LogsPage;
class ScreenTimePage;
class SettingsPage;
class SharedPage;
class TileEditorPage;

class GateWindow : public QWidget {
    Q_OBJECT

public:
    explicit GateWindow(fennec::host::AppController* controller = nullptr,
                        fennec::addon_host::AddonManager* addons = nullptr,
                        QWidget* parent = nullptr);

    [[nodiscard]] bool hasController() const noexcept { return controller_ != nullptr; }
    [[nodiscard]] int currentPage() const;

    // Used by --autostart / tests; same path as the start button.
    void startConnection();
    void stopConnection();
    // Used by --page for visual verification.
    void showPage(int index);
    void focusChat(const QString& peer_key);
    void setDarkTheme(bool dark);

signals:
    // The shell decides whether this becomes background mode or an explicit quit.
    void closeRequested();
    void notificationRequested(const QString& title, const QString& body);
    void themeChanged(bool dark);

protected:
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void buildUi();
    void wireController();
    void refreshControllerState();
    void refreshLanUi();
    void toggleRail();
    void refreshWindowIcons();
    void updateNavMessageBadge();
    void toggleTheme();
    void applyTheme();
    void appendLog(const QString& event, const QString& result);
    void appendLogLine(const QString& line);

    fennec::host::AppController* controller_ = nullptr;
    fennec::addon_host::AddonManager* addons_ = nullptr;

    QListWidget* nav_ = nullptr;
    QWidget* rail_ = nullptr;
    QLabel* titleStatusLabel_ = nullptr;
    QLabel* navMessageBadge_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    ChatPage* chatPage_ = nullptr;
    ClipboardPage* clipboardPage_ = nullptr;
    ConnectionPage* connectionPage_ = nullptr;
    SettingsPage* settingsPage_ = nullptr;
    LogsPage* logsPage_ = nullptr;
    ScreenTimePage* screenTimePage_ = nullptr;
    SharedPage* sharedPage_ = nullptr;
    TileEditorPage* tilePage_ = nullptr;
    QLabel* railGroupLabel_ = nullptr;
    QPushButton* collapseButton_ = nullptr;
    QPushButton* themeButton_ = nullptr;
    QPushButton* minButton_ = nullptr;
    QPushButton* maxButton_ = nullptr;
    QPushButton* closeButton_ = nullptr;
    bool railCollapsed_ = false;
    bool darkTheme_ = false;
    bool shadow_frame_applied_ = false;
};

}  // namespace fennec::ui