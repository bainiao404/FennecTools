// Negative-one read-only local browser bookmarks widget.
#pragma once

#include <QJsonObject>
#include <QString>

#include "widget_context.h"

class QWidget;

namespace fennec::negone {

[[nodiscard]] bool is_bookmarks_widget_type(const QString& type);
[[nodiscard]] QWidget* create_bookmarks_widget_content(const QString& type,
                                                       const QJsonObject& config,
                                                       const WidgetEnvironment& environment,
                                                       WidgetConfigUpdate update,
                                                       QWidget* parent);

}  // namespace fennec::negone