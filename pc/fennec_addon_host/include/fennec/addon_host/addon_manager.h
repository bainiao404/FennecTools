// Generic add-on discovery/lifecycle host. Knows only metadata + the stable API; it
// never includes an add-on's headers and never links an add-on target.
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPluginLoader>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>
#include <vector>

#include "fennec/addon/addon_api.h"

class QWidget;

namespace fennec::addon_host {

struct AddonDescriptor {
    QString id;
    QString name;
    QString version;
    QString description;
    QString author;
    QString dll_path;
    QString root_dir;
    QString icon_path;
    int api_version = 0;

    bool enabled = false;
    bool loaded = false;
    bool active = false;
    bool has_surface = false;
    QString error;  // non-empty = unusable / last failure

    [[nodiscard]] bool usable() const { return error.isEmpty(); }
    [[nodiscard]] QString status_text() const;
};

class AddonManager : public QObject {
    Q_OBJECT

public:
    // The host supplies one bundle per loaded add-on. `publish` is used for host-wide
    // events (theme) and must stay valid while the bundle is alive.
    struct ServicesBundle {
        std::unique_ptr<fennec::addon::IHostServices> services;
        std::function<void(const QString&, const QJsonObject&)> publish;
    };
    using ServicesFactory = std::function<ServicesBundle(const AddonDescriptor&)>;

    AddonManager(QString addons_dir, QString config_dir, QObject* parent = nullptr);
    ~AddonManager() override;

    AddonManager(const AddonManager&) = delete;
    AddonManager& operator=(const AddonManager&) = delete;

    void setServicesFactory(ServicesFactory factory);

    // Scans <addons_dir>/<id>/<id>.dll and merges with addons.json state. Safe to call
    // before the GUI is shown; it reads metadata but does not instantiate add-ons.
    void scan();

    // Loads and activates every add-on whose switch is on. Idempotent.
    void loadEnabled();

    bool setEnabled(const QString& id, bool enabled, QString* error = nullptr);
    bool ensureLoaded(const QString& id, QString* error = nullptr);
    bool showSurface(const QString& id, QString* error = nullptr);

    // Loads (if needed) without activating, then returns a host-owned settings widget.
    QWidget* createSettingsWidget(const QString& id, QWidget* parent,
                                  QString* error = nullptr);

    [[nodiscard]] QVector<AddonDescriptor> descriptors() const;
    [[nodiscard]] QJsonObject summary() const;
    [[nodiscard]] QString addonsDir() const { return addons_dir_; }
    [[nodiscard]] QString configDir() const { return config_dir_; }
    [[nodiscard]] QString dataDir(const QString& id) const;

    // Fan out a host event to loaded add-ons (e.g. theme).
    void broadcast(const QString& event, const QJsonObject& payload);

    // Stops all add-ons, releases services and loaders. Idempotent.
    void shutdown();

signals:
    void changed();

private:
    struct Record {
        AddonDescriptor descriptor;
        std::unique_ptr<QPluginLoader> loader;
        fennec::addon::IAddon* addon = nullptr;
        std::unique_ptr<fennec::addon::IHostServices> services;
        std::function<void(const QString&, const QJsonObject&)> publish;
        bool lock_written = false;
    };

    void loadState();
    void migrateLegacyIdentity();
    bool saveState(QString* error = nullptr);
    void persistEnabled(const QString& id, bool enabled);
    [[nodiscard]] bool stateEnabled(const QString& id) const;

    Record* findRecord(const QString& id);
    [[nodiscard]] const Record* findRecord(const QString& id) const;

    void applyMetadata(Record& record, const QJsonObject& plugin_meta);
    bool loadRecord(Record& record, QString* error);
    bool activateRecord(Record& record, QString* error);
    void deactivateRecord(Record& record);
    void releaseRecord(Record& record);
    void setError(Record& record, const QString& error);
    void clearRuntimeLock(Record& record);
    [[nodiscard]] QString runtimeLockPath(const Record& record) const;

    QString addons_dir_;
    QString config_dir_;
    QString state_path_;
    QJsonObject state_;
    std::vector<std::unique_ptr<Record>> records_;
    ServicesFactory services_factory_;
    bool scanned_ = false;
    bool shutdown_ = false;
};

}  // namespace fennec::addon_host