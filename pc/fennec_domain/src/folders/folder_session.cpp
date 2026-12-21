#include "fennec/domain/folders/folder_session.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

using namespace std::chrono_literals;

const QStringList& image_extensions() {
    static const QStringList kExt = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("webp")};
    return kExt;
}

const QStringList& video_extensions() {
    static const QStringList kExt = {QStringLiteral("mp4"), QStringLiteral("mkv"),
                                     QStringLiteral("mov"), QStringLiteral("avi"),
                                     QStringLiteral("wmv"), QStringLiteral("webm")};
    return kExt;
}

const QStringList& text_extensions() {
    static const QStringList kExt = {
        QStringLiteral("txt"),  QStringLiteral("md"),   QStringLiteral("log"),
        QStringLiteral("json"), QStringLiteral("xml"),  QStringLiteral("csv"),
        QStringLiteral("ini"),  QStringLiteral("yaml"), QStringLiteral("yml"),
        QStringLiteral("cpp"),  QStringLiteral("h"),    QStringLiteral("hpp"),
        QStringLiteral("c"),    QStringLiteral("cs"),   QStringLiteral("kt"),
        QStringLiteral("py"),   QStringLiteral("js"),   QStringLiteral("ts"),
        QStringLiteral("html"), QStringLiteral("css"),  QStringLiteral("sh"),
        QStringLiteral("bat"),  QStringLiteral("conf"), QStringLiteral("toml"),
        QStringLiteral("sql"),  QStringLiteral("java"), QStringLiteral("rs"),
        QStringLiteral("go")};
    return kExt;
}

const QStringList& executable_extensions() {
    static const QStringList kExt = {
        QStringLiteral("exe"), QStringLiteral("bat"), QStringLiteral("cmd"),
        QStringLiteral("com"), QStringLiteral("msi"), QStringLiteral("ps1"),
        QStringLiteral("vbs"), QStringLiteral("js"),  QStringLiteral("scr"),
        QStringLiteral("lnk"), QStringLiteral("jar"), QStringLiteral("py"),
        QStringLiteral("sh"),  QStringLiteral("reg"), QStringLiteral("dll"),
        QStringLiteral("cpl"), QStringLiteral("hta"), QStringLiteral("wsf")};
    return kExt;
}

QString truncate_utf8(const QString& text, int max_bytes) {
    const QByteArray utf8 = text.toUtf8();
    if (utf8.size() <= max_bytes) return text;
    int length = max_bytes;
    while (length > 0 && (static_cast<unsigned char>(utf8[length]) & 0xC0) == 0x80) {
        --length;
    }
    return QString::fromUtf8(utf8.constData(), length);
}

QString thumb_id_for(const QFileInfo& info) {
    const QString raw = QStringLiteral("%1|%2|%3")
                            .arg(QDir::toNativeSeparators(info.absoluteFilePath()))
                            .arg(info.size())
                            .arg(static_cast<qulonglong>(info.lastModified().toSecsSinceEpoch()));
    const QByteArray hash =
        QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Md5);
    return QString::fromLatin1(hash.left(16).toHex());
}

std::uint32_t mtime_seconds(const QFileInfo& info) {
    const qint64 secs = info.lastModified().toSecsSinceEpoch();
    if (secs <= 0) return 0;
    return static_cast<std::uint32_t>(std::min<qint64>(secs, 0xFFFFFFFF));
}

bool valid_root_id(const QString& id) {
    return id.size() == 32 &&
           std::all_of(id.begin(), id.end(), [](QChar c) {
               return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
                      (c >= QLatin1Char('a') && c <= QLatin1Char('f'));
           });
}

std::uint16_t visible_child_count(const QString& path) {
    QDir dir(path);
    if (!dir.exists()) return 0;
    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
    std::uint32_t count = 0;
    for (const auto& info : entries) {
        if (info.isHidden() || info.isSymLink()) continue;
        ++count;
        if (count >= 65535) break;
    }
    return static_cast<std::uint16_t>(count);
}

}  // namespace

FolderSession::FolderSession(CoreExecutor& core, SendControl send_control,
                             SendData send_data, FolderHost host, Download download)
    : core_(core),
      send_control_(std::move(send_control)),
      send_data_(std::move(send_data)),
      host_(std::move(host)),
      download_(std::move(download)),
      alive_(std::make_shared<std::atomic<bool>>(true)) {}

