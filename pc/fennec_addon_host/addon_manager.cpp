#include "fennec/addon_host/addon_manager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLibrary>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <utility>

namespace fennec::addon_host {
namespace {

QString status_text_for(const AddonDescriptor& d) {
    if (!d.error.isEmpty()) return QStringLiteral("不可用");
    if (d.active) return QStringLiteral("运行中");
    if (d.loaded) return QStringLiteral("已加载");
    if (d.enabled) return QStringLiteral("已启用");
    return QStringLiteral("已停用");
}

QStringList dll_candidates(const QString& dir) {
    QDir d(dir);
    const auto infos = d.entryInfoList({QStringLiteral("*.dll")}, QDir::Files, QDir::Name);
    QStringList out;
    out.reserve(infos.size());
    for (const auto& info : infos) out.append(info.absoluteFilePath());
    return out;
}

}  // namespace

QString AddonDescriptor::status_text() const { return status_text_for(*this); }

AddonManager::AddonManager(QString addons_dir, QString config_dir, QObject* parent)
    : QObject(parent),
      addons_dir_(std::move(addons_dir)),
      config_dir_(std::move(config_dir)),
      state_path_(QDir(config_dir_).filePath(QStringLiteral("addons.json"))) {
    QDir().mkpath(config_dir_);
    loadState();
    migrateLegacyIdentity();
}

AddonManager::~AddonManager() { shutdown(); }

void AddonManager::setServicesFactory(ServicesFactory factory) {
    services_factory_ = std::move(factory);
}

QString AddonManager::dataDir(const QString& id) const {
    return QDir(config_dir_).filePath(QStringLiteral("addons/") + id);
}

void AddonManager::loadState() {
    state_ = QJsonObject{{QStringLiteral("version"), 1},
                         {QStringLiteral("addons"), QJsonObject{}}};
    QFile file(state_path_);
    if (!file.exists()) return;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "[addons] cannot read" << state_path_ << file.errorString();
        return;
    }
    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
        file.close();
        const QString backup = state_path_ + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(state_path_, backup);
        qWarning() << "[addons] addons.json is corrupt; backed up to" << backup;
        return;
    }
    const QJsonObject parsed = doc.object();
    const int version = parsed.value(QStringLiteral("version")).toInt(1);
    if (version > 1) {
        file.close();
        const QString backup = state_path_ + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(state_path_, backup);
        qWarning() << "[addons] addons.json version" << version
                   << "is newer than this host; backed up to" << backup;
        return;
    }
    state_ = parsed;
    if (!state_.value(QStringLiteral("addons")).isObject()) {
        state_[QStringLiteral("addons")] = QJsonObject{};
    }
    state_[QStringLiteral("version")] = 1;
}

void AddonManager::migrateLegacyIdentity() {
    const QString old_id = QStringLiteral("com.simpletouch.negone");
    const QString new_id = QStringLiteral("com.fennectools.negone");

    const QString old_dir = dataDir(old_id);
    const QString new_dir = dataDir(new_id);
    if (!QDir(new_dir).exists() && QDir(old_dir).exists()) {
        if (!QDir().rename(old_dir, new_dir)) {
            QDir().mkpath(new_dir);
            QDirIterator it(old_dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                            QDirIterator::Subdirectories);
            const QDir source(old_dir);
            while (it.hasNext()) {
                it.next();
                const QString rel = source.relativeFilePath(it.filePath());
                const QString dst = QDir(new_dir).filePath(rel);
                if (it.fileInfo().isDir()) {
                    QDir().mkpath(dst);
                } else {
                    QDir().mkpath(QFileInfo(dst).path());
                    QFile::copy(it.filePath(), dst);
                }
            }
            qInfo().noquote() << "[addons] copied legacy data" << old_dir << "->" << new_dir;
        } else {
            qInfo().noquote() << "[addons] renamed legacy data" << old_dir << "->" << new_dir;
        }
    }

    auto addons = state_.value(QStringLiteral("addons")).toObject();
    if (!addons.contains(new_id) && addons.contains(old_id)) {
        addons[new_id] = addons.value(old_id);
        addons.remove(old_id);
        state_[QStringLiteral("addons")] = addons;
        if (!saveState(nullptr)) {
            qWarning() << "[addons] could not persist ID migration";
        } else {
            qInfo().noquote() << "[addons] migrated state" << old_id << "->" << new_id;
        }
    }
}

bool AddonManager::saveState(QString* error) {
    QSaveFile file(state_path_);
    if (!file.open(QIODevice::WriteOnly)) {
        const QString message = QStringLiteral("无法写入 %1: %2")
                                    .arg(state_path_, file.errorString());
        if (error != nullptr) *error = message;
        qWarning() << "[addons]" << message;
        return false;
    }
    file.write(QJsonDocument(state_).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        const QString message = file.errorString();
        if (error != nullptr) *error = message;
        qWarning() << "[addons] commit failed:" << message;
        return false;
    }
    return true;
}

