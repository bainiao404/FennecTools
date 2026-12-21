#include "widget_package_importer.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <QUuid>

#include <algorithm>
#include <utility>

#include "miniz.h"

namespace fennec::negone {
namespace {

constexpr qint64 kMaxPackageBytes = 64LL * 1024 * 1024;
constexpr qint64 kMaxFileBytes = 16LL * 1024 * 1024;
constexpr int kMaxFiles = 2000;
constexpr qint64 kMaxManifestBytes = 512LL * 1024;
constexpr qint64 kMaxZipBytes = 64LL * 1024 * 1024;

bool fail(QString* error, const QString& message) {
    if (error != nullptr) *error = message;
    return false;
}

bool allowed_extension(const QString& path) {
    static const QStringList extensions = {
        QStringLiteral(".json"), QStringLiteral(".js"),   QStringLiteral(".txt"),
        QStringLiteral(".md"),   QStringLiteral(".csv"),  QStringLiteral(".xml"),
        QStringLiteral(".yaml"), QStringLiteral(".yml"),  QStringLiteral(".png"),
        QStringLiteral(".jpg"),  QStringLiteral(".jpeg"), QStringLiteral(".webp"),
        QStringLiteral(".gif"),  QStringLiteral(".svg"),  QStringLiteral(".ico"),
        QStringLiteral(".bmp"),  QStringLiteral(".ttf"),  QStringLiteral(".otf"),
        QStringLiteral(".woff"), QStringLiteral(".woff2"), QStringLiteral(".dll")};
    for (const auto& extension : extensions) {
        if (path.endsWith(extension, Qt::CaseInsensitive)) return true;
    }
    const QString name = QFileInfo(path).fileName().toLower();
    return name == QStringLiteral("license") || name == QStringLiteral("licence") ||
           name == QStringLiteral("readme") || name == QStringLiteral("notice");
}

bool path_under(const QString& root, const QString& canonical) {
    const QString clean_root = QDir::fromNativeSeparators(root);
    if (canonical.compare(clean_root, Qt::CaseInsensitive) == 0) return true;
    QString prefix = clean_root;
    if (!prefix.endsWith(QLatin1Char('/'))) prefix += QLatin1Char('/');
    return canonical.startsWith(prefix, Qt::CaseInsensitive);
}

bool safe_relative(const QString& path, QString* cleaned = nullptr) {
    if (path.isEmpty() || path.size() > 300) return false;
    if (QDir::isAbsolutePath(path) || path.contains(QLatin1Char('\\')) ||
        path.contains(QLatin1Char(':'))) {
        return false;
    }
    const QStringList parts = path.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const auto& part : parts) {
        if (part.isEmpty() || part == QStringLiteral(".") ||
            part == QStringLiteral("..")) {
            return false;
        }
        for (const QChar ch : part) {
            if (ch.unicode() < 0x20) return false;
        }
    }
    if (cleaned != nullptr) *cleaned = parts.join(QLatin1Char('/'));
    return true;
}

bool folder_contents(const QString& source, bool allow_dll, QVector<QFileInfo>* files,
                     QString* error) {
    const QDir root(source);
    const QString canonical_root = root.canonicalPath();
    if (canonical_root.isEmpty()) {
        return fail(error, QStringLiteral("组件包目录不可用"));
    }
    QDirIterator iterator(source,
                          QDir::AllEntries | QDir::Hidden | QDir::System |
                              QDir::NoDotAndDotDot,
                          QDirIterator::Subdirectories);
    qint64 total = 0;
    while (iterator.hasNext()) {
        iterator.next();
        const QFileInfo info = iterator.fileInfo();
        if (info.isSymLink()) {
            return fail(error, QStringLiteral("组件包不能包含符号链接：") +
                                   info.fileName());
        }
        if (info.isDir()) continue;
        if (!info.isFile()) {
            return fail(error, QStringLiteral("组件包含不支持的文件类型：") +
                                   info.fileName());
        }
        const QString relative = root.relativeFilePath(info.filePath());
        QString cleaned;
        if (!safe_relative(QDir::fromNativeSeparators(relative), &cleaned) ||
            !allowed_extension(cleaned) ||
            (!allow_dll && cleaned.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive))) {
            return fail(error, QStringLiteral("组件包含不允许的文件：") + relative);
        }
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty() || !path_under(canonical_root, canonical)) {
            return fail(error, QStringLiteral("组件文件超出包目录：") + relative);
        }
        if (info.size() > kMaxFileBytes) {
            return fail(error, QStringLiteral("组件文件超过 16MB：") + relative);
        }
        total += info.size();
        if (total > kMaxPackageBytes) {
            return fail(error, QStringLiteral("组件包超过 64MB"));
        }
        files->push_back(info);
        if (files->size() > kMaxFiles) {
            return fail(error, QStringLiteral("组件文件数超过 2000"));
        }
    }
    return true;
}

