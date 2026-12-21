#include "addon_host_services.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

#include "fennec/host/app/app_controller.h"
#include "fennec/host/chat/chat_controller.h"
#include "fennec/host/clipboard/clipboard_controller.h"
#include "fennec/host/connection/connection_controller.h"
#include "fennec/host/files/file_transfer_controller.h"
#include "fennec/host/connection/link_runner.h"
#include "fennec/host/files/shared_files_controller.h"
#include "fennec/favicon/favicon_service.h"

namespace fennec::ui {
namespace {

QJsonObject ok_object() { return QJsonObject{{QStringLiteral("ok"), true}}; }

QJsonObject fail_object(const QString& error) {
    return QJsonObject{{QStringLiteral("ok"), false},
                       {QStringLiteral("error"), error}};
}

bool focus_foreground_window(qulonglong handle) {
    const HWND target = reinterpret_cast<HWND>(static_cast<quintptr>(handle));
    if (target == nullptr || !IsWindow(target)) return false;
    if (GetForegroundWindow() == target) return true;
    if (IsIconic(target)) ShowWindow(target, SW_RESTORE);
    const HWND foreground = GetForegroundWindow();
    DWORD foreground_thread = 0;
    if (foreground != nullptr) {
        foreground_thread = GetWindowThreadProcessId(foreground, nullptr);
    }
    const DWORD self_thread = GetCurrentThreadId();
    const bool attached =
        foreground_thread != 0 && foreground_thread != self_thread &&
        AttachThreadInput(self_thread, foreground_thread, TRUE);
    BringWindowToTop(target);
    const bool ok = SetForegroundWindow(target) != FALSE;
    if (attached) AttachThreadInput(self_thread, foreground_thread, FALSE);
    return ok;
}

QString short_text(const QString& text, int limit = 90) {
    QString clean = text.simplified();
    if (clean.size() > limit) clean = clean.left(limit - 1) + QStringLiteral("…");
    return clean;
}

QString time_text(qint64 msecs) {
    if (msecs <= 0) return {};
    return QDateTime::fromMSecsSinceEpoch(msecs).toString(QStringLiteral("MM-dd HH:mm"));
}

QString sha_hex(const std::array<std::uint8_t, 32>& sha256) {
    return QString::fromLatin1(
        QByteArray(reinterpret_cast<const char*>(sha256.data()),
                   static_cast<qsizetype>(sha256.size()))
            .toHex());
}

}  // namespace

AddonHostServices::AddonHostServices(Context context, QObject* parent)
    : QObject(parent), context_(std::move(context)) {
    if (!context_.data_dir.isEmpty()) QDir().mkpath(context_.data_dir);
    if (!context_.cache_dir.isEmpty()) QDir().mkpath(context_.cache_dir);
    connectHostSignals();
}

AddonHostServices::~AddonHostServices() = default;

fennec::addon::HostInfo AddonHostServices::hostInfo() const {
    fennec::addon::HostInfo info;
    info.app_version = QStringLiteral(FENNEC_APP_VERSION);
    info.qt_version = qVersion();
    info.data_dir = context_.data_dir;
    info.cache_dir = context_.cache_dir;
    info.dark_theme = context_.dark_theme ? context_.dark_theme() : false;
    return info;
}

QJsonObject AddonHostServices::query(const QString& key, const QJsonObject& args) const {
    if (key == QStringLiteral("host.info")) {
        auto out = ok_object();
        out.insert(QStringLiteral("appVersion"), QStringLiteral(FENNEC_APP_VERSION));
        out.insert(QStringLiteral("qtVersion"), qVersion());
        out.insert(QStringLiteral("darkTheme"),
                   context_.dark_theme ? context_.dark_theme() : false);
        out.insert(QStringLiteral("accent"), QStringLiteral("#3482FF"));
        out.insert(QStringLiteral("addonId"), context_.addon_id);
        out.insert(QStringLiteral("dataDir"), context_.data_dir);
        return out;
    }
    if (context_.controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));

