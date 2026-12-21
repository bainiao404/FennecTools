// Persistent trust/enabled state for user widget packages (`widgets.json`).
// Unknown per-package fields survive a save so newer builds can add metadata.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace fennec::negone {

struct WidgetPackageState {
    QString id;
    QString version;
    QString kind = QStringLiteral("declarative");
    bool enabled = false;
    bool trusted = false;
    QStringList permissions;
    QStringList roots;
    QJsonObject raw;
};

class WidgetPackageStateStore {
public:
    explicit WidgetPackageStateStore(QString path);

    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

    [[nodiscard]] QVector<WidgetPackageState> all() const { return packages_; }
    [[nodiscard]] const WidgetPackageState* find(const QString& id) const;
    [[nodiscard]] WidgetPackageState* find(const QString& id);
    void upsert(const WidgetPackageState& state);
    void remove(const QString& id);
    [[nodiscard]] const QString& path() const { return path_; }

private:
    QString path_;
    QVector<WidgetPackageState> packages_;
    QJsonObject raw_;
};

}  // namespace fennec::negone