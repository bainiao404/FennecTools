// The "settings" page (stack index 1): pointer sensitivity, audio mirror, microphone
// uplink, LAN server/pairing and config/about cards. Extracted from GateWindow.
#pragma once

#include <QWidget>

#include <functional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QVBoxLayout;

namespace fennec::host {
class SettingsController;
}

namespace fennec::addon_host {
class AddonManager;
}

namespace fennec::ui {

class SettingsPage : public QWidget {
public:
    using LogCallback =
        std::function<void(const QString& event, const QString& result)>;
    using LanChangedCallback = std::function<void()>;

    explicit SettingsPage(fennec::host::SettingsController* controller,
                          fennec::addon_host::AddonManager* addons, LogCallback log,
                          LanChangedCallback lan_changed, QWidget* parent = nullptr);

    // Refresh only the fields owned by this page (connection page handles its own).
    void refreshLan();
    void refreshAddons();

private:
    void notifyLanChanged();

    fennec::host::SettingsController* controller_ = nullptr;
    fennec::addon_host::AddonManager* addons_ = nullptr;
    QVBoxLayout* addon_rows_layout_ = nullptr;
    LogCallback log_;
    LanChangedCallback lan_changed_;
    QWidget* mode_seg_ = nullptr;
    QCheckBox* lan_server_check_ = nullptr;
    QCheckBox* lan_discovery_check_ = nullptr;
    QSpinBox* lan_port_spin_ = nullptr;
    QLineEdit* pair_code_edit_ = nullptr;
    QListWidget* lan_paired_list_ = nullptr;
    QPushButton* lan_remove_button_ = nullptr;
};

}  // namespace fennec::ui