// Restricted file access exposed to declarative JS as ctx.files. Reads may target
// the package directory (read-only assets) or the widget data directory; writes
// only target the widget data directory. Absolute paths and traversal are rejected.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

namespace fennec::negone {

class DeclarativeFileBridge final : public QObject {
    Q_OBJECT
public:
    DeclarativeFileBridge(QString package_dir, QString data_dir, bool allow_read,
                          bool allow_write, QStringList extra_roots = {},
                          QObject* parent = nullptr);

    Q_INVOKABLE QString readText(const QString& path) const;
    Q_INVOKABLE bool writeText(const QString& path, const QString& text);
    Q_INVOKABLE QString lastError() const { return last_error_; }

private:
    [[nodiscard]] bool resolve_read(const QString& path, QString* target) const;
    [[nodiscard]] bool resolve_write(const QString& path, QString* target) const;
    [[nodiscard]] bool resolve_absolute(const QString& path, bool write,
                                        QString* target) const;
    [[nodiscard]] bool valid_text_path(const QString& path) const;

    QString package_root_;
    QString data_root_;
    QStringList extra_roots_;
    bool allow_read_ = false;
    bool allow_write_ = false;
    mutable QString last_error_;
};

}  // namespace fennec::negone