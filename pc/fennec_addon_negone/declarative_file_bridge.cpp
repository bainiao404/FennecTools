#include "declarative_file_bridge.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>

namespace fennec::negone {
namespace {

constexpr qint64 kFileLimit = 4 * 1024 * 1024;

bool path_under(const QString& root, const QString& canonical) {
    const QString clean_root = QDir::fromNativeSeparators(root);
    if (canonical.compare(clean_root, Qt::CaseInsensitive) == 0) return true;
    QString prefix = clean_root;
    if (!prefix.endsWith(QLatin1Char('/'))) prefix += QLatin1Char('/');
    return canonical.startsWith(prefix, Qt::CaseInsensitive);
}

QString clean_relative(const QString& path) {
    if (path.isEmpty() || QDir::isAbsolutePath(path)) return {};
    const QString normalized = QDir::fromNativeSeparators(path);
    if (normalized.startsWith(QLatin1Char('/'))) return {};
    const QString clean = QDir::cleanPath(normalized);
    if (clean == QStringLiteral("..") || clean.startsWith(QStringLiteral("../")) ||
        clean.startsWith(QLatin1Char('/'))) {
        return {};
    }
    return clean;
}

bool text_extension(const QString& path) {
    static const QStringList extensions = {
        QStringLiteral(".txt"),  QStringLiteral(".json"), QStringLiteral(".js"),
        QStringLiteral(".md"),   QStringLiteral(".csv"),  QStringLiteral(".xml"),
        QStringLiteral(".yaml"), QStringLiteral(".yml"),  QStringLiteral(".log"),
        QStringLiteral(".html"), QStringLiteral(".css"),  QStringLiteral(".ini"),
        QStringLiteral(".cfg"),  QStringLiteral(".toml")};
    for (const auto& extension : extensions) {
        if (path.endsWith(extension, Qt::CaseInsensitive)) return true;
    }
    return false;
}

}  // namespace

DeclarativeFileBridge::DeclarativeFileBridge(QString package_dir, QString data_dir,
                                             bool allow_read, bool allow_write,
                                             QStringList extra_roots, QObject* parent)
    : QObject(parent),
      package_root_(QDir(package_dir).canonicalPath()),
      data_root_(QDir(data_dir).canonicalPath()),
      allow_read_(allow_read),
      allow_write_(allow_write) {
    if (data_root_.isEmpty() && !data_dir.isEmpty()) {
        QDir().mkpath(data_dir);
        data_root_ = QDir(data_dir).canonicalPath();
    }
    for (const auto& root : extra_roots) {
        const QString canonical = QDir(root).canonicalPath();
        if (!canonical.isEmpty()) extra_roots_.push_back(canonical);
    }
}

bool DeclarativeFileBridge::valid_text_path(const QString& path) const {
    return text_extension(path);
}

bool DeclarativeFileBridge::resolve_absolute(const QString& path, bool write,
                                             QString* target) const {
    const QString normalized = QDir::fromNativeSeparators(path);
    if (normalized.isEmpty() || !valid_text_path(normalized)) {
        last_error_ = QStringLiteral("文件路径不合法：") + path;
        return false;
    }
    const QFileInfo info(normalized);
    QString final_path;
    if (info.exists()) {
        final_path = info.canonicalFilePath();
    } else if (write) {
        const QString parent = QFileInfo(info.absolutePath()).canonicalFilePath();
        if (parent.isEmpty()) {
            last_error_ = QStringLiteral("目标目录不存在");
            return false;
        }
        final_path = parent + QLatin1Char('/') + info.fileName();
    }
    if (final_path.isEmpty()) {
        last_error_ = QStringLiteral("文件不存在");
        return false;
    }
    for (const auto& root : extra_roots_) {
        if (path_under(root, final_path)) {
            if (target != nullptr) *target = final_path;
            return true;
        }
    }
    last_error_ = QStringLiteral("文件超出用户授权的目录");
    return false;
}

bool DeclarativeFileBridge::resolve_read(const QString& path, QString* target) const {
    if (!allow_read_) {
        last_error_ = QStringLiteral("组件没有 files.read 权限");
        return false;
    }
    if (QDir::isAbsolutePath(path)) {
        return resolve_absolute(path, false, target);
    }
    QString relative = QDir::fromNativeSeparators(path);
    QString root = package_root_;
    if (relative.startsWith(QStringLiteral("data:"))) {
        root = data_root_;
        relative = relative.mid(QStringLiteral("data:").size());
    } else if (relative.startsWith(QStringLiteral("asset:"))) {
        relative = relative.mid(QStringLiteral("asset:").size());
    }
    const QString clean = clean_relative(relative);
    if (clean.isEmpty() || !valid_text_path(clean) || root.isEmpty()) {
        last_error_ = QStringLiteral("文件路径不合法：") + path;
        return false;
    }
    const QString canonical =
        QFileInfo(QDir(root).filePath(clean)).canonicalFilePath();
    if (canonical.isEmpty() || !path_under(root, canonical)) {
        last_error_ = QStringLiteral("文件不存在或超出组件目录");
        return false;
    }
    if (target != nullptr) *target = canonical;
    return true;
}

bool DeclarativeFileBridge::resolve_write(const QString& path, QString* target) const {
    if (!allow_write_) {
        last_error_ = QStringLiteral("组件没有 files.write 权限");
        return false;
    }
    if (QDir::isAbsolutePath(path)) {
        return resolve_absolute(path, true, target);
    }
    if (data_root_.isEmpty()) {
        last_error_ = QStringLiteral("组件数据目录不可用");
        return false;
    }
    QString relative = QDir::fromNativeSeparators(path);
    if (relative.startsWith(QStringLiteral("asset:"))) {
        last_error_ = QStringLiteral("组件包资源是只读的");
        return false;
    }
    if (relative.startsWith(QStringLiteral("data:"))) {
        relative = relative.mid(QStringLiteral("data:").size());
    }
    const QString clean = clean_relative(relative);
    if (clean.isEmpty() || !valid_text_path(clean)) {
        last_error_ = QStringLiteral("写入路径不合法：") + path;
        return false;
    }
    const QFileInfo info(QDir(data_root_).filePath(clean));
    const QString parent_relative = QDir::fromNativeSeparators(info.path())
                                        .mid(QDir::fromNativeSeparators(data_root_).size());
    QString parent_relative_clean = parent_relative;
    while (parent_relative_clean.startsWith(QLatin1Char('/'))) {
        parent_relative_clean.remove(0, 1);
    }
    if (!parent_relative_clean.isEmpty()) {
        QDir(data_root_).mkpath(parent_relative_clean);
    }
    const QString parent_canonical = QFileInfo(info.path()).canonicalFilePath();
    if (parent_canonical.isEmpty() || !path_under(data_root_, parent_canonical)) {
        last_error_ = QStringLiteral("写入目录超出组件数据目录");
        return false;
    }
    QString final_path = parent_canonical + QLatin1Char('/') + info.fileName();
    if (info.exists()) {
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty() || !path_under(data_root_, canonical)) {
            last_error_ = QStringLiteral("目标文件超出组件数据目录");
            return false;
        }
        final_path = canonical;
    }
    if (target != nullptr) *target = final_path;
    return true;
}

QString DeclarativeFileBridge::readText(const QString& path) const {
    last_error_.clear();
    QString target;
    if (!resolve_read(path, &target)) return {};
    QFile file(target);
    if (!file.open(QIODevice::ReadOnly)) {
        last_error_ = QStringLiteral("无法读取文件");
        return {};
    }
    if (file.size() > kFileLimit) {
        last_error_ = QStringLiteral("文件超过 4MB 上限");
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

bool DeclarativeFileBridge::writeText(const QString& path, const QString& text) {
    last_error_.clear();
    QString target;
    if (!resolve_write(path, &target)) return false;
    const QByteArray bytes = text.toUtf8();
    if (bytes.size() > kFileLimit) {
        last_error_ = QStringLiteral("写入内容超过 4MB 上限");
        return false;
    }
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly)) {
        last_error_ = QStringLiteral("无法写入文件");
        return false;
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        last_error_ = QStringLiteral("写入文件失败");
        return false;
    }
    return true;
}

}  // namespace fennec::negone