FolderSession::~FolderSession() {
    alive_->store(false);
    active_ = false;
}

void FolderSession::setSessionActive(bool active) {
    active_ = active;
    if (active) {
        roots_dirty_ = true;
        refreshRootsCache();
        sendSync();
    } else {
        thumbs_.clear();
        thumb_cache_.clear();
        last_sync_count_ = 0xFFFF;
    }
}

void FolderSession::notifyRootsChanged() {
    roots_dirty_ = true;
    refreshRootsCache();
    if (active_) sendSync();
}

void FolderSession::refreshRootsCache() {
    roots_.clear();
    if (!host_.roots) return;
    for (const auto& root : host_.roots()) {
        FolderRoot clean;
        clean.id = root.id.trimmed().toLower();
        clean.path = QDir::cleanPath(root.path.trimmed());
        clean.name = root.name.trimmed();
        if (!valid_root_id(clean.id) || clean.path.isEmpty() ||
            !QDir::isAbsolutePath(clean.path) ||
            clean.path.toUtf8().size() > static_cast<int>(fennec::protocol::folder::RootPathMaxBytes)) {
            continue;
        }
        if (clean.name.isEmpty()) clean.name = QFileInfo(clean.path).fileName();
        if (clean.name.isEmpty()) clean.name = QStringLiteral("文件夹");
        clean.name = truncate_utf8(clean.name, static_cast<int>(
                                                   fennec::protocol::folder::RootNameMaxBytes));
        clean.writable = root.writable;
        clean.syncReady = clean.writable && QFileInfo(clean.path).isDir() &&
                          QFileInfo(clean.path).isWritable();
        bool duplicate = false;
        for (const auto& existing : roots_) {
            if (existing.id == clean.id) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        roots_.push_back(std::move(clean));
        if (roots_.size() >= fennec::protocol::folder::MaxRoots) break;
    }
}

void FolderSession::sendSync() {
    if (!active_) return;
    fennec::protocol::FolderSync sync;
    for (const auto& root : roots_) {
        fennec::protocol::FolderRootInfo info;
        info.id = root.id.toStdString();
        const QFileInfo root_info(root.path);
        info.available = root_info.isDir() && root_info.isReadable();
        info.name = root.name.toStdString();
        info.path = root.path.toStdString();
        info.item_count = info.available ? visible_child_count(root.path) : 0;
        info.writable = root.writable;
        info.sync_ready = root.writable && info.available && root_info.isWritable();
        sync.roots.push_back(std::move(info));
    }
    send_control_(sync);
    qInfo() << "[folder] FOLDER_SYNC roots=" << sync.roots.size();
    last_sync_count_ = static_cast<std::uint16_t>(sync.roots.size());
}

void FolderSession::handleFrame(const fennec::protocol::Message& message) {
    if (!active_) return;
    if (const auto* request = std::get_if<fennec::protocol::FolderListRequest>(&message)) {
        handleListRequest(*request);
    } else if (const auto* action = std::get_if<fennec::protocol::FolderAction>(&message)) {
        handleAction(*action);
    } else if (const auto* thumb = std::get_if<fennec::protocol::FolderThumbRequest>(&message)) {
        handleThumbRequest(*thumb);
    } else if (const auto* preview = std::get_if<fennec::protocol::FolderPreviewRequest>(&message)) {
        handlePreviewRequest(*preview);
    }
}

const FolderRoot* FolderSession::findRoot(const QString& root_id) const {
    const QString id = root_id.trimmed().toLower();
    for (const auto& root : roots_) {
        if (root.id == id) return &root;
    }
    return nullptr;
}

FolderSession::ResolveResult FolderSession::resolve(const QString& root_id,
                                                    const QString& relative,
                                                    QString* out,
                                                    QString* root_path) const {
    const FolderRoot* root = findRoot(root_id);
    if (root == nullptr) return ResolveResult::NotFound;
    if (root_path != nullptr) *root_path = root->path;
    QString rel = relative;
    rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (rel.startsWith(QLatin1Char('/'))) return ResolveResult::Denied;
    if (rel.size() > static_cast<int>(fennec::protocol::folder::MaxRelPathBytes)) {
        return ResolveResult::Denied;
    }
    QStringList segments;
    if (!rel.isEmpty()) segments = rel.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    if (segments.size() > static_cast<int>(fennec::protocol::folder::MaxPathDepth)) {
        return ResolveResult::TooDeep;
    }
    for (const auto& segment : segments) {
        if (segment.isEmpty() || segment == QStringLiteral(".") ||
            segment == QStringLiteral("..")) {
            return ResolveResult::Denied;
        }
        if (segment.contains(QLatin1Char(':')) ||
            segment.contains(QLatin1Char('\\'))) {
            return ResolveResult::Denied;
        }
        if (segment.endsWith(QLatin1Char('.')) || segment.endsWith(QLatin1Char(' ')) ||
            segment.startsWith(QLatin1Char(' '))) {
            return ResolveResult::Denied;
        }
        if (segment.toUtf8().size() >
            static_cast<int>(fennec::protocol::folder::EntryNameMaxBytes)) {
            return ResolveResult::Denied;
        }
    }

    QString candidate = root->path;
    if (!segments.isEmpty()) candidate = QDir(root->path).filePath(rel);
    const QFileInfo root_info(root->path);
    if (!root_info.isDir()) return ResolveResult::NotFound;
    if (root_info.isSymLink()) return ResolveResult::Denied;

    // Walk segments to reject reparse points before canonicalization hides them.
    QString walked = root->path;
    for (const auto& segment : segments) {
        walked = QDir(walked).filePath(segment);
        const QFileInfo info(walked);
        if (info.isSymLink()) return ResolveResult::Denied;
    }

    const QFileInfo info(candidate);
    if (!info.exists()) return ResolveResult::NotFound;
    const QString canonical_root = root_info.canonicalFilePath();
    const QString canonical = info.canonicalFilePath();
    if (canonical_root.isEmpty() || canonical.isEmpty()) return ResolveResult::NotFound;
    const QString normalized_root = QDir::fromNativeSeparators(canonical_root);
    const QString normalized_candidate = QDir::fromNativeSeparators(canonical);
    const QString prefix = normalized_root + QLatin1Char('/');
    if (normalized_candidate.compare(normalized_root, Qt::CaseInsensitive) != 0 &&
        !normalized_candidate.startsWith(prefix, Qt::CaseInsensitive)) {
        return ResolveResult::Denied;
    }
    if (out != nullptr) *out = canonical;
    return ResolveResult::Ok;
}

void FolderSession::handleListRequest(const fennec::protocol::FolderListRequest& request) {
    QString path;
    QString root_path;
    const auto resolved = resolve(QString::fromStdString(request.root_id),
                                  QString::fromStdString(request.relative_path),
                                  &path, &root_path);
    qInfo().noquote() << "[folder] LIST root=" << QString::fromStdString(request.root_id)
                      << "path=" << QString::fromStdString(request.relative_path)
                      << "resolved=" << static_cast<int>(resolved);
    if (resolved != ResolveResult::Ok) {
        const std::uint8_t result =
            resolved == ResolveResult::TooDeep
                ? fennec::protocol::folder::list_result::TooDeep
                : (resolved == ResolveResult::Denied
                       ? fennec::protocol::folder::list_result::Denied
                       : fennec::protocol::folder::list_result::NotFound);
        sendListResult(request, result);
        return;
    }
    QFileInfo dir_info(path);
    if (!dir_info.isDir() || !dir_info.isReadable()) {
        sendListResult(request, fennec::protocol::folder::list_result::Denied);
        return;
    }

    QDir dir(path);
    const auto infos = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
    std::vector<ListEntry> entries;
    constexpr std::size_t kMaxEntries = fennec::protocol::folder::MaxEntries;
    for (const auto& info : infos) {
        if (info.isHidden() || info.isSymLink()) continue;
        ListEntry entry;
        entry.name = truncate_utf8(info.fileName(),
                                   static_cast<int>(fennec::protocol::folder::EntryNameMaxBytes));
        entry.directory = info.isDir();
        entry.size = entry.directory ? 0 : static_cast<std::uint64_t>(info.size());
        entry.mtime = mtime_seconds(info);
        if (!entry.directory) {
            const QString suffix = info.suffix().toLower();
            const bool thumb = image_extensions().contains(suffix) ||
                               video_extensions().contains(suffix);
            if (thumb) {
                entry.thumb_id = thumb_id_for(info);
                thumbs_[entry.thumb_id.toStdString()] =
                    FolderThumbInfo{info.absoluteFilePath(), info.size(), entry.mtime};
            }
        }
        entries.push_back(std::move(entry));
        if (entries.size() >= kMaxEntries) break;
    }
    const bool truncated =
        static_cast<std::size_t>(infos.size()) > entries.size();
    std::sort(entries.begin(), entries.end(), [](const ListEntry& a, const ListEntry& b) {
        if (a.directory != b.directory) return a.directory;
        const int cmp = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        return cmp == 0 ? a.name < b.name : cmp < 0;
    });

    const std::uint16_t total = static_cast<std::uint16_t>(
        std::min<std::size_t>(entries.size(), fennec::protocol::folder::MaxEntries));
    std::uint16_t start = request.start_index;
    if (start > total) start = total;

    fennec::protocol::FolderList list;
    list.req_id = request.req_id;
    list.root_id = request.root_id;
    list.start_index = start;
    list.total = total;
    list.result = fennec::protocol::folder::list_result::Ok;
    list.flags = truncated ? fennec::protocol::folder::ListFlagTruncated : 0;
    constexpr std::size_t kHeaderBytes = 26;
    std::size_t used = kHeaderBytes;
    for (std::size_t i = start;
         i < entries.size() &&
         list.entries.size() < fennec::protocol::folder::MaxEntriesPerFrame;
         ++i) {
        const auto& entry = entries[i];
        const QFileInfo info(QDir(path).filePath(entry.name));
        const QString suffix = info.suffix().toLower();
        std::uint8_t flags = entry.directory ? fennec::protocol::folder::EntryFlagDir : 0;
        if (!entry.directory) {
            if (!entry.thumb_id.isEmpty()) flags |= fennec::protocol::folder::EntryFlagThumb;
            if (image_extensions().contains(suffix)) {
                flags |= fennec::protocol::folder::EntryFlagPreviewImage;
            }
            if (text_extensions().contains(suffix)) {
                flags |= fennec::protocol::folder::EntryFlagPreviewText;
            }
        }
        const QByteArray name_utf8 = entry.name.toUtf8();
        const std::size_t entry_bytes = 1 + name_utf8.size() + 1 + 8 + 4 + 16;
        if (used + entry_bytes > fennec::protocol::kMaxPayloadSize) break;
        used += entry_bytes;
        fennec::protocol::FolderEntryInfo info_out;
        info_out.name = name_utf8.toStdString();
        info_out.flags = flags;
        info_out.size = entry.size;
        info_out.mtime = entry.mtime;
        info_out.thumb_id = entry.thumb_id.isEmpty()
                                ? std::string(32, '0')
                                : entry.thumb_id.toStdString();
        list.entries.push_back(std::move(info_out));
    }
    send_control_(list);
    qInfo() << "[folder] LIST response entries=" << list.entries.size()
            << "total=" << list.total << "used=" << used;
    last_sync_count_ = total;
}

void FolderSession::sendListResult(const fennec::protocol::FolderListRequest& request,
                                   std::uint8_t result) {
    fennec::protocol::FolderList list;
    list.req_id = request.req_id;
    list.root_id = request.root_id;
    list.start_index = request.start_index;
    list.total = 0;
    list.result = result;
    list.flags = 0;
    send_control_(list);
}

void FolderSession::handleAction(const fennec::protocol::FolderAction& action) {
    if (!fennec::protocol::folder::action::is_valid_request(action.action)) {
        sendActionResult(action.req_id, action.action,
                         fennec::protocol::folder::result::Failed);
        return;
    }
    QString path;
    const auto resolved =
        resolve(QString::fromStdString(action.root_id),
                QString::fromStdString(action.relative_path), &path);
    if (resolved != ResolveResult::Ok) {
        const std::uint8_t result = resolved == ResolveResult::NotFound
                                        ? fennec::protocol::folder::result::NotFound
                                        : (resolved == ResolveResult::Denied
                                               ? fennec::protocol::folder::result::Denied
                                               : fennec::protocol::folder::result::Failed);
        sendActionResult(action.req_id, action.action, result);
        return;
    }
    const QFileInfo info(path);
    std::uint8_t result = fennec::protocol::folder::result::Ok;
    switch (action.action) {
        case fennec::protocol::folder::action::Open: {
            if (!info.isDir() && !host_.allow_executable()) {
                const QString suffix = info.suffix().toLower();
                if (executable_extensions().contains(suffix)) {
                    result = fennec::protocol::folder::result::Denied;
                    break;
                }
            }
            try {
                if (host_.open_path) host_.open_path(QDir::toNativeSeparators(path), false);
            } catch (...) {
                result = fennec::protocol::folder::result::Failed;
            }
            break;
        }
        case fennec::protocol::folder::action::Reveal: {
            try {
                if (host_.open_path) {
                    host_.open_path(QDir::toNativeSeparators(path), !info.isDir());
                }
            } catch (...) {
                result = fennec::protocol::folder::result::Failed;
            }
            break;
        }
        case fennec::protocol::folder::action::OpenFolder: {
            const QString target = info.isDir() ? path : info.absolutePath();
            try {
                if (host_.open_path) host_.open_path(QDir::toNativeSeparators(target), false);
            } catch (...) {
                result = fennec::protocol::folder::result::Failed;
            }
            break;
        }
        case fennec::protocol::folder::action::Download: {
            if (info.isDir()) {
                result = fennec::protocol::folder::result::Unsupported;
                break;
            }
            if (!download_ || !download_(path)) {
                result = fennec::protocol::folder::result::Busy;
            }
            break;
        }
        default:
            result = fennec::protocol::folder::result::Failed;
            break;
    }
    qInfo().noquote() << "[folder] action=" << action.action
                      << QDir::toNativeSeparators(path) << "result=" << result;
    sendActionResult(action.req_id, action.action, result);
}

void FolderSession::sendActionResult(std::uint16_t req_id, std::uint8_t action,
                                     std::uint8_t result) {
    fennec::protocol::FolderResult response;
    response.req_id = req_id;
    response.action = action;
    response.result = result;
    send_control_(response);
}

void FolderSession::handleThumbRequest(const fennec::protocol::FolderThumbRequest& request) {
    const auto it = thumbs_.find(request.thumb_id);
    if (it == thumbs_.end()) {
        qInfo() << "[folder] thumb request unknown id";
        return;
    }
    const auto cached = thumb_cache_.find(request.thumb_id);
    if (cached != thumb_cache_.end()) {
        sendThumbFrames(QString::fromStdString(request.thumb_id), cached->second);
        return;
    }
    QByteArray png;
    if (host_.thumbnail_png) {
        png = host_.thumbnail_png(it->second.path, 128);
        if (png.size() > static_cast<int>(fennec::protocol::folder::ThumbMaxBytes)) {
            png.clear();
        }
    }
    thumb_cache_[request.thumb_id] = png;
    if (png.isEmpty()) {
        qInfo() << "[folder] thumbnail unavailable";
        return;
    }
    sendThumbFrames(QString::fromStdString(request.thumb_id), png);
}

void FolderSession::sendThumbFrames(const QString& thumb_id, const QByteArray& png) {
    if (png.isEmpty() || !active_) return;
    auto job = std::make_shared<FolderChunkJob>();
    job->type = FolderChunkJob::Type::Thumb;
    job->thumb_id = thumb_id;
    job->data = png;
    sendChunk(std::move(job));
}

void FolderSession::handlePreviewRequest(
    const fennec::protocol::FolderPreviewRequest& request) {
    QString path;
    const auto resolved =
        resolve(QString::fromStdString(request.root_id),
                QString::fromStdString(request.relative_path), &path);
    if (resolved != ResolveResult::Ok) {
        sendPreviewError(request.req_id,
                         resolved == ResolveResult::NotFound
                             ? fennec::protocol::folder::result::NotFound
                             : fennec::protocol::folder::result::Denied);
        return;
    }
    const QFileInfo info(path);
    if (request.kind == fennec::protocol::folder::preview_kind::Image) {
        if (!host_.preview_jpeg) {
            sendPreviewError(request.req_id, fennec::protocol::folder::result::Unsupported);
            return;
        }
        const QByteArray jpeg = host_.preview_jpeg(path, 1280, 80);
        if (jpeg.isEmpty()) {
            sendPreviewError(request.req_id, fennec::protocol::folder::result::Unsupported);
            return;
        }
        if (jpeg.size() > static_cast<int>(fennec::protocol::folder::MaxPreviewImageBytes)) {
            sendPreviewError(request.req_id, fennec::protocol::folder::result::TooLarge);
            return;
        }
        sendPreviewFrames(request.req_id, request.kind, jpeg, false);
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        sendPreviewError(request.req_id, fennec::protocol::folder::result::NotFound);
        return;
    }
    constexpr qint64 kLimit = fennec::protocol::folder::MaxPreviewTextBytes;
    bool truncated = file.size() > kLimit;
    QByteArray data = file.read(kLimit);
    if (truncated) {
        int length = data.size();
        while (length > 0 &&
               (static_cast<unsigned char>(data[length - 1]) & 0xC0) == 0x80) {
            --length;
        }
        if (length > 0 && (static_cast<unsigned char>(data[length - 1]) & 0xC0) == 0xC0) {
            --length;
        }
        data.truncate(length);
    }
    if (data.contains('\0')) {
        sendPreviewError(request.req_id, fennec::protocol::folder::result::Unsupported);
        return;
    }
    const QString text = QString::fromUtf8(data);
    if (text.toUtf8() != data) {
        sendPreviewError(request.req_id, fennec::protocol::folder::result::Unsupported);
        return;
    }
    if (data.isEmpty()) data = QByteArray(" ");
    sendPreviewFrames(request.req_id, request.kind, data, truncated);
}

void FolderSession::sendPreviewError(std::uint16_t req_id, std::uint8_t result) {
    send_control_(fennec::protocol::FolderResult{req_id,
                                             fennec::protocol::folder::action::PreviewResult,
                                             result});
}

void FolderSession::sendPreviewFrames(std::uint16_t req_id, std::uint8_t kind,
                                      const QByteArray& data, bool truncated) {
    if (data.isEmpty() || !active_) return;
    auto job = std::make_shared<FolderChunkJob>();
    job->type = FolderChunkJob::Type::Preview;
    job->req_id = req_id;
    job->kind = kind;
    job->data = data;
    job->truncated = truncated;
    sendChunk(std::move(job));
}

void FolderSession::sendChunk(std::shared_ptr<FolderChunkJob> job) {
    if (!job || !active_ || !alive_->load()) return;
    if (job->offset >= static_cast<std::size_t>(job->data.size())) return;
    const std::size_t max_chunk =
        job->type == FolderChunkJob::Type::Thumb
            ? fennec::protocol::folder::ThumbChunkDataBytes
            : fennec::protocol::folder::PreviewChunkDataBytes;
    const std::size_t chunk = std::min<std::size_t>(
        static_cast<std::size_t>(job->data.size()) - job->offset, max_chunk);
    const bool fin = job->offset + chunk >= static_cast<std::size_t>(job->data.size());
    const auto* ptr = reinterpret_cast<const std::uint8_t*>(job->data.constData() + job->offset);
    fennec::protocol::Message message;
    if (job->type == FolderChunkJob::Type::Thumb) {
        fennec::protocol::FolderThumb thumb;
        thumb.thumb_id = job->thumb_id.toStdString();
        thumb.fin = fin;
        thumb.data.assign(ptr, ptr + chunk);
        message = std::move(thumb);
    } else {
        fennec::protocol::FolderPreview preview;
        preview.req_id = job->req_id;
        preview.kind = job->kind;
        preview.total = static_cast<std::uint32_t>(job->data.size());
        preview.fin = fin;
        preview.truncated = fin && job->truncated;
        preview.data.assign(ptr, ptr + chunk);
        message = std::move(preview);
    }

    auto alive = alive_;
    const bool queued = send_data_(
        message, [this, alive, job, chunk](bool ok) {
            if (!alive->load()) return;
            core_.post([this, alive, job, chunk, ok]() {
                if (!alive->load() || !active_) return;
                if (!ok) return;
                job->offset += chunk;
                sendChunk(job);
            });
        });
    if (!queued) {
        core_.postAfter(10ms, [this, alive, job]() {
            if (!alive->load() || !active_) return;
            sendChunk(job);
        });
    }
}

}  // namespace fennec::domain