bool read_manifest(const QString& path, WidgetPackageManifest* manifest,
                   QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(error, QStringLiteral("无法读取 widget.json"));
    }
    if (file.size() > kMaxManifestBytes) {
        return fail(error, QStringLiteral("widget.json 超过 512KB"));
    }
    return parse_widget_package_manifest(file.readAll(), manifest, error);
}

bool copy_folder(const QString& source, const QString& staging,
                 const QVector<QFileInfo>& files, QString* error) {
    const QDir source_root(source);
    if (!QDir().mkpath(staging)) {
        return fail(error, QStringLiteral("无法创建组件暂存目录"));
    }
    for (const auto& info : files) {
        const QString relative = source_root.relativeFilePath(info.filePath());
        const QString target = QDir(staging).filePath(relative);
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (!QFile::copy(info.filePath(), target)) {
            return fail(error, QStringLiteral("复制组件文件失败：") + relative);
        }
    }
    return true;
}

void cleanup_staging(const QString& staging) {
    if (!staging.isEmpty()) QDir(staging).removeRecursively();
}

bool install_staged(const QString& staging, const QString& widgets_dir,
                    const QString& id, QString* installed_dir,
                    WidgetPackageManifest* manifest, QString* error) {
    if (!QDir().mkpath(widgets_dir)) {
        return fail(error, QStringLiteral("无法创建组件目录"));
    }
    const QString target = QDir(widgets_dir).filePath(id);
    if (QFileInfo::exists(target)) {
        cleanup_staging(staging);
        return fail(error, QStringLiteral("同名组件包已存在：") + id);
    }
    WidgetPackageManifest parsed;
    QString manifest_error;
    if (!read_manifest(QDir(staging).filePath(QStringLiteral("widget.json")), &parsed,
                       &manifest_error)) {
        cleanup_staging(staging);
        return fail(error, manifest_error);
    }
    if (parsed.id != id) {
        cleanup_staging(staging);
        return fail(error, QStringLiteral("组件包 id 与安装目录不一致"));
    }
    if (parsed.kind == QStringLiteral("native")) {
        const QString provider = QFileInfo(
            QDir(staging).filePath(parsed.provider)).canonicalFilePath();
        if (provider.isEmpty() || !path_under(staging, provider)) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("native 组件包缺少声明的 provider.dll"));
        }
    }
    if (!QDir().rename(staging, target)) {
        cleanup_staging(staging);
        return fail(error, QStringLiteral("无法安装组件包到 ") + target);
    }
    if (installed_dir != nullptr) *installed_dir = target;
    if (manifest != nullptr) *manifest = std::move(parsed);
    if (error != nullptr) error->clear();
    return true;
}

struct ZipArchive {
    mz_zip_archive archive{};
    bool initialized = false;
    ~ZipArchive() {
        if (initialized) mz_zip_reader_end(&archive);
    }
};

bool zip_entry_name(const mz_zip_archive_file_stat& stat, QString* name,
                    bool* directory, QString* error) {
    const QString raw = QString::fromUtf8(stat.m_filename);
    if (!raw.isEmpty() && raw.contains(QChar(QChar::ReplacementCharacter))) {
        return fail(error, QStringLiteral("ZIP 文件名不是有效 UTF-8"));
    }
    *directory = stat.m_is_directory != 0 || raw.endsWith(QLatin1Char('/'));
    QString text = raw;
    if (text.endsWith(QLatin1Char('/'))) text.chop(1);
    QString cleaned;
    if (!safe_relative(text, &cleaned)) {
        return fail(error, QStringLiteral("ZIP 含不安全路径：") + raw);
    }
    *name = cleaned;
    return true;
}

}  // namespace

