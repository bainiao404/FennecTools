// Connection/LAN state machine: owns the Bluetooth LinkRunner, LAN server,
// discovery responder, session runner, pairing identity and the retry/transport
// signals consumed by the UI. Session construction itself stays in the
// composition root and is injected through runner factories.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/host/connection/link_runner.h"
#include "fennec/transport/lan/lan_device_book.h"

namespace fennec::transport {
class TcpTransport;
}

namespace fennec::host {

class LanDiscoveryResponder;
class LanServer;
class LanSessionRunner;

struct ConnectionTarget {
    QString device_name;
    QString address;
    int reconnect_retries = 0;
};

struct ConnectionControllerDeps {
    fennec::domain::AgentSettings& settings;
    std::function<bool()> save_settings;
    // Factories are supplied by AppController so this controller never needs the
    // core executor, injection, clipboard, audio or chat services directly.
    std::function<std::unique_ptr<LinkRunner>()> make_link_runner;
    std::function<std::unique_ptr<LanSessionRunner>(
        std::function<void(fennec::transport::TcpTransport*)>)> make_lan_runner;
    std::function<bool()> audio_available;
    std::function<bool()> mic_available;
    std::function<bool()> gamepad_available;
};

class ConnectionController : public QObject {
    Q_OBJECT

public:
    explicit ConnectionController(ConnectionControllerDeps deps, QObject* parent = nullptr);
    ~ConnectionController() override;

    ConnectionController(const ConnectionController&) = delete;
    ConnectionController& operator=(const ConnectionController&) = delete;

    [[nodiscard]] const fennec::domain::AgentSettings& settings() const { return settings_; }
    [[nodiscard]] ConnectionTarget target() const;
    // Persists target device/address/retry count without starting a link.
    void saveConnectionTarget(const QString& device, const QString& address,
                              int reconnect_retries);
    // Starts LAN services first when the mode allows, then Bluetooth unless mode=lan.
    void startLink(const QString& device, const QString& address, int reconnect_retries);
    void stopLink();

    [[nodiscard]] LinkState linkState() const;
    [[nodiscard]] LinkStats linkStats() const;
    [[nodiscard]] QString stateText() const { return state_text_; }
    [[nodiscard]] QString activeTransport() const { return active_transport_; }
    [[nodiscard]] bool audioAvailable() const;
    [[nodiscard]] bool micAvailable() const;
    [[nodiscard]] bool gamepadAvailable() const;

    // ---- LAN (protocol v1.12) ----
    [[nodiscard]] bool lanListening() const;
    [[nodiscard]] quint16 lanPort() const;
    [[nodiscard]] bool lanDiscoveryRunning() const;
    [[nodiscard]] QString lanLastError() const { return lan_last_error_; }
    [[nodiscard]] QString lanPcId() const { return settings_.lan_pc_id; }
    [[nodiscard]] QString lanPairCode() const { return settings_.lan_pair_code; }
    [[nodiscard]] QStringList lanAddresses() const;
    [[nodiscard]] QString connectionMode() const { return settings_.connection_mode; }
    [[nodiscard]] bool lanServerEnabled() const { return settings_.lan_server_enabled; }
    [[nodiscard]] bool lanDiscoveryEnabled() const { return settings_.lan_discovery_enabled; }
    [[nodiscard]] int lanConfiguredPort() const { return settings_.lan_port; }
    [[nodiscard]] QVector<fennec::domain::AgentPairedLanDevice> lanPairedDevices() const {
        return settings_.lan_paired_devices;
    }
    [[nodiscard]] QString lanActiveDeviceName() const { return lan_active_name_; }

    bool setLanServerEnabled(bool enabled);
    bool setLanDiscoveryEnabled(bool enabled);
    bool setLanPort(int port);
    bool setConnectionMode(const QString& mode);
    bool setLanPairCode(const QString& code, QString* error = nullptr);
    QString regenerateLanPairCode();
    bool removeLanPairedDevice(const QString& device_id);
    bool clearLanPairedDevices();

    // ---- Active-link commands (delegated by AppController) ----
    void setMoveScale(double scale);
    void pushClipboardNow();
    void setFileSaveDirectory(const QString& directory);
    void sendFile(const QString& path);
    void cancelFileTransfer();
    bool sendChatText(const QString& peer_key, const QString& text, QString* error);
    bool sendChatAttachment(const QString& peer_key, const QString& path,
                            const QString& caption, QString* error);
    void applyClipboardSettings();
    void notifyFolderRootsChanged();
    void notifyFolderRootsChanged(const QString& changed_path);
    void notifyTilesChanged();

    // Stops every link and LAN service. Idempotent; called from aboutToQuit.
    void shutdown();

signals:
    void stateChanged(QString status);
    void connected(QString peer, std::uint16_t version, std::uint32_t caps);
    void linkEnded(QString reason);
    void errorOccurred(QString message);
    void gaveUp(QString reason);
    void lanStatusChanged();
    void lanDevicesChanged();
    void transportChanged(QString transport);
    void fileTransferProgress(QString direction, QString name, qint64 bytes_done,
                              qint64 total_bytes, int state, QString error);
    void clipboardPushStarted(QString kind, int bytes);
    void clipboardPushFinished(bool ok, QString detail);
    void clipboardPasteApplied(quint32 id, quint8 kind, quint8 result);
    void chatChanged(QString peer_key);
    void chatAttachmentProgress(QString peer_key, quint64 message_id, qint64 bytes_done,
                                qint64 total_bytes);
    /// 蓝牙链路已排定退避重连（attempt/delay/maxRetries 供 UI 显示剩余秒数）
    void retryScheduled(int attempt, int delayMs, int maxRetries);
    void retryCleared();

private:
    void ensureLanIdentity();
    void loadLanBook();
    void persistLanBook();
    void initializeLanServices();
    void startLanServices();
    void stopLanServices();
    void refreshLanInfo();
    void onLanAuthenticated(fennec::transport::TcpTransport* transport, QString device_id,
                            QString device_name, bool pairing, QByteArray issued_token);
    void onLanSessionClosed(LanSessionRunner* runner, const QString& reason);
    void onLanServerListening(bool listening, quint16 port, const QString& error);
    void applyLanRuntimeSettings();
    bool saveSettings();
    [[nodiscard]] std::string serverPairCode() const;
    [[nodiscard]] std::string serverActiveLanDevice() const;
    [[nodiscard]] QString advertisedPcName() const;
    void setActiveTransport(const QString& transport);

    fennec::domain::AgentSettings& settings_;
    ConnectionControllerDeps deps_;
    std::unique_ptr<LinkRunner> runner_;

    std::unique_ptr<LanServer> lan_server_;
    std::unique_ptr<LanDiscoveryResponder> lan_discovery_;
    std::unique_ptr<LanSessionRunner> lan_runner_;
    fennec::transport::LanDeviceBook lan_book_;
    std::array<std::uint8_t, 16> lan_pc_id_{};

    mutable std::mutex lan_mutex_;  // server-thread reads of pair code / active device
    std::string lan_pair_code_;
    std::string lan_active_device_;
    QString lan_active_name_;
    QString lan_last_error_;
    QStringList lan_addresses_;
    QString active_transport_;
    bool lan_services_started_ = false;
    bool bt_paused_for_lan_ = false;
    bool link_desired_ = false;
    bool shutdown_ = false;

    QString state_text_ = QStringLiteral("未连接");
};

}  // namespace fennec::host