#include "doctest/doctest.h"

#include <QByteArray>
#include <QJsonObject>
#include <QUrl>

#include "st/addon/addon_api.h"

namespace {

class PlainHost : public st::addon::IHostServices {
public:
    [[nodiscard]] st::addon::HostInfo hostInfo() const override { return {}; }
    [[nodiscard]] QJsonObject query(const QString&,
                                    const QJsonObject& = {}) const override {
        return {};
    }
    QJsonObject invoke(const QString&, const QJsonObject& = {}) override {
        return {};
    }
    st::addon::SubscriptionId subscribe(const QString&,
                                        st::addon::EventCallback) override {
        return 0;
    }
    void unsubscribe(st::addon::SubscriptionId) override {}
    void log(st::addon::LogLevel, const QString&) override {}
};

class FaviconHost final : public PlainHost, public st::addon::IFaviconService {
public:
    [[nodiscard]] QByteArray cached_png(const QUrl&) const override {
        return QByteArrayLiteral("png");
    }
    void request(const QUrl&, QObject* context,
                 std::function<void(const QByteArray&)> callback) override {
        if (callback && context != nullptr) callback(QByteArrayLiteral("png"));
    }
    [[nodiscard]] st::addon::FaviconStats stats() const override {
        return st::addon::FaviconStats{2, 100};
    }
    void clear_cache() override { cleared = true; }

    bool cleared = false;
};

}  // namespace

TEST_CASE("addon api: optional favicon service is discoverable without vtable change") {
    PlainHost plain;
    CHECK(st::addon::favicon_service(&plain) == nullptr);

    FaviconHost host;
    st::addon::IHostServices* base = &host;
    auto* favicon = st::addon::favicon_service(base);
    REQUIRE(favicon != nullptr);
    CHECK(favicon == static_cast<st::addon::IFaviconService*>(&host));
    CHECK(favicon->cached_png(QUrl(QStringLiteral("https://example.com"))) ==
          QByteArrayLiteral("png"));
    CHECK(favicon->stats().entries == 2);
    CHECK(favicon->stats().bytes == 100);
    favicon->clear_cache();
    CHECK(host.cleared);
}