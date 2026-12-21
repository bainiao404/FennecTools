#include "declarative_widget_view.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

#include "declarative_file_bridge.h"
#include "declarative_js_runtime.h"
#include "declarative_ui_renderer.h"
#include "fennec/addon/addon_api.h"

namespace fennec::negone {
namespace {

constexpr int kScriptLimit = 256 * 1024;
constexpr qint64 kHttpLimit = 512 * 1024;

QString join_under_root(const QString& root_dir, const QString& relative,
                        const QStringList& extensions, QString* canonical_out = nullptr) {
    const QDir root(root_dir);
    const QString root_path = root.canonicalPath();
    QString root_prefix = root_path;
    if (!root_prefix.endsWith(QLatin1Char('/'))) root_prefix += QLatin1Char('/');
    if (root_path.isEmpty() || relative.isEmpty()) return {};
    const QString canonical = QFileInfo(root.filePath(relative)).canonicalFilePath();
    if (canonical.isEmpty() || !canonical.startsWith(root_prefix, Qt::CaseInsensitive)) {
        return {};
    }
    bool extension_ok = false;
    for (const auto& extension : extensions) {
        if (canonical.endsWith(extension, Qt::CaseInsensitive)) {
            extension_ok = true;
            break;
        }
    }
    if (!extension_ok) return {};
    if (canonical_out != nullptr) *canonical_out = canonical;
    return canonical;
}

}  // namespace

DeclarativeWidgetView::DeclarativeWidgetView(WidgetManifestWidget definition,
                                             QJsonObject config,
                                             WidgetEnvironment environment,
                                             QString package_dir, QString package_id,
                                             QStringList package_permissions,
                                             QStringList granted_roots,
                                             WidgetConfigUpdate update, QWidget* parent)
    : QWidget(parent),
      definition_(std::move(definition)),
      config_(effective_widget_config(definition_, config)),
      environment_(std::move(environment)),
      package_dir_(std::move(package_dir)),
      package_id_(std::move(package_id)),
      update_(std::move(update)) {
    setObjectName(QStringLiteral("negoneDeclarativeView"));
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(2);

    for (const auto& permission : package_permissions) {
        const QString prefix = QStringLiteral("net.https.");
        if (permission.startsWith(prefix)) {
            allowed_hosts_.push_back(permission.mid(prefix.size()));
        }
    }

    const bool allow_read = package_permissions.contains(QStringLiteral("files.read"));
    const bool allow_write = package_permissions.contains(QStringLiteral("files.write"));
    if ((allow_read || allow_write) && environment_.services != nullptr) {
        const QString addon_data = environment_.services->hostInfo().data_dir;
        if (!addon_data.isEmpty()) {
            const QString data_dir =
                QDir(addon_data).filePath(QStringLiteral("widget-data/") + package_id_);
            files_ = new DeclarativeFileBridge(package_dir_, data_dir, allow_read,
                                               allow_write, granted_roots, this);
        }
    }

    runtime_ = std::make_unique<DeclarativeJsRuntime>();
    QString canonical;
    script_path_ = join_under_root(package_dir_, definition_.script,
                                   {QStringLiteral(".js")}, &canonical);
    runtime_->set_script_path(definition_.script);
    if (script_path_.isEmpty()) {
        show_error(QStringLiteral("组件脚本不可用"), definition_.script);
    } else {
        QFile file(canonical);
        if (!file.open(QIODevice::ReadOnly) || file.size() > kScriptLimit) {
            script_path_.clear();
            show_error(QStringLiteral("无法读取组件脚本"), definition_.script);
        } else {
            script_source_ = QString::fromUtf8(file.readAll());
            runtime_->set_script_path(definition_.script);
        }
    }

    render_timer_ = new QTimer(this);
    render_timer_->setSingleShot(true);
    render_timer_->setInterval(40);
    connect(render_timer_, &QTimer::timeout, this, [this]() { render_content(); });

    subscribe_events();
    start_http_sources();
    if (!script_source_.isEmpty()) {
        refresh_host_data();
        render_content();
    }
}

DeclarativeWidgetView::~DeclarativeWidgetView() {
    stop_http_sources();
    unsubscribe_events();
}

void DeclarativeWidgetView::subscribe_events() {
    if (environment_.services == nullptr) return;
    QStringList events;
    for (const auto& source : definition_.data) {
        if (source.type != QStringLiteral("host")) continue;
        for (const auto& event : source.events) {
            if (!events.contains(event)) events.push_back(event);
        }
    }
    for (const auto& event : events) {
        const auto id = environment_.services->subscribe(
            event, [this](const QJsonObject&) {
                refresh_host_data();
                schedule_render();
            });
        if (id != 0) subscriptions_.push_back(id);
    }
}

void DeclarativeWidgetView::unsubscribe_events() {
    if (environment_.services == nullptr) return;
    for (const auto id : subscriptions_) environment_.services->unsubscribe(id);
    subscriptions_.clear();
}

void DeclarativeWidgetView::refresh_host_data() {
    for (const auto& source : definition_.data) {
        if (source.type != QStringLiteral("host")) continue;
        if (environment_.services == nullptr) {
            data_.insert(source.id,
                         QJsonObject{{QStringLiteral("ok"), false},
                                     {QStringLiteral("error"),
                                      QStringLiteral("宿主服务不可用")}});
            continue;
        }
        data_.insert(source.id, environment_.services->query(source.query));
    }
}

void DeclarativeWidgetView::schedule_render() {
    if (render_timer_ != nullptr) render_timer_->start();
}

void DeclarativeWidgetView::apply_config(const QJsonObject& config) {
    config_ = effective_widget_config(definition_, config);
    stop_http_sources();
    for (const auto& source : definition_.data) {
        if (source.type == QStringLiteral("http")) data_.remove(source.id);
    }
    start_http_sources();
    refresh_host_data();
    render_content();
}

void DeclarativeWidgetView::clear_content() {
    if (layout_ == nullptr) return;
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) delete widget;
        delete item;
    }
}