    if (key == QStringLiteral("device.status")) return deviceStatus();
    if (key == QStringLiteral("messages.recent")) {
        return recentMessages(args.value(QStringLiteral("limit")).toInt(3));
    }
    if (key == QStringLiteral("transfer.status")) return transferStatus();
    if (key == QStringLiteral("shared.roots")) return sharedRoots();
    if (key == QStringLiteral("clipboard.status")) return clipboardStatus();
    if (key == QStringLiteral("clipboard.thumbnail")) return clipboardThumbnail(args);
    if (key == QStringLiteral("commands.list")) return commandsList();
    return fail_object(QStringLiteral("不支持的查询：") + key);
}

QJsonObject AddonHostServices::invoke(const QString& action, const QJsonObject& args) {
    auto* controller = context_.controller;
    if (action == QStringLiteral("app.show")) {
        if (!context_.show_main) return fail_object(QStringLiteral("宿主未提供显示回调"));
        context_.show_main();
        return ok_object();
    }
    if (action == QStringLiteral("app.openPage")) {
        const QString page = args.value(QStringLiteral("page")).toString();
        if (page.isEmpty() || !context_.open_page) {
            return fail_object(QStringLiteral("缺少页面或宿主回调"));
        }
        context_.open_page(page);
        return ok_object();
    }
    if (action == QStringLiteral("app.openChat")) {
        const QString peer = args.value(QStringLiteral("peerKey")).toString();
        if (peer.isEmpty() || !context_.open_chat) {
            return fail_object(QStringLiteral("缺少会话或宿主回调"));
        }
        context_.open_chat(peer);
        return ok_object();
    }
    if (action == QStringLiteral("connection.start")) {
        if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
        const auto target = controller->connectionController()->target();
        if (target.device_name.isEmpty() && target.address.isEmpty()) {
            return fail_object(QStringLiteral("请先在连接页选择手机"));
        }
        if (context_.start_connection) context_.start_connection();
        return ok_object();
    }
    if (action == QStringLiteral("connection.stop")) {
        if (!context_.stop_connection) return fail_object(QStringLiteral("宿主未提供断开回调"));
        context_.stop_connection();
        return ok_object();
    }
    if (action == QStringLiteral("clipboard.pushNow")) {
        if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
        auto* conn = controller->connectionController();
        if (conn->linkState() != fennec::host::LinkState::Connected) {
            return fail_object(QStringLiteral("手机未连接"));
        }
        controller->clipboardController()->pushNow();
        return ok_object();
    }
    if (action == QStringLiteral("clipboard.pin") ||
        action == QStringLiteral("clipboard.delete") ||
        action == QStringLiteral("clipboard.clear") ||
        action == QStringLiteral("clipboard.copyToPc") ||
        action == QStringLiteral("clipboard.pasteToPc") ||
        action == QStringLiteral("clipboard.applyToAndroid")) {
        if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
        auto* clipboard = controller->clipboardController();
        if (clipboard == nullptr) return fail_object(QStringLiteral("剪贴板门面不可用"));
        const int table_id = args.value(QStringLiteral("table")).toInt(0);
        if (!fennec::host::ClipboardTableStore::isValidTableId(table_id)) {
            return fail_object(QStringLiteral("表 id 非法"));
        }
        const auto table = static_cast<fennec::host::ClipboardTableId>(table_id);
        if (action == QStringLiteral("clipboard.clear")) {
            if (!clipboard->clearTable(table)) {
                return fail_object(QStringLiteral("清空失败或远端表离线"));
            }
            return ok_object();
        }
        bool id_ok = false;
        const auto id = args.value(QStringLiteral("id")).toString().toULongLong(&id_ok);
        if (!id_ok || id == 0) return fail_object(QStringLiteral("条目 id 非法"));
        if (action == QStringLiteral("clipboard.pin")) {
            if (!clipboard->pinEntry(table, id)) return fail_object(QStringLiteral("置顶失败"));
            return ok_object();
        }
        if (action == QStringLiteral("clipboard.delete")) {
            if (!clipboard->deleteEntry(table, id)) return fail_object(QStringLiteral("删除失败"));
            return ok_object();
        }
        if (action == QStringLiteral("clipboard.copyToPc")) {
            if (!clipboard->copyEntryToPc(table, id)) {
                return fail_object(QStringLiteral("条目正文尚未同步"));
            }
            return ok_object();
        }
        if (action == QStringLiteral("clipboard.pasteToPc")) {
            const auto* entry = clipboard->tableStore().find(table, id);
            if (entry == nullptr || entry->content.isEmpty()) {
                return fail_object(QStringLiteral("条目正文尚未同步"));
            }
            bool focus_ok = false;
            const qulonglong focus =
                args.value(QStringLiteral("focus")).toString().toULongLong(&focus_ok);
            if (!focus_ok || focus == 0 || !focus_foreground_window(focus)) {
                clipboard->copyEntryToPc(table, id);
                return fail_object(QStringLiteral("目标窗口不可用，内容已复制到剪贴板"));
            }
            clipboard->pasteEntryToPc(table, id, 0,
                                       fennec::host::ClipboardController::ResultFn{});
            return ok_object();
        }
        auto* conn = controller->connectionController();
        if (conn->linkState() != fennec::host::LinkState::Connected) {
            return fail_object(QStringLiteral("手机未连接"));
        }
        if (!clipboard->applyEntryToAndroid(table, id)) {
            return fail_object(QStringLiteral("发送到手机失败"));
        }
        return ok_object();
    }
    if (action == QStringLiteral("file.cancel") ||
        action == QStringLiteral("transfer.cancel")) {
        if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
        controller->fileTransferController()->cancelFileTransfer();
        return ok_object();
    }
    if (action == QStringLiteral("file.openReceiveDir")) {
        if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
        const QString dir = controller->sharedFilesController()->fileSaveDirectory();
        if (dir.isEmpty()) return fail_object(QStringLiteral("接收目录为空"));
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dir))) {
            return fail_object(QStringLiteral("无法打开接收目录"));
        }
        return ok_object();
    }
    if (action == QStringLiteral("shared.openRoot")) {
        if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
        const QString id = args.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) return fail_object(QStringLiteral("缺少共享目录 id"));
        controller->sharedFilesController()->openSharedFolder(id);
        return ok_object();
    }
    return fail_object(QStringLiteral("不支持的操作：") + action);
}