bool AddonManager::stateEnabled(const QString& id) const {
    const auto addons = state_.value(QStringLiteral("addons")).toObject();
    return addons.value(id).toObject().value(QStringLiteral("enabled")).toBool(false);
}

void AddonManager::persistEnabled(const QString& id, bool enabled) {
    auto addons = state_.value(QStringLiteral("addons")).toObject();
    auto entry = addons.value(id).toObject();
    entry[QStringLiteral("enabled")] = enabled;
    addons[id] = entry;
    state_[QStringLiteral("addons")] = addons;
    state_[QStringLiteral("version")] = 1;
    QString ignored;
    saveState(&ignored);
}

void AddonManager::applyMetadata(Record& record, const QJsonObject& plugin_meta) {
    QJsonObject data = plugin_meta.value(QStringLiteral("MetaData")).toObject();
    if (data.isEmpty()) data = plugin_meta;

    auto& d = record.descriptor;
    d.id = data.value(QStringLiteral("id")).toString().trimmed();
    d.name = data.value(QStringLiteral("name")).toString().trimmed();
    d.version = data.value(QStringLiteral("version")).toString().trimmed();
    d.description = data.value(QStringLiteral("description")).toString().trimmed();
    d.author = data.value(QStringLiteral("author")).toString().trimmed();
    d.api_version = data.value(QStringLiteral("apiVersion")).toInt(0);

    static const QRegularExpression id_re(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{2,127}$"));
    if (d.id.isEmpty() || !id_re.match(d.id).hasMatch()) {
        setError(record, QStringLiteral("组件元数据缺少合法 id"));
        return;
    }
    if (d.name.isEmpty()) d.name = d.id;
    if (d.version.isEmpty()) d.version = QStringLiteral("0.0.0");
    if (d.api_version != fennec::addon::kApiVersion) {
        setError(record, QStringLiteral("组件 API v%1，主程序需要 v%2")
                             .arg(d.api_version)
                             .arg(fennec::addon::kApiVersion));
        return;
    }
    const QString icon = data.value(QStringLiteral("icon")).toString();
    if (!icon.isEmpty()) {
        const QFileInfo icon_info(QDir(d.root_dir).filePath(icon));
        if (icon_info.exists() && icon_info.isFile()) d.icon_path = icon_info.absoluteFilePath();
    }
}

void AddonManager::scan() {
    if (scanned_ || shutdown_) return;
    scanned_ = true;
    QDir root(addons_dir_);
    if (!root.exists()) {
        qInfo() << "[addons] directory does not exist:" << addons_dir_;
        return;
    }

    const auto dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QSet<QString> seen_ids;
    for (const auto& dir_info : dirs) {
        const QString dir_path = dir_info.absoluteFilePath();
        const auto dlls = dll_candidates(dir_path);
        if (dlls.isEmpty()) continue;

        QString dll_path = dlls.front();
        for (const auto& candidate : dlls) {
            if (QFileInfo(candidate).completeBaseName() == dir_info.fileName()) {
                dll_path = candidate;
                break;
            }
        }

        auto record = std::make_unique<Record>();
        record->descriptor.dll_path = dll_path;
        record->descriptor.root_dir = dir_path;

        QPluginLoader probe(dll_path);
        const QJsonObject plugin_meta = probe.metaData();
        if (plugin_meta.isEmpty()) {
            setError(*record, QStringLiteral("不是有效的 Qt 组件（缺少元数据）"));
            records_.push_back(std::move(record));
            continue;
        }
        applyMetadata(*record, plugin_meta);
        if (seen_ids.contains(record->descriptor.id)) {
            setError(*record, QStringLiteral("组件 id 重复：%1").arg(record->descriptor.id));
            records_.push_back(std::move(record));
            continue;
        }
        seen_ids.insert(record->descriptor.id);
        record->descriptor.enabled = stateEnabled(record->descriptor.id);
        records_.push_back(std::move(record));
    }

    std::sort(records_.begin(), records_.end(),
              [](const std::unique_ptr<Record>& a, const std::unique_ptr<Record>& b) {
                  return QString::compare(a->descriptor.name, b->descriptor.name,
                                          Qt::CaseInsensitive) < 0;
              });
    qInfo() << "[addons] discovered" << records_.size() << "add-on(s) in" << addons_dir_;
    emit changed();
}

AddonManager::Record* AddonManager::findRecord(const QString& id) {
    for (auto& record : records_) {
        if (record->descriptor.id == id) return record.get();
    }
    return nullptr;
}

const AddonManager::Record* AddonManager::findRecord(const QString& id) const {
    for (const auto& record : records_) {
        if (record->descriptor.id == id) return record.get();
    }
    return nullptr;
}

void AddonManager::setError(Record& record, const QString& error) {
    record.descriptor.error = error;
    qWarning() << "[addons]" << record.descriptor.id << error;
}

QString AddonManager::runtimeLockPath(const Record& record) const {
    return QDir(dataDir(record.descriptor.id)).filePath(QStringLiteral("runtime.lock"));
}

void AddonManager::clearRuntimeLock(Record& record) {
    if (!record.lock_written) return;
    QFile::remove(runtimeLockPath(record));
    record.lock_written = false;
}

bool AddonManager::loadRecord(Record& record, QString* error) {
    auto& d = record.descriptor;
    if (record.loader && record.addon != nullptr) return true;
    if (!d.error.isEmpty()) {
        if (error != nullptr) *error = d.error;
        return false;
    }
    if (!services_factory_) {
        const QString message = QStringLiteral("宿主未提供 services factory");
        setError(record, message);
        if (error != nullptr) *error = message;
        return false;
    }

    auto loader = std::make_unique<QPluginLoader>(d.dll_path);
    QObject* instance = loader->instance();
    if (instance == nullptr) {
        const QString message =
            QStringLiteral("加载失败：%1").arg(loader->errorString());
        setError(record, message);
        if (error != nullptr) *error = message;
        return false;
    }
    auto* addon = qobject_cast<fennec::addon::IAddon*>(instance);
    if (addon == nullptr) {
        const QString message = QStringLiteral("DLL 未实现 IAddon 接口");
        setError(record, message);
        loader->unload();
        if (error != nullptr) *error = message;
        return false;
    }

    ServicesBundle bundle = services_factory_(d);
    if (!bundle.services) {
        const QString message = QStringLiteral("宿主服务创建失败");
        setError(record, message);
        loader->unload();
        if (error != nullptr) *error = message;
        return false;
    }

    QString init_error;
    if (!addon->initialize(bundle.services.get(), &init_error)) {
        const QString message =
            init_error.isEmpty() ? QStringLiteral("组件初始化失败") : init_error;
        setError(record, message);
        bundle.services.reset();
        addon->shutdown();
        loader->unload();
        if (error != nullptr) *error = message;
        return false;
    }

    // Keep the DLL resident for the process lifetime. Unloading a Qt Widgets plugin that
    // may still have objects is not reliable; deactivate() stops all behavior instead.
    loader->setLoadHints(QLibrary::PreventUnloadHint);
    record.loader = std::move(loader);
    record.addon = addon;
    record.services = std::move(bundle.services);
    record.publish = std::move(bundle.publish);
    d.loaded = true;
    d.error.clear();
    d.has_surface = addon->hasSurface();
    return true;
}

bool AddonManager::activateRecord(Record& record, QString* error) {
    auto& d = record.descriptor;
    if (record.addon == nullptr) {
        if (!loadRecord(record, error)) return false;
    }
    if (d.active) return true;

    QDir().mkpath(dataDir(d.id));
    QFile lock(runtimeLockPath(record));
    if (lock.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        lock.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8());
        lock.close();
        record.lock_written = true;
    }

    QString activate_error;
    if (!record.addon->activate(&activate_error)) {
        const QString message = activate_error.isEmpty()
                                    ? QStringLiteral("组件启动失败")
                                    : activate_error;
        setError(record, message);
        clearRuntimeLock(record);
        d.active = false;
        if (error != nullptr) *error = message;
        return false;
    }
    d.active = true;
    d.error.clear();
    return true;
}

