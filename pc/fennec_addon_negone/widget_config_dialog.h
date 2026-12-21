// Generic configuration dialog driven by a manifest's config.fields schema.
#pragma once

#include <QDialog>
#include <QHash>
#include <QJsonObject>

#include "widget_descriptor.h"

class QWidget;

namespace fennec::negone {

class WidgetConfigDialog final : public QDialog {
public:
    WidgetConfigDialog(const WidgetDescriptor& descriptor, QJsonObject config,
                       QWidget* parent = nullptr);

    [[nodiscard]] QJsonObject config() const { return config_; }

    // Convenience: exec() and return true only when accepted.
    static bool edit(const WidgetDescriptor& descriptor, QJsonObject* config,
                     QWidget* parent = nullptr);

private:
    void build_fields();
    void accept() override;

    WidgetDescriptor descriptor_;
    QJsonObject config_;
    QHash<QString, QWidget*> editors_;
};

}  // namespace fennec::negone