fennec::addon::SubscriptionId AddonHostServices::subscribe(
    const QString& event, fennec::addon::EventCallback callback) {
    if (event.isEmpty() || !callback) return 0;
    const auto id = next_subscription_++;
    subscribers_[event].push_back(Subscriber{id, std::move(callback)});
    return id;
}

void AddonHostServices::unsubscribe(fennec::addon::SubscriptionId id) {
    if (id == 0) return;
    for (auto it = subscribers_.begin(); it != subscribers_.end(); ++it) {
        QVector<Subscriber> keep;
        keep.reserve(it.value().size());
        for (const auto& sub : it.value()) {
            if (sub.id != id) keep.push_back(sub);
        }
        it.value() = std::move(keep);
    }
}

void AddonHostServices::publishEvent(const QString& event, const QJsonObject& payload) {
    const auto it = subscribers_.constFind(event);
    if (it == subscribers_.constEnd()) return;
    const QVector<Subscriber> callbacks = it.value();
    for (const auto& sub : callbacks) {
        if (sub.callback) sub.callback(payload);
    }
}

void AddonHostServices::emitEvent(const QString& event, const QJsonObject& payload) {
    publishEvent(event, payload);
}

void AddonHostServices::log(fennec::addon::LogLevel level, const QString& message) {
    const QString line = QStringLiteral("[addon:%1] %2").arg(context_.addon_id, message);
    switch (level) {
        case fennec::addon::LogLevel::Debug:
            qDebug().noquote() << line;
            break;
        case fennec::addon::LogLevel::Info:
            qInfo().noquote() << line;
            break;
        case fennec::addon::LogLevel::Warning:
            qWarning().noquote() << line;
            break;
        case fennec::addon::LogLevel::Error:
            qCritical().noquote() << line;
            break;
    }
}

