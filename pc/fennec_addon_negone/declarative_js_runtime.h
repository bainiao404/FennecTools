// Sandboxed JS renderer for declarative widgets. QuickJS-ng runs on the GUI
// thread; a short-lived watchdog thread sets an interrupt flag checked by the
// engine. The engine has a hard heap limit and only receives JSON snapshots plus
// an optional controlled file bridge.
#pragma once

#include <QJsonObject>
#include <QString>

#include <memory>
#include <utility>

namespace fennec::negone {

class DeclarativeFileBridge;

class DeclarativeJsRuntime {
public:
    struct Result {
        bool ok = false;
        bool timed_out = false;
        QJsonObject tree;
        QString error;
    };

    DeclarativeJsRuntime();
    ~DeclarativeJsRuntime();
    DeclarativeJsRuntime(const DeclarativeJsRuntime&) = delete;
    DeclarativeJsRuntime& operator=(const DeclarativeJsRuntime&) = delete;

    [[nodiscard]] Result render(const QString& script, const QJsonObject& context,
                                int timeout_ms = 150,
                                DeclarativeFileBridge* files = nullptr);

    [[nodiscard]] const QString& last_script_path() const { return script_path_; }
    void set_script_path(QString path) { script_path_ = std::move(path); }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    QString script_path_ = QStringLiteral("widget.js");
};

}  // namespace fennec::negone