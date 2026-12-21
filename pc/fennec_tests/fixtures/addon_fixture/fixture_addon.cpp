// Minimal add-on used by the AddonManager tests. It writes observable marker files in
// the host-provided data directory; it creates no windows, timers or hotkeys.
#include <QDir>
#include <QFile>
#include <QObject>

#include "fennec/addon/addon_api.h"

namespace {

class FixtureAddon final : public QObject, public fennec::addon::IAddon {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.simpletouch.st.Addon/1.0" FILE "fixture.json")
    Q_INTERFACES(fennec::addon::IAddon)

public:
    bool initialize(fennec::addon::IHostServices* services, QString* error) override {
        if (services == nullptr) {
            if (error != nullptr) *error = QStringLiteral("services missing");
            return false;
        }
        services_ = services;
        data_dir_ = services->hostInfo().data_dir;
        QDir().mkpath(data_dir_);
        QFile marker(QDir(data_dir_).filePath(QStringLiteral("initialized.txt")));
        if (!marker.open(QIODevice::WriteOnly)) {
            if (error != nullptr) *error = marker.errorString();
            return false;
        }
        marker.write("initialized");
        return true;
    }

    bool activate(QString* error) override {
        if (services_ == nullptr) {
            if (error != nullptr) *error = QStringLiteral("not initialized");
            return false;
        }
        QFile marker(QDir(data_dir_).filePath(QStringLiteral("active.txt")));
        if (!marker.open(QIODevice::WriteOnly)) {
            if (error != nullptr) *error = marker.errorString();
            return false;
        }
        marker.write("active");
        active_ = true;
        return true;
    }

    void deactivate() override {
        QFile::remove(QDir(data_dir_).filePath(QStringLiteral("active.txt")));
        active_ = false;
    }

    void shutdown() override {
        deactivate();
        services_ = nullptr;
    }

    QWidget* createSettingsWidget(QWidget* parent) override {
        static_cast<void>(parent);
        return nullptr;
    }

    [[nodiscard]] bool hasSurface() const override { return true; }

    void showSurface() override {
        QFile marker(QDir(data_dir_).filePath(QStringLiteral("surface.txt")));
        if (marker.open(QIODevice::WriteOnly)) marker.write("shown");
    }

private:
    fennec::addon::IHostServices* services_ = nullptr;
    QString data_dir_;
    bool active_ = false;
};

}  // namespace

#include "fixture_addon.moc"