void AddonHostServices::connectHostSignals() {
    auto* controller = context_.controller;
    if (controller == nullptr) return;

    if (auto* conn = controller->connectionController()) {
        const auto notify = [this]() { emitEvent(QStringLiteral("device"), deviceStatus()); };
        connect(conn, &fennec::host::ConnectionController::stateChanged, this, notify);
        connect(conn, &fennec::host::ConnectionController::connected, this, notify);
        connect(conn, &fennec::host::ConnectionController::linkEnded, this, notify);
        connect(conn, &fennec::host::ConnectionController::transportChanged, this, notify);
        connect(conn, &fennec::host::ConnectionController::retryScheduled, this, notify);
        connect(conn, &fennec::host::ConnectionController::retryCleared, this, notify);
        connect(conn, &fennec::host::ConnectionController::lanStatusChanged, this, notify);
    }

    if (auto* chat = controller->chatController()) {
        const auto notify = [this]() {
            emitEvent(QStringLiteral("messages"), recentMessages(3));
        };
        connect(chat, &fennec::host::ChatController::conversationsChanged, this, notify);
        connect(chat, &fennec::host::ChatController::messageReceived, this, notify);
        connect(chat, &fennec::host::ChatController::messagesChanged, this, notify);
    }

    if (auto* transfer = controller->fileTransferController()) {
        const auto notify = [this]() {
            emitEvent(QStringLiteral("transfer"), transferStatus());
        };
        connect(transfer, &fennec::host::FileTransferController::fileProgressChanged, this, notify);
        connect(transfer, &fennec::host::FileTransferController::fileHistoryChanged, this, notify);
    }

    if (auto* shared = controller->sharedFilesController()) {
        connect(shared, &fennec::host::SharedFilesController::changed, this,
                [this]() { emitEvent(QStringLiteral("shared"), sharedRoots()); });
    }

    if (auto* clipboard = controller->clipboardController()) {
        const auto notify = [this]() {
            emitEvent(QStringLiteral("clipboard"), clipboardStatus());
        };
        connect(clipboard, &fennec::host::ClipboardController::recordsChanged, this, notify);
        connect(clipboard, &fennec::host::ClipboardController::snapshotChanged, this, notify);
        connect(clipboard, &fennec::host::ClipboardController::readyChanged, this, notify);
    }
}

QJsonObject AddonHostServices::deviceStatus() const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
    auto* conn = controller->connectionController();
    if (conn == nullptr) return fail_object(QStringLiteral("连接门面不可用"));

    const auto target = conn->target();
    const auto stats = conn->linkStats();
    qint64 sent_bytes = 0;
    qint64 queued_bytes = 0;
    for (const auto& lane : stats.writer_stats.lanes) {
        sent_bytes += static_cast<qint64>(lane.sent_bytes);
        queued_bytes += static_cast<qint64>(lane.queued_bytes);
    }

    auto out = ok_object();
    out.insert(QStringLiteral("connected"),
               conn->linkState() == fennec::host::LinkState::Connected);
    out.insert(QStringLiteral("state"), conn->stateText());
    out.insert(QStringLiteral("transport"), conn->activeTransport());
    out.insert(QStringLiteral("deviceName"), target.device_name);
    out.insert(QStringLiteral("address"), target.address);
    out.insert(QStringLiteral("attempts"), stats.attempts);
    out.insert(QStringLiteral("reconnects"), stats.reconnects);
    out.insert(QStringLiteral("sentBytes"), sent_bytes);
    out.insert(QStringLiteral("queuedBytes"), queued_bytes);
    out.insert(QStringLiteral("lanListening"), conn->lanListening());
    out.insert(QStringLiteral("lanPort"), static_cast<int>(conn->lanPort()));
    out.insert(QStringLiteral("lanActiveDevice"), conn->lanActiveDeviceName());
    out.insert(QStringLiteral("lanPairCode"), conn->lanPairCode());
    return out;
}

