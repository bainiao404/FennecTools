// Package management UI: import folder/ZIP, approve declared permissions,
// enable/disable, delete and reload. The manager owns all side effects.
#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

#include <functional>

#include "widget_package_manager.h"

class QCheckBox;
class QListWidget;
class QVBoxLayout;
class QWidget;

namespace fennec::negone {

class WidgetPermissionDialog final : public QDialog {
public:
    WidgetPermissionDialog(const WidgetPackageInfo& info, QWidget* parent = nullptr);

    [[nodiscard]] QStringList roots() const;
    [[nodiscard]] bool native_trusted() const;

private:
    QStringList roots_;
    QListWidget* root_list_ = nullptr;
    QCheckBox* native_trust_ = nullptr;
};

class WidgetPackageDialog final : public QDialog {
public:
    WidgetPackageDialog(WidgetPackageManager* manager, QWidget* parent = nullptr,
                        const QString& style_sheet = {});

    void refresh();

private:
    void import_folder();
    void import_zip();
    void approve(const QString& id);
    void toggle_enabled(const QString& id, bool enabled);
    void remove_package(const QString& id);
    void open_package_dir();

    WidgetPackageManager* manager_ = nullptr;
    QVBoxLayout* packages_layout_ = nullptr;
    QWidget* packages_host_ = nullptr;
};

}  // namespace fennec::negone