#include "doctest/doctest.h"

#include <QDir>
#include <QPluginLoader>

#include "fennec/widget/widget_api.h"

using fennec::widget::IWidgetHost;
using fennec::widget::IWidgetProvider;

namespace {

QString fixture_path(const QString& dir) {
    return QDir(QStringLiteral(FENNEC_NATIVE_FIXTURES_DIR))
        .filePath(dir + QStringLiteral("/provider.dll"));
}

}  // namespace

TEST_CASE("native widget API: fixture provider loads with matching interface") {
    QPluginLoader loader(fixture_path(QStringLiteral("native-demo")));
    loader.setLoadHints(QLibrary::PreventUnloadHint);
    QObject* instance = loader.instance();
    REQUIRE(instance != nullptr);
    auto* provider = qobject_cast<IWidgetProvider*>(instance);
    REQUIRE(provider != nullptr);
    CHECK(provider->apiVersion() == fennec::widget::kApiVersion);
}

TEST_CASE("native widget API: incompatible provider version is detectable") {
    QPluginLoader loader(fixture_path(QStringLiteral("native-bad")));
    loader.setLoadHints(QLibrary::PreventUnloadHint);
    QObject* instance = loader.instance();
    REQUIRE(instance != nullptr);
    auto* provider = qobject_cast<IWidgetProvider*>(instance);
    REQUIRE(provider != nullptr);
    CHECK(provider->apiVersion() != fennec::widget::kApiVersion);
}