// Negative-one web search bar with optional recent searches and quick sites.
#pragma once

#include <QJsonObject>
#include <QString>

#include "widget_context.h"

class QWidget;

namespace fennec::negone {

[[nodiscard]] bool is_websearch_widget_type(const QString& type);
[[nodiscard]] QWidget* create_websearch_widget_content(const QString& type,
                                                       const QJsonObject& config,
                                                       const WidgetEnvironment& environment,
                                                       WidgetConfigUpdate update,
                                                       QWidget* parent);

}  // namespace fennec::negone