bool import_widget_package_folder(const QString& source_dir,
                                  const QString& widgets_dir, QString* installed_dir,
                                  WidgetPackageManifest* manifest, QString* error) {
    if (error != nullptr) error->clear();
    const QFileInfo source_info(source_dir);
    if (!source_info.isDir()) {
        return fail(error, QStringLiteral("选择的组件包目录不存在"));
    }
    const QString source_canonical = source_info.canonicalFilePath();
    if (source_canonical.isEmpty()) {
        return fail(error, QStringLiteral("组件包目录不可用"));
    }
    WidgetPackageManifest parsed;
    if (!read_manifest(QDir(source_canonical).filePath(QStringLiteral("widget.json")),
                       &parsed, error)) {
        return false;
    }
    if (QFileInfo::exists(QDir(widgets_dir).filePath(parsed.id))) {
        return fail(error, QStringLiteral("同名组件包已存在：") + parsed.id);
    }
    QVector<QFileInfo> files;
    if (!folder_contents(source_canonical, parsed.kind == QStringLiteral("native"),
                         &files, error)) {
        return false;
    }
    const QString staging =
        QDir(widgets_dir).filePath(QStringLiteral(".staging-") +
                                   QUuid::createUuid().toString(QUuid::Id128));
    if (!copy_folder(source_canonical, staging, files, error)) {
        cleanup_staging(staging);
        return false;
    }
    return install_staged(staging, widgets_dir, parsed.id, installed_dir, manifest,
                          error);
}

