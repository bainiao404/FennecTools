// Registers the built-in widget families into the runtime registry.
#pragma once

#include <QString>

namespace fennec::negone {

class WidgetRegistry;

bool register_builtin_widgets(WidgetRegistry& registry, QString* error = nullptr);

}  // namespace fennec::negone