QJsonObject AddonHostServices::recentMessages(int limit) const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
    auto* chat = controller->chatController();
    if (chat == nullptr) return fail_object(QStringLiteral("消息门面不可用"));

    limit = std::clamp(limit, 1, 10);
    auto conversations = chat->conversations();
    std::sort(conversations.begin(), conversations.end(),
              [](const fennec::domain::Conversation& a, const fennec::domain::Conversation& b) {
                  return a.last_message_at_ms > b.last_message_at_ms;
              });

    QJsonArray items;
    qint64 unread_total = 0;
    for (const auto& conv : conversations) {
        unread_total += conv.unread_count;
        if (items.size() >= limit) continue;
        QString preview;
        QString kind = QStringLiteral("text");
        qint64 at = conv.last_message_at_ms;
        const auto messages = chat->messages(conv.peer_key, 0, 1);
        if (!messages.isEmpty()) {
            const auto& message = messages.front();
            at = message.sent_at_ms;
            kind = message.kind == fennec::domain::MessageKind::File
                       ? QStringLiteral("file")
                       : QStringLiteral("text");
            if (message.kind == fennec::domain::MessageKind::File &&
                message.attachment.has_value()) {
                preview = message.attachment->name;
            } else {
                preview = message.text;
            }
        }
        items.append(QJsonObject{
            {QStringLiteral("peerKey"), conv.peer_key},
            {QStringLiteral("peerName"), conv.peer_name},
            {QStringLiteral("unread"), static_cast<int>(conv.unread_count)},
            {QStringLiteral("lastAt"), at},
            {QStringLiteral("time"), time_text(at)},
            {QStringLiteral("preview"), short_text(preview)},
            {QStringLiteral("kind"), kind},
        });
    }

    auto out = ok_object();
    out.insert(QStringLiteral("unreadTotal"), static_cast<int>(unread_total));
    out.insert(QStringLiteral("conversations"), items);
    return out;
}

QJsonObject AddonHostServices::transferStatus() const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
    auto* transfer = controller->fileTransferController();
    if (transfer == nullptr) return fail_object(QStringLiteral("传输门面不可用"));

    auto out = ok_object();
    const int state = transfer->fileProgressState();
    out.insert(QStringLiteral("active"), state >= 0);
    out.insert(QStringLiteral("state"), state);
    out.insert(QStringLiteral("direction"), transfer->fileProgressDirection());
    out.insert(QStringLiteral("name"), transfer->fileProgressName());
    out.insert(QStringLiteral("done"), transfer->fileProgressDone());
    out.insert(QStringLiteral("total"), transfer->fileProgressTotal());
    out.insert(QStringLiteral("error"), transfer->fileProgressError());

    QJsonArray history;
    const auto entries = transfer->fileHistory();
    const int start = std::max(0, static_cast<int>(entries.size()) - 5);
    for (int i = start; i < entries.size(); ++i) {
        const auto& entry = entries.at(i);
        history.append(QJsonObject{
            {QStringLiteral("time"), entry.time},
            {QStringLiteral("direction"), entry.direction},
            {QStringLiteral("name"), entry.name},
            {QStringLiteral("bytes"), entry.bytes},
            {QStringLiteral("result"), entry.result},
        });
    }
    out.insert(QStringLiteral("history"), history);
    return out;
}

QJsonObject AddonHostServices::sharedRoots() const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
    auto* shared = controller->sharedFilesController();
    if (shared == nullptr) return fail_object(QStringLiteral("共享目录门面不可用"));

    auto out = ok_object();
    QJsonArray roots;
    for (const auto& root : shared->sharedFolders()) {
        roots.append(QJsonObject{
            {QStringLiteral("id"), root.id},
            {QStringLiteral("name"), root.name},
            {QStringLiteral("path"), QDir::toNativeSeparators(root.path)},
            {QStringLiteral("writable"), root.sync_writable},
            {QStringLiteral("available"), QFileInfo(root.path).isDir()},
        });
    }
    out.insert(QStringLiteral("roots"), roots);
    out.insert(QStringLiteral("saveDirectory"),
               QDir::toNativeSeparators(shared->fileSaveDirectory()));
    return out;
}

