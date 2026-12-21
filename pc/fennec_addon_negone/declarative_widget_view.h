// Declarative widget content: host/HTTP data snapshots -> JS render(ctx) ->
// generated QWidget tree. JS never receives QObjects from the host.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <memory>

#include "widget_context.h"
#include "widget_package_manifest.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class QVBoxLayout;

namespace fennec::negone {

class DeclarativeFileBridge;
class DeclarativeJsRuntime;

class DeclarativeWidgetView final : public QWidget {
public:
    DeclarativeWidgetView(WidgetManifestWidget definition, QJsonObject config,
                          WidgetEnvironment environment, QString package_dir,
                          QString package_id, QStringList package_permissions,
                          QStringList granted_roots, WidgetConfigUpdate update,
                          QWidget* parent = nullptr);
    ~DeclarativeWidgetView() override;

    DeclarativeWidgetView(const DeclarativeWidgetView&) = delete;
    DeclarativeWidgetView& operator=(const DeclarativeWidgetView&) = delete;

    void apply_config(const QJsonObject& config);

private:
    void refresh_host_data();
    void render_content();
    void show_error(const QString& text, const QString& detail = {});
    void clear_content();
    void subscribe_events();
    void unsubscribe_events();
    void start_http_sources();
    void stop_http_sources();
    void fetch_http(const WidgetDataSource& source);
    [[nodiscard]] QString expand_url(const QString& template_url) const;
    [[nodiscard]] bool host_allowed(const QString& host) const;
    void invoke_action(const QString& action, const QJsonObject& args);
    void schedule_render();

    WidgetManifestWidget definition_;
    QJsonObject config_;
    WidgetEnvironment environment_;
    QString package_dir_;
    QString package_id_;
    WidgetConfigUpdate update_;
    std::unique_ptr<DeclarativeJsRuntime> runtime_;
    QString script_source_;
    QString script_path_;
    QJsonObject data_;
    QVector<quint64> subscriptions_;
    QHash<QString, QTimer*> http_timers_;
    QHash<QNetworkReply*, QString> http_replies_;
    QNetworkAccessManager* network_ = nullptr;
    QVBoxLayout* layout_ = nullptr;
    QTimer* render_timer_ = nullptr;
    QStringList allowed_hosts_;
    DeclarativeFileBridge* files_ = nullptr;
};

}  // namespace fennec::negone