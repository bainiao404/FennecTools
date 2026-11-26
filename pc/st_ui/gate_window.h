// Qt Widgets shell: custom 40px title bar (WM_NCCALCSIZE/NCHITTEST), UIA-friendly
// standard controls, tray and single instance. With an AppController it is the real
// M2 agent window; with nullptr it keeps the Phase-0 gate behaviour for UIA regression.
#pragma once

#include <QSystemTrayIcon>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QCheckBox;
class QComboBox;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTableWidget;

namespace st::host {
class AppController;
}

namespace st::ui {

class GateWindow : public QWidget {
    Q_OBJECT

public:
    explicit GateWindow(st::host::AppController* controller = nullptr,
                        QWidget* parent = nullptr);

    [[nodiscard]] bool trayAvailable() const;
    [[nodiscard]] bool hasController() const noexcept { return controller_ != nullptr; }

    // Used by --autostart / tests; same path as the start button.
    void startConnection();
    void stopConnection();

protected:
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;

private:
    void buildUi();
    void buildTray();
    void wireController();
    void refreshControllerState();
    void refreshLanUi();
    void refreshFilesUi();
    void refreshClipboardUi();
    void onStartClicked();
    void onStopClicked();
    void toggleRail();
    void appendLog(const QString& event, const QString& result);
    void appendLogLine(const QString& line);

    st::host::AppController* controller_ = nullptr;

    QListWidget* nav_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QPushButton* collapseButton_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QPushButton* stopButton_ = nullptr;
    QLineEdit* deviceEdit_ = nullptr;
    QLineEdit* addressEdit_ = nullptr;
    QSpinBox* reconnectSpin_ = nullptr;
    QSlider* sensitivity_ = nullptr;
    QLabel* gamepadLabel_ = nullptr;
    QLabel* clipboardLabel_ = nullptr;
    QLabel* transportLabel_ = nullptr;
    QComboBox* modeCombo_ = nullptr;
    QCheckBox* lanServerCheck_ = nullptr;
    QCheckBox* lanDiscoveryCheck_ = nullptr;
    QSpinBox* lanPortSpin_ = nullptr;
    QLineEdit* pairCodeEdit_ = nullptr;
    QPushButton* pairGenerateButton_ = nullptr;
    QLabel* lanStatusLabel_ = nullptr;
    QLabel* lanAddressLabel_ = nullptr;
    QListWidget* lanPairedList_ = nullptr;
    QPushButton* lanRemoveButton_ = nullptr;
    QTableWidget* logTable_ = nullptr;
    QPlainTextEdit* logText_ = nullptr;
    QProgressBar* fileProgress_ = nullptr;
    QLabel* fileProgressLabel_ = nullptr;
    QPushButton* sendFileButton_ = nullptr;
    QPushButton* cancelFileButton_ = nullptr;
    QTableWidget* sharedFolderTable_ = nullptr;
    QCheckBox* folderExecCheck_ = nullptr;
    QLabel* fileSaveDirLabel_ = nullptr;
    QTableWidget* fileHistoryTable_ = nullptr;
    QCheckBox* clipTextCheck_ = nullptr;
    QCheckBox* clipImageCheck_ = nullptr;
    QCheckBox* clipPushCheck_ = nullptr;
    QComboBox* clipMaxCombo_ = nullptr;
    QLabel* clipStatusLabel_ = nullptr;
    QLabel* clipCurrentLabel_ = nullptr;
    QTableWidget* clipRecordsTable_ = nullptr;
    QSystemTrayIcon* tray_ = nullptr;
    bool railCollapsed_ = false;
    bool connected_ = false;
    bool linkRequested_ = false;
};

}  // namespace st::ui