QJsonObject AddonHostServices::clipboardStatus() const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
    auto* clipboard = controller->clipboardController();
    if (clipboard == nullptr) return fail_object(QStringLiteral("剪贴板门面不可用"));

    auto out = ok_object();
    out.insert(QStringLiteral("ready"), clipboard->portReady());
    out.insert(QStringLiteral("textEnabled"), clipboard->textEnabled());
    out.insert(QStringLiteral("imageEnabled"), clipboard->imageEnabled());
    out.insert(QStringLiteral("textPreview"), short_text(clipboard->textPreview(), 180));
    out.insert(QStringLiteral("imagePreview"), clipboard->imagePreview());
    out.insert(QStringLiteral("attached"), clipboard->tablesAttached());

    const auto& store = clipboard->tableStore();
    const auto entry_json = [](const fennec::host::ClipboardTableEntry& entry) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), QString::number(entry.id));
        item.insert(QStringLiteral("kind"),
                    entry.kind == fennec::host::ClipboardEntryKind::Image
                        ? QStringLiteral("image")
                        : QStringLiteral("text"));
        item.insert(QStringLiteral("pinned"), entry.pinned);
        item.insert(QStringLiteral("createdAtMs"),
                    static_cast<double>(entry.created_at_ms));
        item.insert(QStringLiteral("sizeBytes"), static_cast<int>(entry.size_bytes));
        item.insert(QStringLiteral("width"), static_cast<int>(entry.width));
        item.insert(QStringLiteral("height"), static_cast<int>(entry.height));
        item.insert(QStringLiteral("preview"), short_text(entry.preview, 180));
        item.insert(QStringLiteral("hasContent"), !entry.content.isEmpty());
        item.insert(QStringLiteral("sha256"), sha_hex(entry.sha256));
        return item;
    };
    const auto table_json = [&](fennec::host::ClipboardTableId id) {
        QJsonObject table;
        table.insert(QStringLiteral("table"), static_cast<int>(id));
        table.insert(QStringLiteral("name"),
                     id == fennec::host::ClipboardTableId::Pc
                         ? QStringLiteral("PC 剪贴板")
                         : QStringLiteral("安卓剪贴板"));
        table.insert(QStringLiteral("revision"),
                     static_cast<double>(store.revision(id)));
        table.insert(QStringLiteral("count"),
                     static_cast<int>(store.entries(id).size()));
        table.insert(QStringLiteral("pinnedCount"), store.pinnedCount(id));
        QJsonArray entries;
        int count = 0;
        for (const auto& entry : store.entries(id)) {
            if (count++ >= 20) break;
            entries.append(entry_json(entry));
        }
        table.insert(QStringLiteral("entries"), entries);
        const auto* current = store.current(id);
        table.insert(QStringLiteral("current"),
                     current == nullptr ? QJsonValue(QJsonValue::Null)
                                        : QJsonValue(entry_json(*current)));
        return table;
    };
    QJsonArray tables;
    tables.append(table_json(fennec::host::ClipboardTableId::Pc));
    tables.append(table_json(fennec::host::ClipboardTableId::Android));
    out.insert(QStringLiteral("tables"), tables);
    return out;
}

QJsonObject AddonHostServices::clipboardThumbnail(const QJsonObject& args) const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));
    auto* clipboard = controller->clipboardController();
    if (clipboard == nullptr) return fail_object(QStringLiteral("剪贴板门面不可用"));
    const int table_id = args.value(QStringLiteral("table")).toInt(0);
    if (!fennec::host::ClipboardTableStore::isValidTableId(table_id)) {
        return fail_object(QStringLiteral("表 id 非法"));
    }
    bool id_ok = false;
    const auto id = args.value(QStringLiteral("id")).toString().toULongLong(&id_ok);
    if (!id_ok || id == 0) return fail_object(QStringLiteral("条目 id 非法"));
    const int edge = std::clamp(args.value(QStringLiteral("maxEdge")).toInt(96), 32, 256);
    const QByteArray png =
        clipboard->thumbnailPng(static_cast<fennec::host::ClipboardTableId>(table_id), id, edge);
    if (png.isEmpty()) return fail_object(QStringLiteral("条目正文尚未同步"));
    auto out = ok_object();
    out.insert(QStringLiteral("png"), QString::fromLatin1(png.toBase64()));
    out.insert(QStringLiteral("maxEdge"), edge);
    return out;
}