void DeclarativeWidgetView::show_error(const QString& text, const QString& detail) {
    clear_content();
    auto* label = new QLabel(text, this);
    label->setObjectName(QStringLiteral("negoneEmptyHint"));
    label->setWordWrap(true);
    label->setStyleSheet(QStringLiteral("QLabel { color:%1; font-size:11px; }")
                             .arg(environment_.dark ? QStringLiteral("#FF6961")
                                                    : QStringLiteral("#D70015")));
    if (!detail.isEmpty()) label->setToolTip(detail);
    layout_->addWidget(label);
    layout_->addStretch(1);
}

void DeclarativeWidgetView::render_content() {
    if (script_source_.isEmpty() || layout_ == nullptr) return;
    QJsonObject context;
    context.insert(QStringLiteral("config"), config_);
    context.insert(QStringLiteral("data"), data_);
    context.insert(QStringLiteral("dark"), environment_.dark);
    context.insert(QStringLiteral("width"), width());
    context.insert(QStringLiteral("height"), height());
    context.insert(QStringLiteral("type"), definition_.type);
    const auto rendered = runtime_->render(script_source_, context, 150, files_);
    if (!rendered.ok) {
        show_error(rendered.timed_out ? QStringLiteral("脚本超时") : QStringLiteral("脚本错误"),
                   rendered.error);
        return;
    }
    clear_content();
    DeclarativeUiContext ui;
    ui.dark = environment_.dark;
    ui.package_dir = package_dir_;
    ui.allowed_actions = definition_.actions;
    ui.on_action = [this](const QString& action, const QJsonObject& args) {
        invoke_action(action, args);
    };
    if (environment_.services != nullptr) {
        const auto info = environment_.services->hostInfo();
        if (!info.accent_color.isEmpty()) ui.accent_color = info.accent_color;
    }
    QString error;
    QWidget* content = build_declarative_ui(rendered.tree, ui, this, &error);
    if (content == nullptr) {
        show_error(QStringLiteral("界面树无效"), error);
        return;
    }
    layout_->addWidget(content, 1);
}

void DeclarativeWidgetView::invoke_action(const QString& action, const QJsonObject& args) {
    if (!definition_.actions.contains(action)) {
        if (environment_.toast) environment_.toast(QStringLiteral("组件未声明该操作"));
        return;
    }
    if (environment_.services == nullptr) {
        if (environment_.toast) environment_.toast(QStringLiteral("宿主服务不可用"));
        return;
    }
    const auto result = environment_.services->invoke(action, args);
    if (!result.value(QStringLiteral("ok")).toBool()) {
        const QString error = result.value(QStringLiteral("error")).toString();
        if (environment_.toast) {
            environment_.toast(error.isEmpty() ? QStringLiteral("操作失败") : error);
        }
    }
    refresh_host_data();
    schedule_render();
}

void DeclarativeWidgetView::start_http_sources() {
    for (const auto& source : definition_.data) {
        if (source.type != QStringLiteral("http")) continue;
        auto* timer = new QTimer(this);
        timer->setInterval(std::max(30, source.refresh_seconds) * 1000);
        const WidgetDataSource copy = source;
        connect(timer, &QTimer::timeout, this, [this, copy]() { fetch_http(copy); });
        http_timers_.insert(source.id, timer);
        timer->start();
        fetch_http(source);
    }
}