void AddonManager::deactivateRecord(Record& record) {
    if (record.addon != nullptr) record.addon->deactivate();
    clearRuntimeLock(record);
    record.descriptor.active = false;
}

void AddonManager::releaseRecord(Record& record) {
    deactivateRecord(record);
    if (record.addon != nullptr) record.addon->shutdown();
    record.addon = nullptr;
    record.services.reset();
    record.publish = {};
    record.descriptor.loaded = false;
    if (record.loader) {
        record.loader->unload();
        record.loader.reset();
    }
}

bool AddonManager::ensureLoaded(const QString& id, QString* error) {
    if (shutdown_) return false;
    if (!scanned_) scan();
    Record* record = findRecord(id);
    if (record == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未找到组件 %1").arg(id);
        return false;
    }
    if (record->loader && record->addon != nullptr) return true;
    // Metadata failures are permanent until the DLL/metadata changes; only a previous
    // load/activate failure is retryable.
    if (record->descriptor.id.isEmpty() ||
        record->descriptor.api_version != fennec::addon::kApiVersion) {
        if (error != nullptr) {
            *error = record->descriptor.error.isEmpty()
                         ? QStringLiteral("组件元数据不兼容")
                         : record->descriptor.error;
        }
        return false;
    }
    record->descriptor.error.clear();
    return loadRecord(*record, error);
}

