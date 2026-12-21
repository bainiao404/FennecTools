// Negative-one system resource card (CPU / memory / GPU / VRAM / disk / network).
#pragma once

#include <QJsonObject>
#include <QString>

#include "widget_context.h"

class QWidget;

namespace fennec::negone {

[[nodiscard]] bool is_resource_widget_type(const QString& type);
[[nodiscard]] QWidget* create_resource_widget_content(const QString& type,
                                                      const QJsonObject& config,
                                                      const WidgetEnvironment& environment,
                                                      WidgetConfigUpdate update,
                                                      QWidget* parent);

}  // namespace fennec::negone