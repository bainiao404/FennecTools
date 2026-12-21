// Owns user widget packages: discovery, widgets.json trust/enabled state,
// folder/ZIP installation and registry (de)activation. Built-in widgets are
// never touched. Package permissions are approved before the first enable.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <utility>

#include "widget_package_manifest.h"
#include "widget_package_state.h"

namespace fennec::negone {

class WidgetRegistry;

struct WidgetPackageInfo {
    QString id;
    QString name;
    QString version;
    QString kind = QStringLiteral("declarative");
    QString directory;
    bool installed = false;
    bool enabled = false;
    bool trusted = false;
    bool needs_approval = false;
    QStringList permissions;
    QStringList granted_permissions;
    QStringList roots;
    QStringList types;
    QString error;
};

class WidgetPackageManager {
public:
    using ChangedFn = std::function<void()>;

    WidgetPackageManager(WidgetRegistry& registry, QString widgets_dir,
                         QString data_dir);

    bool initialize(QString* error = nullptr);
    void reload();

    [[nodiscard]] QVector<WidgetPackageInfo> packages() const { return infos_; }
    [[nodiscard]] const WidgetPackageInfo* find(const QString& id) const;
    [[nodiscard]] const WidgetPackageManifest* manifest(const QString& id) const;

    bool import_folder(const QString& source_dir, QString* package_id,
                       QString* error = nullptr);
    bool import_zip(const QString& zip_path, QString* package_id,
                    QString* error = nullptr);
    bool grant_and_enable(const QString& id, QStringList roots,
                          bool native_trust_confirmed = false,
                          QString* error = nullptr);
    bool set_enabled(const QString& id, bool enabled, QString* error = nullptr);
    bool remove_package(const QString& id, bool remove_data,
                        QString* error = nullptr);

    void set_changed_callback(ChangedFn callback) { changed_ = std::move(callback); }

    [[nodiscard]] const QString& widgets_dir() const { return widgets_dir_; }
    [[nodiscard]] const QString& data_dir() const { return data_dir_; }

private:
    struct Loaded {
        WidgetPackageInfo info;
        WidgetPackageManifest manifest;
        bool registered = false;
    };

    [[nodiscard]] Loaded* find_loaded(const QString& id);
    [[nodiscard]] bool permissions_granted(const WidgetPackageManifest& manifest,
                                           const WidgetPackageState& state) const;
    void scan();
    void notify_changed();

    WidgetRegistry& registry_;
    QString widgets_dir_;
    QString data_dir_;
    WidgetPackageStateStore state_;
    QVector<Loaded> loaded_;
    QVector<WidgetPackageInfo> infos_;
    ChangedFn changed_;
};

}  // namespace fennec::negone