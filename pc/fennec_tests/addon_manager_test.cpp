#include "doctest/doctest.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <memory>
#include <utility>

#include "fennec/addon_host/addon_manager.h"

namespace {

constexpr const char* kFixtureId = "com.fennectools.fixture";

class FixtureServices final : public fennec::addon::IHostServices {
public:
    explicit FixtureServices(QString data_dir) : data_dir_(std::move(data_dir)) {
        QDir().mkpath(data_dir_);
        QDir().mkpath(QDir(data_dir_).filePath(QStringLiteral("cache")));
    }

    [[nodiscard]] fennec::addon::HostInfo hostInfo() const override {
        fennec::addon::HostInfo info;
        info.app_version = QStringLiteral("test");
        info.qt_version = QStringLiteral("test");
        info.data_dir = data_dir_;
        info.cache_dir = QDir(data_dir_).filePath(QStringLiteral("cache"));
        return info;
    }
    [[nodiscard]] QJsonObject query(const QString&, const QJsonObject&) const override {
        return {};
    }
    QJsonObject invoke(const QString&, const QJsonObject&) override { return {}; }
    fennec::addon::SubscriptionId subscribe(const QString&,
                                        fennec::addon::EventCallback) override {
        return ++next_;
    }
    void unsubscribe(fennec::addon::SubscriptionId) override {}
    void log(fennec::addon::LogLevel, const QString&) override {}

private:
    QString data_dir_;
    fennec::addon::SubscriptionId next_ = 0;
};

QString fixture_addons_dir() {
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("addons-test"));
}

std::unique_ptr<fennec::addon_host::AddonManager> make_manager(const QString& config_dir) {
    auto manager = std::make_unique<fennec::addon_host::AddonManager>(
        fixture_addons_dir(), config_dir);
    manager->setServicesFactory([config_dir](const fennec::addon_host::AddonDescriptor& d) {
        const QString data_dir = QDir(config_dir).filePath(QStringLiteral("addons/") + d.id);
        auto services = std::make_unique<FixtureServices>(data_dir);
        auto* raw = services.get();
        fennec::addon_host::AddonManager::ServicesBundle bundle;
        bundle.services = std::move(services);
        bundle.publish = [raw](const QString& event, const QJsonObject& payload) {
            static_cast<void>(raw);
            static_cast<void>(event);
            static_cast<void>(payload);
        };
        return bundle;
    });
    manager->scan();
    return manager;
}

const fennec::addon_host::AddonDescriptor* fixture(const QVector<fennec::addon_host::AddonDescriptor>& all) {
    for (const auto& descriptor : all) {
        if (descriptor.id == QString::fromLatin1(kFixtureId)) return &descriptor;
    }
    return nullptr;
}

QJsonObject read_state(const QString& config_dir) {
    QFile file(QDir(config_dir).filePath(QStringLiteral("addons.json")));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

QString active_marker(const QString& config_dir) {
    return QDir(config_dir)
        .filePath(QStringLiteral("addons/%1/active.txt").arg(QString::fromLatin1(kFixtureId)));
}

}  // namespace

TEST_CASE("addon manager: discovers the fixture add-on disabled by default") {
    QTemporaryDir config;
    REQUIRE(config.isValid());
    auto manager = make_manager(config.path());
    const auto all = manager->descriptors();
    const auto* addon = fixture(all);
    REQUIRE(addon != nullptr);
    CHECK(addon->api_version == fennec::addon::kApiVersion);
    CHECK(addon->version == QStringLiteral("0.1.0"));
    CHECK_FALSE(addon->enabled);
    CHECK_FALSE(addon->active);
    CHECK(addon->error.isEmpty());
}

