// Registers the built-in widget families into the runtime registry.
#pragma once

#include <QString>

namespace st::negone {

class WidgetRegistry;

bool register_builtin_widgets(WidgetRegistry& registry, QString* error = nullptr);

}  // namespace st::negone