// The "connection" page (stack index 0): BT/LAN target fields, start/stop, retry
// countdown, recent activity, LAN status/caps cards and pairing tips.
#pragma once

#include <QString>
#include <QWidget>

#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTimer;

namespace st::host {
class ConnectionController;
}

namespace st::ui {

class ConnectionPage : public QWidget {
public:
    using LogCallback =
        std::function<void(const QString& event, const QString& result)>;
    using NotifyCallback =
        std::function<void(const QString& title, const QString& body)>;
    using NavigateCallback = std::function<void(int page_index)>;
    using LanChangedCallback = std::function<void()>;

    explicit ConnectionPage(st::host::ConnectionController* controller, LogCallback log,
                            NotifyCallback notify, NavigateCallback navigate,
                            LanChangedCallback lan_changed, QWidget* parent = nullptr);

    // Public entry points used by the tray and --autostart.
    void start();
    void stop();

    void refreshState();
    // Connection-page half of GateWindow::refreshLanUi.
    void refreshLan();
    void setDarkTheme(bool dark);
    void appendActivity(const QString& event, const QString& result);

private:
    void onConnectClicked();
    void onRetryScheduled(int attempt, int delayMs, int maxRetries);
    void onRetryCleared();
    void updateRetryCountdown();
    void updateConnectButton(bool show_stop);
    void onConnected(const QString& peer, std::uint32_t caps);
    void onGaveUp(const QString& reason);

    st::host::ConnectionController* controller_ = nullptr;
    LogCallback log_;
    NotifyCallback notify_;
    NavigateCallback navigate_;
    LanChangedCallback lan_changed_;

    QLabel* device_label_ = nullptr;
    QLabel* device_meta_ = nullptr;
    QPushButton* connect_button_ = nullptr;
    QLabel* retry_label_ = nullptr;
    QTimer* retry_timer_ = nullptr;
    qint64 retry_deadline_ms_ = 0;
    int retry_attempt_ = 0;
    int retry_max_ = 0;
    QString connected_peer_;
    bool link_requested_ = false;
    bool gate_connected_ = false;

    QLineEdit* device_edit_ = nullptr;
    QLineEdit* address_edit_ = nullptr;
    QSpinBox* reconnect_spin_ = nullptr;
    QWidget* target_mode_seg_ = nullptr;

    QTableWidget* log_table_ = nullptr;
    QLabel* lan_status_label_ = nullptr;
    QLabel* lan_address_label_ = nullptr;
    QLabel* transport_label_ = nullptr;
    QLabel* lan_pair_stat_label_ = nullptr;
    QLabel* lan_paired_stat_label_ = nullptr;
    QLabel* cap_lan_label_ = nullptr;
    QLabel* cap_audio_label_ = nullptr;
    QLabel* gamepad_label_ = nullptr;
    bool dark_ = false;
};

}  // namespace st::ui