TEST_CASE("addon manager: enable activates and disable stops without unloading") {
    QTemporaryDir config;
    REQUIRE(config.isValid());
    auto manager = make_manager(config.path());
    QString error;

    REQUIRE(manager->setEnabled(QString::fromLatin1(kFixtureId), true, &error));
    CHECK(error.isEmpty());
    const auto active_descriptors = manager->descriptors();
    const auto* active_addon = fixture(active_descriptors);
    REQUIRE(active_addon != nullptr);
    CHECK(active_addon->enabled);
    CHECK(active_addon->active);
    CHECK(QFile::exists(active_marker(config.path())));
    CHECK(read_state(config.path())
              .value(QStringLiteral("addons"))
              .toObject()
              .value(QString::fromLatin1(kFixtureId))
              .toObject()
              .value(QStringLiteral("enabled"))
              .toBool());

    REQUIRE(manager->setEnabled(QString::fromLatin1(kFixtureId), false, &error));
    const auto stopped_descriptors = manager->descriptors();
    const auto* stopped = fixture(stopped_descriptors);
    REQUIRE(stopped != nullptr);
    CHECK_FALSE(stopped->enabled);
    CHECK_FALSE(stopped->active);
    CHECK(stopped->loaded);  // kept resident for the settings page
    CHECK_FALSE(QFile::exists(active_marker(config.path())));
    CHECK_FALSE(read_state(config.path())
                    .value(QStringLiteral("addons"))
                    .toObject()
                    .value(QString::fromLatin1(kFixtureId))
                    .toObject()
                    .value(QStringLiteral("enabled"))
                    .toBool());
}

TEST_CASE("addon manager: stale runtime lock pauses the add-on") {
    QTemporaryDir config;
    REQUIRE(config.isValid());
    const QString id = QString::fromLatin1(kFixtureId);
    const QString data_dir =
        QDir(config.path()).filePath(QStringLiteral("addons/") + id);
    QDir().mkpath(data_dir);
    QFile lock(QDir(data_dir).filePath(QStringLiteral("runtime.lock")));
    REQUIRE(lock.open(QIODevice::WriteOnly));
    lock.write("stale");
    lock.close();

    QFile state(QDir(config.path()).filePath(QStringLiteral("addons.json")));
    REQUIRE(state.open(QIODevice::WriteOnly));
    state.write(R"({"version":1,"addons":{"com.fennectools.fixture":{"enabled":true}}})");
    state.close();

    auto manager = make_manager(config.path());
    manager->loadEnabled();
    const auto descriptors = manager->descriptors();
    const auto* addon = fixture(descriptors);
    REQUIRE(addon != nullptr);
    CHECK_FALSE(addon->enabled);
    CHECK_FALSE(addon->active);
    CHECK(addon->error.contains(QStringLiteral("上次运行未正常退出")));
    CHECK_FALSE(QFile::exists(QDir(data_dir).filePath(QStringLiteral("runtime.lock"))));
}

TEST_CASE("addon manager: corrupt state file is backed up and ignored") {
    QTemporaryDir config;
    REQUIRE(config.isValid());
    const QString path = QDir(config.path()).filePath(QStringLiteral("addons.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("{not json");
    file.close();

    auto manager = make_manager(config.path());
    const auto descriptors = manager->descriptors();
    const auto* addon = fixture(descriptors);
    REQUIRE(addon != nullptr);
    CHECK_FALSE(addon->enabled);
    CHECK(QFile::exists(path + QStringLiteral(".bak")));
}

TEST_CASE("addon manager: surface and shutdown lifecycle") {
    QTemporaryDir config;
    REQUIRE(config.isValid());
    auto manager = make_manager(config.path());
    const QString id = QString::fromLatin1(kFixtureId);
    QString error;
    REQUIRE(manager->setEnabled(id, true, &error));
    REQUIRE(manager->showSurface(id, &error));
    CHECK(QFile::exists(QDir(config.path())
                            .filePath(QStringLiteral("addons/%1/surface.txt").arg(id))));

    const auto summary = manager->summary();
    const auto addons = summary.value(QStringLiteral("addons")).toArray();
    REQUIRE(addons.size() == 1);
    const auto item = addons.at(0).toObject();
    CHECK(item.value(QStringLiteral("active")).toBool());
    CHECK(item.value(QStringLiteral("status")).toString() == QStringLiteral("运行中"));

    manager->shutdown();
    CHECK_FALSE(QFile::exists(active_marker(config.path())));
    CHECK_FALSE(QFile::exists(QDir(config.path())
                                  .filePath(QStringLiteral("addons/%1/runtime.lock").arg(id))));
}

TEST_CASE("addon manager: unknown add-on id is rejected") {
    QTemporaryDir config;
    REQUIRE(config.isValid());
    auto manager = make_manager(config.path());
    QString error;
    CHECK_FALSE(manager->setEnabled(QStringLiteral("not.installed"), true, &error));
    CHECK(error.contains(QStringLiteral("未找到组件")));
}