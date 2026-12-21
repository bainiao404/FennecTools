// Self-contained content cards: Windows recent files, local photo frame and opt-in
// Open-Meteo weather. These do not depend on the host data bridge.
#pragma once

#include <QJsonObject>
#include <QString>

#include "widget_context.h"

class QWidget;

namespace fennec::negone {

[[nodiscard]] bool is_content_widget_type(const QString& type);
[[nodiscard]] QWidget* create_content_widget_content(const QString& type,
                                                     const QJsonObject& config,
                                                     const WidgetEnvironment& environment,
                                                     WidgetConfigUpdate update,
                                                     QWidget* parent);

}  // namespace fennec::negone