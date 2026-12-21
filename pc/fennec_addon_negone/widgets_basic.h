// Built-in widget content factory (M3/M4 efficiency set).
#pragma once

#include <QJsonObject>
#include <QString>

#include "widget_context.h"

class QWidget;

namespace fennec::negone {

[[nodiscard]] bool is_basic_widget_type(const QString& type);
[[nodiscard]] QWidget* create_basic_widget_content(const QString& type,
                                                   const QJsonObject& config,
                                                   const WidgetEnvironment& environment,
                                                   WidgetConfigUpdate update,
                                                   QWidget* parent);

}  // namespace fennec::negone