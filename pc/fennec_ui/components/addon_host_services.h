// Host-side implementation of the add-on data/action bridge. Lives in fennec_ui because it
// is allowed to depend on AppController and the UI shell; add-ons only see JSON.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

#include "fennec/addon/addon_api.h"

namespace fennec::host {
class AppController;
}

namespace fennec::favicon {
class FaviconService;
}

namespace fennec::ui {

class AddonHostServices final : public QObject,
                                public fennec::addon::IHostServices,
                                public fennec::addon::IFaviconService {
public:
    struct Context {
        fennec::host::AppController* controller = nullptr;
        QString addon_id;
        QString data_dir;
        QString cache_dir;
        fennec::favicon::FaviconService* favicons = nullptr;
        std::function<void()> show_main;
        std::function<void(const QString&)> open_page;
        std::function<void(const QString&)> open_chat;
        std::function<void()> start_connection;
        std::function<void()> stop_connection;
        std::function<bool()> dark_theme;
    };

    explicit AddonHostServices(Context context, QObject* parent = nullptr);
    ~AddonHostServices() override;

    AddonHostServices(const AddonHostServices&) = delete;
    AddonHostServices& operator=(const AddonHostServices&) = delete;

    // fennec::addon::IHostServices
    [[nodiscard]] fennec::addon::HostInfo hostInfo() const override;
    [[nodiscard]] QJsonObject query(const QString& key,
                                    const QJsonObject& args = {}) const override;
    QJsonObject invoke(const QString& action, const QJsonObject& args = {}) override;
    fennec::addon::SubscriptionId subscribe(const QString& event,
                                        fennec::addon::EventCallback callback) override;
    void unsubscribe(fennec::addon::SubscriptionId id) override;
    void log(fennec::addon::LogLevel level, const QString& message) override;

    // fennec::addon::IFaviconService
    [[nodiscard]] QByteArray cached_png(const QUrl& page_url) const override;
    void request(const QUrl& page_url, QObject* context,
                 std::function<void(const QByteArray&)> callback) override;
    [[nodiscard]] fennec::addon::FaviconStats stats() const override;
    void clear_cache() override;

    // Host-wide events (currently theme) arrive through AddonManager::broadcast.
    void publishEvent(const QString& event, const QJsonObject& payload);

private:
    struct Subscriber {
        fennec::addon::SubscriptionId id = 0;
        fennec::addon::EventCallback callback;
    };

    void connectHostSignals();
    void emitEvent(const QString& event, const QJsonObject& payload);

    [[nodiscard]] QJsonObject deviceStatus() const;
    [[nodiscard]] QJsonObject recentMessages(int limit) const;
    [[nodiscard]] QJsonObject transferStatus() const;
    [[nodiscard]] QJsonObject sharedRoots() const;
    [[nodiscard]] QJsonObject clipboardStatus() const;
    [[nodiscard]] QJsonObject clipboardThumbnail(const QJsonObject& args) const;
    [[nodiscard]] QJsonObject commandsList() const;

    Context context_;
    QHash<QString, QVector<Subscriber>> subscribers_;
    fennec::addon::SubscriptionId next_subscription_ = 1;
};

}  // namespace fennec::ui