void DeclarativeWidgetView::stop_http_sources() {
    for (auto* timer : http_timers_) {
        if (timer == nullptr) continue;
        timer->stop();
        timer->deleteLater();
    }
    http_timers_.clear();
    for (auto it = http_replies_.begin(); it != http_replies_.end(); ++it) {
        QNetworkReply* reply = it.key();
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    http_replies_.clear();
}

QString DeclarativeWidgetView::expand_url(const QString& template_url) const {
    static const QRegularExpression placeholder(
        QStringLiteral("\\{\\{config\\.([A-Za-z_][A-Za-z0-9_.-]*)\\}\\}"));
    QString result = template_url;
    auto match = placeholder.match(result);
    while (match.hasMatch()) {
        const QString key = match.captured(1);
        const QJsonValue value = config_.value(key);
        if (value.isUndefined() || value.isNull()) return {};
        QString text;
        if (value.isString()) {
            text = QString::fromLatin1(QUrl::toPercentEncoding(value.toString()));
        } else if (value.isDouble()) {
            text = QString::number(value.toDouble(), 'g', 12);
        } else {
            return {};
        }
        result.replace(match.capturedStart(), match.capturedLength(), text);
        match = placeholder.match(result, match.capturedStart() + text.size());
    }
    return result;
}

bool DeclarativeWidgetView::host_allowed(const QString& host) const {
    for (const auto& allowed : allowed_hosts_) {
        if (allowed.compare(host, Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

void DeclarativeWidgetView::fetch_http(const WidgetDataSource& source) {
    const QString expanded = expand_url(source.url);
    const QUrl url(expanded);
    if (expanded.isEmpty() || url.scheme() != QStringLiteral("https") ||
        url.host().isEmpty() || !host_allowed(url.host())) {
        data_.insert(source.id,
                     QJsonObject{{QStringLiteral("ok"), false},
                                 {QStringLiteral("error"),
                                  QStringLiteral("HTTPS 地址不在组件白名单内")}});
        schedule_render();
        return;
    }
    if (network_ == nullptr) network_ = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("FennecTools-Negone/1.0"));
    request.setTransferTimeout(10000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    for (auto it = source.headers.begin(); it != source.headers.end(); ++it) {
        request.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
    }
    if (!source.headers.contains(QStringLiteral("Accept"))) {
        request.setRawHeader("Accept", "application/json");
    }
    QNetworkReply* reply =
        source.method == QStringLiteral("POST")
            ? network_->post(request, QByteArray())
            : network_->get(request);
    const QString id = source.id;
    http_replies_.insert(reply, id);

    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, reply, id](qint64 received, qint64 total) {
                Q_UNUSED(total);
                if (received > kHttpLimit && http_replies_.contains(reply)) {
                    http_replies_.remove(reply);
                    data_.insert(id,
                                 QJsonObject{{QStringLiteral("ok"), false},
                                             {QStringLiteral("error"),
                                              QStringLiteral("HTTP 响应超过 512KB")}});
                    reply->disconnect(this);
                    reply->abort();
                    reply->deleteLater();
                    schedule_render();
                }
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
        if (!http_replies_.contains(reply)) return;
        http_replies_.remove(reply);
        const auto error = reply->error();
        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (status >= 300 && status < 400) {
            data_.insert(id, QJsonObject{{QStringLiteral("ok"), false},
                                         {QStringLiteral("error"),
                                          QStringLiteral("HTTP 重定向被拒绝")}});
            schedule_render();
            return;
        }
        if (error != QNetworkReply::NoError) {
            data_.insert(id, QJsonObject{{QStringLiteral("ok"), false},
                                         {QStringLiteral("error"), reply->errorString()}});
            schedule_render();
            return;
        }
        if (body.size() > kHttpLimit) {
            data_.insert(id, QJsonObject{{QStringLiteral("ok"), false},
                                         {QStringLiteral("error"),
                                          QStringLiteral("HTTP 响应超过 512KB")}});
            schedule_render();
            return;
        }
        QJsonParseError parse_error{};
        const auto document = QJsonDocument::fromJson(body, &parse_error);
        if (parse_error.error == QJsonParseError::NoError) {
            if (document.isObject()) {
                data_.insert(id, document.object());
            } else if (document.isArray()) {
                data_.insert(id, document.array());
            } else {
                data_.insert(id, QJsonObject{{QStringLiteral("ok"), true},
                                             {QStringLiteral("value"),
                                              QJsonValue::fromVariant(
                                                  document.toVariant())}});
            }
        } else {
            data_.insert(id, QJsonObject{
                                 {QStringLiteral("ok"), true},
                                 {QStringLiteral("text"), QString::fromUtf8(body.left(65536))}});
        }
        schedule_render();
    });
}

}  // namespace fennec::negone