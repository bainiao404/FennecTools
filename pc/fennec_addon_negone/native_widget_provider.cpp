#include "native_widget_provider.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QPluginLoader>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>

#include "fennec/addon/addon_api.h"
#include "fennec/widget/widget_api.h"
#include "widget_registry.h"

namespace fennec::negone {
namespace {

class NativeWidgetHost final : public QObject, public fennec::widget::IWidgetHost {
public:
    NativeWidgetHost(WidgetEnvironment environment, QString package_dir,
                     QString data_dir, WidgetConfigUpdate update)
        : environment_(std::move(environment)),
          package_dir_(std::move(package_dir)),
          data_dir_(std::move(data_dir)),
          update_(std::move(update)) {}

    [[nodiscard]] fennec::addon::IHostServices* services() const override {
        return environment_.services;
    }
    [[nodiscard]] QString packageDir() const override { return package_dir_; }
    [[nodiscard]] QString dataDir() const override { return data_dir_; }
    [[nodiscard]] bool dark() const override { return environment_.dark; }
    void updateConfig(const QJsonObject& config) override {
        if (update_) update_(config);
    }
    void toast(const QString& text) override {
        if (environment_.toast) environment_.toast(text);
    }

private:
    WidgetEnvironment environment_;
    QString package_dir_;
    QString data_dir_;
    WidgetConfigUpdate update_;
};

bool path_under(const QString& root, const QString& canonical) {
    const QString clean_root = QDir::fromNativeSeparators(root);
    if (canonical.compare(clean_root, Qt::CaseInsensitive) == 0) return true;
    QString prefix = clean_root;
    if (!prefix.endsWith(QLatin1Char('/'))) prefix += QLatin1Char('/');
    return canonical.startsWith(prefix, Qt::CaseInsensitive);
}

const WidgetManifestWidget* find_definition(const WidgetPackageManifest& manifest,
                                            const QString& type) {
    for (const auto& widget : manifest.widgets) {
        if (widget.type == type) return &widget;
    }
    return nullptr;
}

}  // namespace

NativeWidgetProvider::NativeWidgetProvider(WidgetPackageManifest manifest,
                                           QString package_dir, QString data_dir)
    : manifest_(std::move(manifest)),
      package_dir_(std::move(package_dir)),
      data_dir_(QDir(data_dir).filePath(QStringLiteral("widget-data/") +
                                        manifest_.id)) {
    QDir().mkpath(data_dir_);
}

NativeWidgetProvider::~NativeWidgetProvider() {
    // PreventUnloadHint keeps the DLL mapped. Dropping the loader does not unload
    // it, so a stale provider pointer cannot survive into a new package version.
    plugin_ = nullptr;
    loader_.reset();
}

QVector<QString> NativeWidgetProvider::types() const {
    QVector<QString> result;
    result.reserve(manifest_.widgets.size());
    for (const auto& widget : manifest_.widgets) result.push_back(widget.type);
    return result;
}

bool NativeWidgetProvider::ensure_loaded() {
    if (plugin_ != nullptr) return true;
    if (!load_error_.isEmpty()) return false;
    const QString root = QDir(package_dir_).canonicalPath();
    const QString path =
        QFileInfo(QDir(package_dir_).filePath(manifest_.provider)).canonicalFilePath();
    if (root.isEmpty() || path.isEmpty() || !path_under(root, path) ||
        !path.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)) {
        load_error_ = QStringLiteral("原生组件 provider.dll 不存在或路径不合法");
        return false;
    }
    loader_ = std::make_unique<QPluginLoader>(path);
    loader_->setLoadHints(QLibrary::PreventUnloadHint);
    QObject* instance = loader_->instance();
    if (instance == nullptr) {
        load_error_ = QStringLiteral("原生组件加载失败：") + loader_->errorString();
        loader_.reset();
        return false;
    }
    plugin_ = qobject_cast<fennec::widget::IWidgetProvider*>(instance);
    if (plugin_ == nullptr) {
        load_error_ = QStringLiteral("原生组件未实现 WidgetProvider/1.0 接口");
        loader_.reset();
        return false;
    }
    const int version = plugin_->apiVersion();
    if (version != fennec::widget::kApiVersion) {
        load_error_ = QStringLiteral("原生组件 API 版本不兼容：%1（需要 %2）")
                          .arg(version)
                          .arg(fennec::widget::kApiVersion);
        plugin_ = nullptr;
        loader_.reset();
        return false;
    }
    return true;
}

QWidget* NativeWidgetProvider::error_widget(const QString& text,
                                            QWidget* parent) const {
    auto* widget = new QWidget(parent);
    auto* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* label = new QLabel(QStringLiteral("原生组件不可用"), widget);
    label->setObjectName(QStringLiteral("negoneEmptyHint"));
    auto* detail = new QLabel(text, widget);
    detail->setObjectName(QStringLiteral("negoneEmptyHint"));
    detail->setWordWrap(true);
    layout->addWidget(label);
    layout->addWidget(detail);
    layout->addStretch(1);
    return widget;
}

QWidget* NativeWidgetProvider::create(const QString& type, const QJsonObject& config,
                                      const WidgetEnvironment& environment,
                                      WidgetConfigUpdate update, QWidget* parent) {
    const WidgetManifestWidget* definition = find_definition(manifest_, type);
    if (definition == nullptr) return nullptr;
    if (!ensure_loaded()) return error_widget(load_error_, parent);
    auto* host = new NativeWidgetHost(environment, package_dir_, data_dir_,
                                      std::move(update));
    QWidget* widget = plugin_->createWidget(type, config, host, parent);
    if (widget == nullptr) {
        delete host;
        return error_widget(QStringLiteral("组件创建失败"), parent);
    }
    host->setParent(widget);
    return widget;
}

bool register_native_package(WidgetRegistry& registry,
                             const WidgetPackageManifest& manifest,
                             const QString& package_dir, const QString& data_dir,
                             QString* error) {
    if (manifest.kind != QStringLiteral("native")) {
        if (error != nullptr) *error = QStringLiteral("不是原生组件包");
        return false;
    }
    const QFileInfo root(package_dir);
    if (!root.isDir()) {
        if (error != nullptr) *error = QStringLiteral("组件包目录不存在");
        return false;
    }
    const QString canonical = root.canonicalFilePath();
    if (canonical.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("组件包目录不可用");
        return false;
    }
    const auto descriptors = descriptors_for_manifest(manifest);
    return registry.register_provider(
        std::make_unique<NativeWidgetProvider>(manifest, canonical, data_dir),
        descriptors, error);
}

}  // namespace fennec::negone