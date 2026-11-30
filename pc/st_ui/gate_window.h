// Qt Widgets shell: custom 40px title bar (WM_NCCALCSIZE/NCHITTEST), UIA-friendly
// standard controls, tray and single instance. With an AppController it is the real
// M2 agent window; with nullptr it keeps the Phase-0 gate behaviour for UIA regression.
#pragma once

#include <QSystemTrayIcon>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QTextEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QCheckBox;
class QComboBox;
class QSlider;
class QSpinBox;
class QTimer;
class QStackedWidget;
class QTableWidget;
class QTabWidget;
class QVBoxLayout;
class QScrollArea;

namespace st::domain {
struct ChatMessage;
}

namespace st::host {
class AppController;
}

namespace st::ui {

class ScreenTimePage;
class TileEditorPage;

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
    // Used by --page for visual verification.
    void showPage(int index);
    void setDarkTheme(bool dark);

protected:
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;

private:
    void buildUi();
    void buildTray();
    void wireController();
    void refreshControllerState();
    void refreshLanUi();
    void refreshFilesUi();
    // Progress-only refresh: avoids rebuilding the folder/history tables for every
    // coalesced 32 KiB transfer step.
    void refreshFileProgressUi();
    void refreshClipboardUi();
    void refreshChatUi();
    void refreshChatThread();
    void selectChatPeer(const QString& peer_key, const QString& peer_name,
                        bool mark_seen = false);
    void sendChatInput();
    void sendChatAttachmentFile(const QString& path);
    void appendChatMessage(const st::domain::ChatMessage& message);
    void onChatMessageReceived(const QString& peer_key, const QString& peer_name,
                               const QString& preview);
    void onStartClicked();
    void onStopClicked();
    void onConnectClicked();
    void onRetryScheduled(int attempt, int delayMs, int maxRetries);
    void onRetryCleared();
    void updateRetryCountdown();
    void toggleRail();
    void refreshWindowIcons();
    void toggleTheme();
    void applyTheme();
    void appendLog(const QString& event, const QString& result);
    void appendLogLine(const QString& line);
    void flushLogs();
    void renderLogs();

    st::host::AppController* controller_ = nullptr;

    QListWidget* nav_ = nullptr;
    QWidget* rail_ = nullptr;
    QLabel* titleStatusLabel_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    ScreenTimePage* screenTimePage_ = nullptr;
    TileEditorPage* tilePage_ = nullptr;
    QLabel* railGroupLabel_ = nullptr;
    QPushButton* collapseButton_ = nullptr;
    QPushButton* themeButton_ = nullptr;
    QPushButton* minButton_ = nullptr;
    QPushButton* maxButton_ = nullptr;
    QPushButton* closeButton_ = nullptr;
    QLabel* deviceLabel_ = nullptr;
    QLabel* deviceMetaLabel_ = nullptr;
    // 连接状态唯一出口在 deviceLabel_（未连=等待连接/连接中/重连中，已连=设备名）
    QString connectedPeer_;
    // 连接/断开合并为单按钮（0.41.0 连接页改版）；位置在状态卡右上角
    QPushButton* connectButton_ = nullptr;
    QLabel* retryLabel_ = nullptr;
    QTimer* retryTimer_ = nullptr;
    qint64 retryDeadlineMs_ = 0;
    int retryAttempt_ = 0;
    int retryMax_ = 0;
    QLineEdit* deviceEdit_ = nullptr;
    QLineEdit* addressEdit_ = nullptr;
    QSpinBox* reconnectSpin_ = nullptr;
    QSlider* sensitivity_ = nullptr;
    QLabel* configDirLabel_ = nullptr;
    QLabel* gamepadLabel_ = nullptr;
    QLabel* capLanLabel_ = nullptr;
    QLabel* capAudioLabel_ = nullptr;
    QLabel* clipboardLabel_ = nullptr;
    QLabel* transportLabel_ = nullptr;
    QWidget* modeSeg_ = nullptr;
    QWidget* targetModeSeg_ = nullptr;
    QCheckBox* lanServerCheck_ = nullptr;
    QCheckBox* lanDiscoveryCheck_ = nullptr;
    QSpinBox* lanPortSpin_ = nullptr;
    QLineEdit* pairCodeEdit_ = nullptr;
    QPushButton* pairGenerateButton_ = nullptr;
    QLabel* lanStatusLabel_ = nullptr;
    QLabel* lanAddressLabel_ = nullptr;
    QLabel* lanPairStatLabel_ = nullptr;
    QLabel* lanPairedStatLabel_ = nullptr;
    QListWidget* lanPairedList_ = nullptr;
    QPushButton* lanRemoveButton_ = nullptr;
    QTableWidget* logTable_ = nullptr;
    QTextEdit* logText_ = nullptr;
    QLineEdit* logSearch_ = nullptr;
    QTimer* logFlushTimer_ = nullptr;
    QStringList logLines_;
    QStringList pendingLogLines_;
    QString logFilter_ = QStringLiteral("ALL");
    QProgressBar* fileProgress_ = nullptr;
    QLabel* fileProgressLabel_ = nullptr;
    QPushButton* sendFileButton_ = nullptr;
    QPushButton* cancelFileButton_ = nullptr;
    QTableWidget* sharedFolderTable_ = nullptr;
    QCheckBox* folderExecCheck_ = nullptr;
    QCheckBox* folderSyncWritableCheck_ = nullptr;
    QCheckBox* folderSyncExecCheck_ = nullptr;
    QLabel* fileSaveDirLabel_ = nullptr;
    QTableWidget* fileHistoryTable_ = nullptr;
    QCheckBox* clipTextCheck_ = nullptr;
    QCheckBox* clipImageCheck_ = nullptr;
    QCheckBox* clipPushCheck_ = nullptr;
    QComboBox* clipMaxCombo_ = nullptr;
    QLabel* clipStatusLabel_ = nullptr;
    QLabel* clipMetaLabel_ = nullptr;
    QLabel* clipCurrentLabel_ = nullptr;
    QTableWidget* clipRecordsTable_ = nullptr;
    QListWidget* chatConversations_ = nullptr;
    QLabel* chatPeerName_ = nullptr;
    QLabel* chatPeerMeta_ = nullptr;
    QTabWidget* chatTabs_ = nullptr;
    QScrollArea* chatScroll_ = nullptr;
    QWidget* chatMessagesHost_ = nullptr;
    QVBoxLayout* chatMessagesLayout_ = nullptr;
    QPlainTextEdit* chatInput_ = nullptr;
    QPushButton* chatSendButton_ = nullptr;
    QPushButton* chatAttachButton_ = nullptr;
    QTableWidget* chatFilesTable_ = nullptr;
    QLabel* chatEmptyLabel_ = nullptr;
    QLabel* chatPlaceholderLabel_ = nullptr;
    QString chatPeerKey_;
    QString chatPeerNameValue_;
    QSystemTrayIcon* tray_ = nullptr;
    bool railCollapsed_ = false;
    bool darkTheme_ = false;
    bool connected_ = false;
    bool linkRequested_ = false;
};

}  // namespace st::ui