QJsonObject AddonHostServices::commandsList() const {
    auto* controller = context_.controller;
    if (controller == nullptr) return fail_object(QStringLiteral("宿主不可用"));

    const bool connected =
        controller->connectionController()->linkState() == fennec::host::LinkState::Connected;
    const auto target = controller->connectionController()->target();
    const auto link_state = controller->connectionController()->linkState();
    const bool has_target = !target.device_name.isEmpty() || !target.address.isEmpty();
    const bool link_active = link_state != fennec::host::LinkState::Idle &&
                             link_state != fennec::host::LinkState::Stopped;
    const bool clipboard_ready = controller->clipboardController()->portReady();
    const bool transfer_active = controller->fileTransferController()->fileProgressState() >= 0;

    QJsonArray commands;
    const auto add = [&commands](const QString& id, const QString& title,
                                 const QString& group, bool enabled,
                                 const QJsonObject& args = {}) {
        QJsonObject command{
            {QStringLiteral("id"), id},
            {QStringLiteral("title"), title},
            {QStringLiteral("group"), group},
            {QStringLiteral("enabled"), enabled},
        };
        if (!args.isEmpty()) command.insert(QStringLiteral("args"), args);
        commands.append(command);
    };

    add(QStringLiteral("app.show"), QStringLiteral("显示主窗口"), QStringLiteral("应用"), true);
    add(QStringLiteral("app.openPage"), QStringLiteral("打开消息"),
        QStringLiteral("应用"), true,
        QJsonObject{{QStringLiteral("page"), QStringLiteral("messages")}});
    add(QStringLiteral("app.openPage"), QStringLiteral("打开设置"),
        QStringLiteral("应用"), true,
        QJsonObject{{QStringLiteral("page"), QStringLiteral("settings")}});
    add(QStringLiteral("connection.start"), QStringLiteral("连接手机"),
        QStringLiteral("设备"), has_target);
    add(QStringLiteral("connection.stop"), QStringLiteral("断开连接"),
        QStringLiteral("设备"), link_active);
    add(QStringLiteral("clipboard.pushNow"), QStringLiteral("发送剪贴板到手机"),
        QStringLiteral("剪贴板"), connected && clipboard_ready);
    add(QStringLiteral("file.openReceiveDir"), QStringLiteral("打开接收文件夹"),
        QStringLiteral("文件"), true);
    add(QStringLiteral("transfer.cancel"), QStringLiteral("取消文件传输"),
        QStringLiteral("文件"), transfer_active);

    for (const auto& root : controller->sharedFilesController()->sharedFolders()) {
        add(QStringLiteral("shared.openRoot"),
            QStringLiteral("打开共享目录 · %1").arg(root.name),
            QStringLiteral("文件"), QFileInfo(root.path).isDir(),
            QJsonObject{{QStringLiteral("id"), root.id}});
    }

    auto out = ok_object();
    out.insert(QStringLiteral("commands"), commands);
    return out;
}

QByteArray AddonHostServices::cached_png(const QUrl& page_url) const {
    if (context_.favicons == nullptr) return {};
    return context_.favicons->cached_png(page_url);
}

void AddonHostServices::request(
    const QUrl& page_url, QObject* context,
    std::function<void(const QByteArray&)> callback) {
    if (context_.favicons == nullptr) {
        if (callback) callback({});
        return;
    }
    context_.favicons->request(page_url, context, std::move(callback));
}

fennec::addon::FaviconStats AddonHostServices::stats() const {
    if (context_.favicons == nullptr) return {};
    return context_.favicons->stats();
}

void AddonHostServices::clear_cache() {
    if (context_.favicons != nullptr) context_.favicons->clear_cache();
}

}  // namespace fennec::ui