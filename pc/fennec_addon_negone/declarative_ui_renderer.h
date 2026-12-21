// Renders the JSON UI tree returned by declarative widget JS. Only a fixed set
// of elements and theme tokens is accepted; arbitrary QSS is not.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <functional>

class QWidget;

namespace fennec::negone {

struct DeclarativeUiContext {
    bool dark = false;
    QString accent_color = QStringLiteral("#3482FF");
    QString package_dir;
    QStringList allowed_actions;
    std::function<void(const QString&, const QJsonObject&)> on_action;
};

// Builds a widget for `tree`. Returns nullptr and fills `error` when the tree
// is malformed or exceeds the node/depth budget.
[[nodiscard]] QWidget* build_declarative_ui(const QJsonObject& tree,
                                            const DeclarativeUiContext& context,
                                            QWidget* parent = nullptr,
                                            QString* error = nullptr);

}  // namespace fennec::negone