bool import_widget_package_zip(const QString& zip_path, const QString& widgets_dir,
                               QString* installed_dir, WidgetPackageManifest* manifest,
                               QString* error) {
    if (error != nullptr) error->clear();
    QFile zip(zip_path);
    if (!zip.open(QIODevice::ReadOnly)) {
        return fail(error, QStringLiteral("无法打开 ZIP 文件"));
    }
    if (zip.size() > kMaxZipBytes) {
        return fail(error, QStringLiteral("ZIP 文件超过 64MB"));
    }
    const QByteArray archive_bytes = zip.readAll();
    ZipArchive holder;
    if (!mz_zip_reader_init_mem(&holder.archive, archive_bytes.constData(),
                                archive_bytes.size(), 0)) {
        return fail(error, QStringLiteral("ZIP 损坏或格式不受支持"));
    }
    holder.initialized = true;

    struct Entry {
        mz_uint index = 0;
        QString name;
        bool directory = false;
        mz_uint64 size = 0;
    };
    QVector<Entry> entries;
    qint64 total = 0;
    const mz_uint count = mz_zip_reader_get_num_files(&holder.archive);
    if (count == 0) return fail(error, QStringLiteral("ZIP 为空"));
    if (count > static_cast<mz_uint>(kMaxFiles)) {
        return fail(error, QStringLiteral("ZIP 文件数超过 2000"));
    }
    mz_uint manifest_index = 0;
    QString manifest_name;
    int manifest_matches = 0;
    bool has_dll = false;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&holder.archive, i, &stat)) {
            return fail(error, QStringLiteral("无法读取 ZIP 条目"));
        }
        if (!stat.m_is_supported) {
            return fail(error, QStringLiteral("ZIP 含加密或不受支持的条目"));
        }
        const mz_uint32 unix_mode = (stat.m_external_attr >> 16) & 0xF000;
        if (unix_mode == 0xA000) {
            return fail(error, QStringLiteral("ZIP 含符号链接"));
        }
        QString name;
        bool directory = false;
        if (!zip_entry_name(stat, &name, &directory, error)) return false;
        if (directory) continue;

        if (stat.m_uncomp_size > static_cast<mz_uint64>(kMaxFileBytes)) {
            return fail(error, QStringLiteral("ZIP 内文件超过 16MB：") + name);
        }
        if (stat.m_uncomp_size >= 65536 && stat.m_comp_size == 0) {
            return fail(error, QStringLiteral("ZIP 条目压缩数据无效：") + name);
        }
        if (stat.m_comp_size > 0 && stat.m_uncomp_size >= 65536 &&
            static_cast<double>(stat.m_uncomp_size) /
                    static_cast<double>(stat.m_comp_size) >
                100.0) {
            return fail(error, QStringLiteral("ZIP 条目压缩比异常：") + name);
        }
        total += static_cast<qint64>(stat.m_uncomp_size);
        if (total > kMaxPackageBytes) {
            return fail(error, QStringLiteral("ZIP 解压后超过 64MB"));
        }
        if (!allowed_extension(name)) {
            return fail(error, QStringLiteral("ZIP 含不允许的文件：") + name);
        }
        if (name.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)) has_dll = true;
        if (name.endsWith(QStringLiteral("widget.json"))) {
            ++manifest_matches;
            manifest_index = i;
            manifest_name = name;
        }
        entries.push_back(Entry{i, name, false, stat.m_uncomp_size});
        if (entries.size() > kMaxFiles) {
            return fail(error, QStringLiteral("ZIP 文件数超过 2000"));
        }
    }
    if (manifest_matches != 1) {
        return fail(error, QStringLiteral("ZIP 必须包含唯一的 widget.json"));
    }
    const QString suffix = QStringLiteral("widget.json");
    const QString prefix = manifest_name.left(manifest_name.size() - suffix.size());
    if (!prefix.isEmpty() && !prefix.endsWith(QLatin1Char('/'))) {
        return fail(error, QStringLiteral("widget.json 路径无效"));
    }

    QByteArray manifest_bytes;
    mz_zip_archive_file_stat manifest_stat{};
    if (!mz_zip_reader_file_stat(&holder.archive, manifest_index, &manifest_stat) ||
        manifest_stat.m_uncomp_size > static_cast<mz_uint64>(kMaxManifestBytes)) {
        return fail(error, QStringLiteral("widget.json 超过 512KB"));
    }
    manifest_bytes.resize(static_cast<int>(manifest_stat.m_uncomp_size));
    if (!mz_zip_reader_extract_to_mem(&holder.archive, manifest_index,
                                      manifest_bytes.data(), manifest_bytes.size(), 0)) {
        return fail(error, QStringLiteral("无法解压 widget.json"));
    }
    WidgetPackageManifest parsed;
    if (!parse_widget_package_manifest(manifest_bytes, &parsed, error)) return false;
    if (parsed.kind != QStringLiteral("native") && has_dll) {
        return fail(error, QStringLiteral("声明式组件包不能包含 DLL"));
    }

    QStringList script_files;
    for (const auto& widget : parsed.widgets) {
        if (!widget.script.isEmpty()) script_files.push_back(widget.script);
    }
    QSet<QString> lower_names;
    const QString staging =
        QDir(widgets_dir).filePath(QStringLiteral(".staging-") +
                                   QUuid::createUuid().toString(QUuid::Id128));
    if (!QDir().mkpath(staging)) {
        return fail(error, QStringLiteral("无法创建组件暂存目录"));
    }
    for (const auto& entry : entries) {
        if (!entry.name.startsWith(prefix)) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("ZIP 含包目录之外的文件：") + entry.name);
        }
        const QString relative = entry.name.mid(prefix.size());
        QString cleaned;
        if (!safe_relative(relative, &cleaned)) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("ZIP 路径无效：") + entry.name);
        }
        const QString lower = cleaned.toLower();
        if (lower_names.contains(lower)) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("ZIP 含大小写重复路径：") + cleaned);
        }
        lower_names.insert(lower);

        QByteArray data;
        data.resize(static_cast<int>(entry.size));
        if (!mz_zip_reader_extract_to_mem(&holder.archive, entry.index, data.data(),
                                          data.size(), 0)) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("解压失败：") + cleaned);
        }
        const QString target = QDir(staging).filePath(cleaned);
        QDir().mkpath(QFileInfo(target).absolutePath());
        QSaveFile file(target);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() ||
            !file.commit()) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("写入组件文件失败：") + cleaned);
        }
    }
    for (const auto& script : script_files) {
        if (!lower_names.contains(script.toLower())) {
            cleanup_staging(staging);
            return fail(error, QStringLiteral("ZIP 缺少脚本：") + script);
        }
    }
    return install_staged(staging, widgets_dir, parsed.id, installed_dir, manifest,
                          error);
}

}  // namespace fennec::negone