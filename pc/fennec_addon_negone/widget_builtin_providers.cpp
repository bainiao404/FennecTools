#include "widget_builtin_providers.h"

#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>
#include <utility>

#include "widget_catalog.h"
#include "widget_provider.h"
#include "widget_registry.h"
#include "widgets_basic.h"
#include "widgets_content.h"
#include "widgets_host.h"

namespace fennec::negone {
namespace {

using CreateFn = std::function<QWidget*(const QString&, const QJsonObject&,
                                        const WidgetEnvironment&, WidgetConfigUpdate,
                                        QWidget*)>;

class FamilyProvider final : public WidgetProvider {
public:
    FamilyProvider(QVector<QString> types, CreateFn create)
        : types_(std::move(types)), create_(std::move(create)) {}

    [[nodiscard]] QVector<QString> types() const override { return types_; }

    QWidget* create(const QString& type, const QJsonObject& config,
                    const WidgetEnvironment& environment, WidgetConfigUpdate update,
                    QWidget* parent) override {
        return create_(type, config, environment, std::move(update), parent);
    }

private:
    QVector<QString> types_;
    CreateFn create_;
};

QVector<WidgetDescriptor> pick(const QVector<WidgetDescriptor>& all,
                               const QSet<QString>& types) {
    QVector<WidgetDescriptor> result;
    for (const auto& descriptor : all) {
        if (types.contains(descriptor.type)) result.push_back(descriptor);
    }
    return result;
}

QVector<QString> type_list(const QVector<WidgetDescriptor>& descriptors) {
    QVector<QString> types;
    types.reserve(descriptors.size());
    for (const auto& descriptor : descriptors) types.push_back(descriptor.type);
    return types;
}

}  // namespace

bool register_builtin_widgets(WidgetRegistry& registry, QString* error) {
    if (error != nullptr) error->clear();
    const auto catalog = WidgetCatalog::all();

    const QSet<QString> basic_types = {
        QStringLiteral("clock"), QStringLiteral("note"), QStringLiteral("todo"),
        QStringLiteral("system"), QStringLiteral("shortcut"), QStringLiteral("folder")};
    const QSet<QString> host_types = {
        QStringLiteral("device"), QStringLiteral("clipboard"),
        QStringLiteral("messages"), QStringLiteral("transfer"),
        QStringLiteral("shared"), QStringLiteral("commands")};
    const QSet<QString> content_types = {
        QStringLiteral("recent"), QStringLiteral("photo"), QStringLiteral("weather"),
        QStringLiteral("github"), QStringLiteral("media"), QStringLiteral("resources"),
        QStringLiteral("websearch"), QStringLiteral("bookmarks")};

    const auto basic = pick(catalog, basic_types);
    const auto host = pick(catalog, host_types);
    const auto content = pick(catalog, content_types);

    QString register_error;
    if (!registry.register_provider(
            std::make_unique<FamilyProvider>(
                type_list(basic),
                [](const QString& type, const QJsonObject& config,
                   const WidgetEnvironment& environment, WidgetConfigUpdate update,
                   QWidget* parent) {
                    return create_basic_widget_content(type, config, environment,
                                                       std::move(update), parent);
                }),
            basic, &register_error)) {
        if (error != nullptr) *error = register_error;
        return false;
    }
    if (!registry.register_provider(
            std::make_unique<FamilyProvider>(
                type_list(host),
                [](const QString& type, const QJsonObject& config,
                   const WidgetEnvironment& environment, WidgetConfigUpdate update,
                   QWidget* parent) {
                    return create_host_widget_content(type, config, environment,
                                                      std::move(update), parent);
                }),
            host, &register_error)) {
        if (error != nullptr) *error = register_error;
        return false;
    }
    if (!registry.register_provider(
            std::make_unique<FamilyProvider>(
                type_list(content),
                [](const QString& type, const QJsonObject& config,
                   const WidgetEnvironment& environment, WidgetConfigUpdate update,
                   QWidget* parent) {
                    return create_content_widget_content(type, config, environment,
                                                         std::move(update), parent);
                }),
            content, &register_error)) {
        if (error != nullptr) *error = register_error;
        return false;
    }
    return true;
}

}  // namespace fennec::negone