bool AddonManager::setEnabled(const QString& id, bool enabled, QString* error) {
    if (shutdown_) return false;
    if (!scanned_) scan();
    Record* record = findRecord(id);
    if (record == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未找到组件 %1").arg(id);
        return false;
    }
    auto& d = record->descriptor;
    if (enabled) {
        if (!ensureLoaded(id, error)) {
            d.enabled = false;
            persistEnabled(id, false);
            emit changed();
            return false;
        }
        if (!activateRecord(*record, error)) {
            d.enabled = false;
            persistEnabled(id, false);
            emit changed();
            return false;
        }
        d.enabled = true;
        persistEnabled(id, true);
        emit changed();
        return true;
    }

    deactivateRecord(*record);
    d.enabled = false;
    persistEnabled(id, false);
    emit changed();
    return true;
}

void AddonManager::loadEnabled() {
    if (shutdown_) return;
    if (!scanned_) scan();
    bool any = false;
    for (auto& record : records_) {
        auto& d = record->descriptor;
        if (!stateEnabled(d.id) || !d.error.isEmpty()) {
            d.enabled = stateEnabled(d.id) && d.error.isEmpty();
            continue;
        }
        d.enabled = true;

        // A stale lock means the previous process died while the add-on was active.
        // Do not risk a crash loop: pause it and require an explicit re-enable.
        const QString lock_path = runtimeLockPath(*record);
        if (QFile::exists(lock_path)) {
            setError(*record, QStringLiteral("上次运行未正常退出，已暂停加载；可重新启用"));
            QFile::remove(lock_path);
            d.enabled = false;
            persistEnabled(d.id, false);
            any = true;
            continue;
        }

        QString error;
        if (!loadRecord(*record, &error) || !activateRecord(*record, &error)) {
            d.enabled = false;
            persistEnabled(d.id, false);
            if (d.error.isEmpty()) setError(*record, error);
            any = true;
            continue;
        }
        any = true;
    }
    if (any) emit changed();
}

bool AddonManager::showSurface(const QString& id, QString* error) {
    if (!ensureLoaded(id, error)) return false;
    Record* record = findRecord(id);
    if (record == nullptr) return false;
    if (!record->descriptor.active) {
        if (error != nullptr) *error = QStringLiteral("组件未启用");
        return false;
    }
    if (record->addon == nullptr || !record->descriptor.has_surface) {
        if (error != nullptr) *error = QStringLiteral("组件没有可显示界面");
        return false;
    }
    record->addon->showSurface();
    return true;
}

QWidget* AddonManager::createSettingsWidget(const QString& id, QWidget* parent,
                                            QString* error) {
    if (!ensureLoaded(id, error)) return nullptr;
    Record* record = findRecord(id);
    if (record == nullptr || record->addon == nullptr) {
        if (error != nullptr) *error = QStringLiteral("组件未加载");
        return nullptr;
    }
    QWidget* widget = record->addon->createSettingsWidget(parent);
    if (widget == nullptr && error != nullptr) {
        *error = QStringLiteral("组件没有提供设置页面");
    }
    return widget;
}

QVector<AddonDescriptor> AddonManager::descriptors() const {
    QVector<AddonDescriptor> out;
    out.reserve(static_cast<int>(records_.size()));
    for (const auto& record : records_) out.push_back(record->descriptor);
    return out;
}

QJsonObject AddonManager::summary() const {
    QJsonArray addons;
    for (const auto& record : records_) {
        const auto& d = record->descriptor;
        addons.append(QJsonObject{
            {QStringLiteral("id"), d.id},
            {QStringLiteral("name"), d.name},
            {QStringLiteral("version"), d.version},
            {QStringLiteral("apiVersion"), d.api_version},
            {QStringLiteral("enabled"), d.enabled},
            {QStringLiteral("loaded"), d.loaded},
            {QStringLiteral("active"), d.active},
            {QStringLiteral("hasSurface"), d.has_surface},
            {QStringLiteral("status"), d.status_text()},
            {QStringLiteral("error"), d.error},
            {QStringLiteral("path"), d.dll_path},
        });
    }
    return QJsonObject{
        {QStringLiteral("addonsDir"), addons_dir_},
        {QStringLiteral("configDir"), config_dir_},
        {QStringLiteral("addons"), addons},
    };
}

void AddonManager::broadcast(const QString& event, const QJsonObject& payload) {
    for (auto& record : records_) {
        if (record->loader && record->publish) record->publish(event, payload);
    }
}

void AddonManager::shutdown() {
    if (shutdown_) return;
    shutdown_ = true;
    for (auto& record : records_) releaseRecord(*record);
    records_.clear();
}

}  // namespace fennec::addon_host