// Stable host/add-on contract (v1). Both the main program and add-on DLLs compile
// against this header; it must not include any fennec_host/fennec_ui/fennec_platform header.
//
// Lifecycle:
//   initialize()  prepare state only. Do not start timers, register hotkeys or show
//                 windows yet; the host may load a disabled add-on just to render its
//                 settings page.
//   activate()    start triggers/windows. Called only when the host switch is on.
//   deactivate()  stop timers, unregister hotkeys, hide/destroy surfaces immediately.
//   shutdown()    release everything. The host object and services pointer are valid
//                 until this call returns; the add-on must not call the host afterwards.
//
// All callbacks and methods run on the GUI thread. Implementations must not throw
// across the DLL boundary. The add-on and host must use the same Qt build and the
// same MSVC runtime (/MD) because QWidget/QJsonObject cross the boundary.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QUrl>
#include <QtGlobal>
#include <QtPlugin>

#include <functional>
#include <memory>

class QObject;
class QWidget;

namespace fennec::addon {

inline constexpr int kApiVersion = 1;
inline constexpr const char* kAddonInterfaceIid = "com.simpletouch.st.Addon/1.0";

enum class LogLevel { Debug, Info, Warning, Error };

struct HostInfo {
    QString app_version;
    QString qt_version;
    QString data_dir;   // created per add-on, writable
    QString cache_dir;  // created per add-on, disposable
    bool dark_theme = false;
    QString accent_color = QStringLiteral("#3482FF");
};

using SubscriptionId = quint64;
using EventCallback = std::function<void(const QJsonObject&)>;

// Data/action bridge. Keys are fixed and documented in the PC add-on design doc;
// unknown keys must return {"ok":false,"error":"unsupported"} instead of crashing.
class IHostServices {
public:
    virtual ~IHostServices() = default;

    [[nodiscard]] virtual HostInfo hostInfo() const = 0;
    [[nodiscard]] virtual QJsonObject query(const QString& key,
                                            const QJsonObject& args = {}) const = 0;
    virtual QJsonObject invoke(const QString& action, const QJsonObject& args = {}) = 0;

    // Event names: theme, device, messages, transfer, shared, clipboard.
    // Callbacks are invoked on the GUI thread and must be removed in shutdown().
    virtual SubscriptionId subscribe(const QString& event, EventCallback callback) = 0;
    virtual void unsubscribe(SubscriptionId id) = 0;

    virtual void log(LogLevel level, const QString& message) = 0;
};

struct FaviconStats {
    int entries = 0;
    qint64 bytes = 0;
};

// Optional host capability shared by all add-ons. The host implements this on the
// same object as IHostServices; use favicon_service() below instead of adding a
// virtual method to IHostServices (keeps the v1 IHostServices vtable compatible).
// Usage: if (auto* icons = favicon_service(services)) icons->request(...);
//
// Only http(s) page URLs are accepted. The service requests domain-level data
// (favicon.ico and the site root), never cookies, referrers or full bookmark paths.
// All methods and callbacks run on the GUI thread. `request()` may invoke the
// callback after it returns; a callback is skipped if `context` is destroyed.
class IFaviconService {
public:
    virtual ~IFaviconService() = default;

    // Cached 64x64 PNG, or an empty QByteArray when no icon is available.
    [[nodiscard]] virtual QByteArray cached_png(const QUrl& page_url) const = 0;

    // Asynchronous fetch. A failed fetch reports an empty QByteArray exactly once.
    // The callback must not be invoked after `context` is destroyed.
    virtual void request(const QUrl& page_url, QObject* context,
                         std::function<void(const QByteArray&)> callback) = 0;

    [[nodiscard]] virtual FaviconStats stats() const = 0;
    virtual void clear_cache() = 0;
};

// Returns nullptr when the host does not expose the optional favicon capability.
[[nodiscard]] inline IFaviconService* favicon_service(IHostServices* services) {
    return services != nullptr ? dynamic_cast<IFaviconService*>(services) : nullptr;
}

class IAddon {
public:
    virtual ~IAddon() = default;

    virtual bool initialize(IHostServices* services, QString* error) = 0;
    virtual bool activate(QString* error) = 0;
    virtual void deactivate() = 0;
    virtual void shutdown() = 0;

    // Returns a widget owned by the host dialog. May be nullptr when the add-on has no
    // settings. The add-on must not delete it after returning it.
    virtual QWidget* createSettingsWidget(QWidget* parent) = 0;

    [[nodiscard]] virtual bool hasSurface() const = 0;
    virtual void showSurface() = 0;
};

}  // namespace fennec::addon

Q_DECLARE_INTERFACE(fennec::addon::IAddon, "com.simpletouch.st.Addon/1.0")