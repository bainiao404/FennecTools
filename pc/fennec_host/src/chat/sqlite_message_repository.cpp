#include "fennec/host/chat/sqlite_message_repository.h"

#include <QDir>
#include <QDebug>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QVariant>

#include <limits>

namespace fennec::host {
namespace {

constexpr int kSchemaVersion = 1;

constexpr char kSchemaSql[] = R"sql(
CREATE TABLE IF NOT EXISTS conversations (
    peer_key TEXT PRIMARY KEY,
    peer_name TEXT NOT NULL,
    last_message_at INTEGER NOT NULL DEFAULT 0,
    unread_count INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS messages (
    row_id INTEGER PRIMARY KEY AUTOINCREMENT,
    id INTEGER NOT NULL,
    peer_key TEXT NOT NULL,
    direction INTEGER NOT NULL,
    kind INTEGER NOT NULL,
    sent_at_ms INTEGER NOT NULL,
    local_seq INTEGER NOT NULL,
    text TEXT,
    delivery INTEGER NOT NULL,
    transfer INTEGER NOT NULL DEFAULT 0,
    seen INTEGER NOT NULL DEFAULT 0,
    UNIQUE(peer_key, id),
    UNIQUE(peer_key, local_seq)
);
CREATE INDEX IF NOT EXISTS idx_messages_peer_seq ON messages(peer_key, local_seq DESC);
CREATE TABLE IF NOT EXISTS attachments (
    message_peer TEXT NOT NULL,
    message_id INTEGER NOT NULL,
    name TEXT NOT NULL,
    size INTEGER NOT NULL,
    sha256 BLOB,
    caption TEXT NOT NULL DEFAULT '',
    local_path TEXT NOT NULL DEFAULT '',
    mime TEXT NOT NULL DEFAULT '',
    transfer_id INTEGER NOT NULL DEFAULT 0,
    purpose INTEGER NOT NULL DEFAULT 0,
    thumbnail_path TEXT NOT NULL DEFAULT '',
    PRIMARY KEY(message_peer, message_id),
    FOREIGN KEY(message_peer, message_id) REFERENCES messages(peer_key, id) ON DELETE CASCADE
);
CREATE INDEX IF NOT EXISTS idx_attachments_transfer
    ON attachments(message_peer, transfer_id);
)sql";

const QStringList& schemaStatements() {
    static const QStringList statements = []() {
        QStringList out;
        for (const auto& part : QString::fromLatin1(kSchemaSql).split(QLatin1Char(';'))) {
            const QString statement = part.trimmed();
            if (!statement.isEmpty()) out.push_back(statement);
        }
        return out;
    }();
    return statements;
}

std::uint64_t toU64(const QVariant& value) {
    return static_cast<std::uint64_t>(value.toLongLong());
}

void bindMessage(QSqlQuery& query, const fennec::domain::ChatMessage& message) {
    query.addBindValue(static_cast<qint64>(message.id));
    query.addBindValue(message.peer_key);
    query.addBindValue(static_cast<int>(message.direction));
    query.addBindValue(static_cast<int>(message.kind));
    query.addBindValue(static_cast<qint64>(message.sent_at_ms));
    query.addBindValue(static_cast<qint64>(message.local_seq));
    query.addBindValue(message.text);
    query.addBindValue(static_cast<int>(message.delivery));
    query.addBindValue(static_cast<int>(message.transfer));
    query.addBindValue(message.seen ? 1 : 0);
}

void bindAttachment(QSqlQuery& query, const QString& peer_key, std::uint64_t message_id,
                    const fennec::domain::AttachmentMeta& attachment) {
    const auto text = [](const QString& value) {
        return value.isNull() ? QStringLiteral("") : value;
    };
    query.addBindValue(peer_key);
    query.addBindValue(static_cast<qint64>(message_id));
    query.addBindValue(text(attachment.name));
    query.addBindValue(static_cast<qint64>(attachment.size));
    query.addBindValue(attachment.sha256);
    query.addBindValue(text(attachment.caption));
    query.addBindValue(text(attachment.local_path));
    query.addBindValue(text(attachment.mime));
    query.addBindValue(static_cast<qint64>(attachment.transfer_id));
    query.addBindValue(static_cast<int>(attachment.purpose));
    query.addBindValue(text(attachment.thumbnail_path));
}

fennec::domain::ChatMessage mapMessage(const QSqlQuery& query) {
    fennec::domain::ChatMessage message;
    message.id = toU64(query.value(QStringLiteral("id")));
    message.peer_key = query.value(QStringLiteral("peer_key")).toString();
    message.direction =
        static_cast<fennec::domain::MessageDirection>(query.value(QStringLiteral("direction")).toInt());
    message.kind =
        static_cast<fennec::domain::MessageKind>(query.value(QStringLiteral("kind")).toInt());
    message.sent_at_ms = query.value(QStringLiteral("sent_at_ms")).toLongLong();
    message.local_seq = toU64(query.value(QStringLiteral("local_seq")));
    message.text = query.value(QStringLiteral("text")).toString();
    message.delivery =
        static_cast<fennec::domain::DeliveryState>(query.value(QStringLiteral("delivery")).toInt());
    message.transfer =
        static_cast<fennec::domain::TransferState>(query.value(QStringLiteral("transfer")).toInt());
    message.seen = query.value(QStringLiteral("seen")).toInt() != 0;
    if (!query.value(QStringLiteral("a_name")).isNull()) {
        fennec::domain::AttachmentMeta attachment;
        attachment.name = query.value(QStringLiteral("a_name")).toString();
        attachment.size = query.value(QStringLiteral("a_size")).toLongLong();
        attachment.sha256 = query.value(QStringLiteral("a_sha256")).toByteArray();
        attachment.caption = query.value(QStringLiteral("a_caption")).toString();
        attachment.local_path = query.value(QStringLiteral("a_local_path")).toString();
        attachment.mime = query.value(QStringLiteral("a_mime")).toString();
        attachment.transfer_id = static_cast<std::uint32_t>(
            query.value(QStringLiteral("a_transfer_id")).toLongLong());
        attachment.purpose =
            static_cast<std::uint8_t>(query.value(QStringLiteral("a_purpose")).toInt());
        attachment.thumbnail_path =
            query.value(QStringLiteral("a_thumbnail_path")).toString();
        message.attachment = std::move(attachment);
    }
    return message;
}

constexpr char kMessageSelect[] =
    "SELECT m.id, m.peer_key, m.direction, m.kind, m.sent_at_ms, m.local_seq, m.text, "
    "m.delivery, m.transfer, m.seen, "
    "a.name AS a_name, a.size AS a_size, a.sha256 AS a_sha256, a.caption AS a_caption, "
    "a.local_path AS a_local_path, a.mime AS a_mime, a.transfer_id AS a_transfer_id, "
    "a.purpose AS a_purpose, a.thumbnail_path AS a_thumbnail_path "
    "FROM messages m LEFT JOIN attachments a "
    "ON a.message_peer = m.peer_key AND a.message_id = m.id ";

}  // namespace

class SqliteMessageRepository::Worker : public QObject {
public:
    explicit Worker(QString path) : path_(std::move(path)) {}

    bool ensureOpen() {
        if (db_.isOpen()) return true;
        if (!QDir().mkpath(QFileInfo(path_).absolutePath())) {
            last_error_ = QStringLiteral("无法创建数据库目录");
            return false;
        }
        const QString connection_name =
            QStringLiteral("st-chat-%1").arg(reinterpret_cast<quintptr>(this), 0, 16);
        connection_name_ = connection_name;
        db_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_name);
        db_.setDatabaseName(path_);
        if (!db_.open()) {
            last_error_ = db_.lastError().text();
            return false;
        }
        QSqlQuery pragma(db_);
        pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
        pragma.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
        pragma.exec(QStringLiteral("PRAGMA foreign_keys=ON"));
        pragma.exec(QStringLiteral("PRAGMA busy_timeout=5000"));
        if (!migrate()) return false;
        return true;
    }

    void close() {
        if (!db_.isValid()) return;
        db_.close();
        const QString name = connection_name_;
        db_ = QSqlDatabase();
        if (!name.isEmpty()) QSqlDatabase::removeDatabase(name);
        connection_name_.clear();
    }

    [[nodiscard]] bool isOpen() const { return db_.isOpen(); }
    [[nodiscard]] QString lastError() const {
        return last_error_.isEmpty() ? db_.lastError().text() : last_error_;
    }

    void ensureConversation(const QString& peer_key, const QString& peer_name) {
        if (!ensureOpen()) return;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "INSERT INTO conversations(peer_key, peer_name) VALUES(?, ?) "
            "ON CONFLICT(peer_key) DO UPDATE SET peer_name="
            "CASE WHEN excluded.peer_name <> '' THEN excluded.peer_name "
            "ELSE conversations.peer_name END"));
        query.addBindValue(peer_key);
        query.addBindValue(peer_name);
        if (!query.exec()) setError(QStringLiteral("ensureConversation"), query);
    }

    std::optional<fennec::domain::Conversation> conversation(const QString& peer_key) {
        if (!ensureOpen()) return std::nullopt;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "SELECT peer_key, peer_name, last_message_at, unread_count "
            "FROM conversations WHERE peer_key=?"));
        query.addBindValue(peer_key);
        if (!query.exec()) {
            setError(QStringLiteral("conversation"), query);
            return std::nullopt;
        }
        if (!query.next()) return std::nullopt;
        fennec::domain::Conversation conversation;
        conversation.peer_key = query.value(0).toString();
        conversation.peer_name = query.value(1).toString();
        conversation.last_message_at_ms = query.value(2).toLongLong();
        conversation.unread_count = query.value(3).toInt();
        return conversation;
    }

    QVector<fennec::domain::Conversation> conversations() {
        QVector<fennec::domain::Conversation> out;
        if (!ensureOpen()) return out;
        QSqlQuery query(db_);
        if (!query.exec(QStringLiteral(
                "SELECT peer_key, peer_name, last_message_at, unread_count "
                "FROM conversations "
                "ORDER BY (unread_count > 0) DESC, unread_count DESC, "
                "last_message_at DESC, peer_key ASC"))) {
            setError(QStringLiteral("conversations"), query);
            return out;
        }
        while (query.next()) {
            fennec::domain::Conversation conversation;
            conversation.peer_key = query.value(0).toString();
            conversation.peer_name = query.value(1).toString();
            conversation.last_message_at_ms = query.value(2).toLongLong();
            conversation.unread_count = query.value(3).toInt();
            out.push_back(std::move(conversation));
        }
        return out;
    }

    bool hasMessage(const QString& peer_key, std::uint64_t id) {
        if (!ensureOpen()) return false;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "SELECT 1 FROM messages WHERE peer_key=? AND id=? LIMIT 1"));
        query.addBindValue(peer_key);
        query.addBindValue(static_cast<qint64>(id));
        if (!query.exec()) {
            setError(QStringLiteral("hasMessage"), query);
            return false;
        }
        return query.next();
    }

    std::uint64_t appendMessage(const fennec::domain::ChatMessage& message) {
        if (!ensureOpen()) return 0;
        if (hasMessage(message.peer_key, message.id)) return 0;
        if (!db_.transaction()) {
            last_error_ = db_.lastError().text();
            return 0;
        }
        const auto rollback = [this](const QString& context, const QSqlQuery& query) {
            setError(context, query);
            db_.rollback();
            return std::uint64_t{0};
        };

        {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "INSERT INTO conversations(peer_key, peer_name) VALUES(?, ?) "
                "ON CONFLICT(peer_key) DO NOTHING"));
            query.addBindValue(message.peer_key);
            query.addBindValue(message.peer_key);
            if (!query.exec()) return rollback(QStringLiteral("append.conversation"), query);
        }

        std::uint64_t local_seq = 0;
        {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "SELECT COALESCE(MAX(local_seq), 0) + 1 FROM messages WHERE peer_key=?"));
            query.addBindValue(message.peer_key);
            if (!query.exec() || !query.next()) {
                return rollback(QStringLiteral("append.seq"), query);
            }
            local_seq = toU64(query.value(0));
        }

        fennec::domain::ChatMessage row = message;
        row.local_seq = local_seq;
        {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "INSERT INTO messages(id, peer_key, direction, kind, sent_at_ms, local_seq, "
                "text, delivery, transfer, seen) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
            bindMessage(query, row);
            if (!query.exec()) return rollback(QStringLiteral("append.message"), query);
        }
        if (message.attachment.has_value()) {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "INSERT INTO attachments(message_peer, message_id, name, size, sha256, "
                "caption, local_path, mime, transfer_id, purpose, thumbnail_path) "
                "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
            bindAttachment(query, message.peer_key, message.id, *message.attachment);
            if (!query.exec()) return rollback(QStringLiteral("append.attachment"), query);
        }
        {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "UPDATE conversations SET "
                "last_message_at=MAX(last_message_at, ?), "
                "unread_count=unread_count + ? WHERE peer_key=?"));
            query.addBindValue(static_cast<qint64>(message.sent_at_ms));
            query.addBindValue(message.direction == fennec::domain::MessageDirection::In &&
                                       !message.seen
                                   ? 1
                                   : 0);
            query.addBindValue(message.peer_key);
            if (!query.exec()) return rollback(QStringLiteral("append.conversationUpdate"), query);
        }
        if (!db_.commit()) {
            last_error_ = db_.lastError().text();
            db_.rollback();
            return 0;
        }
        return local_seq;
    }

    std::optional<fennec::domain::ChatMessage> message(const QString& peer_key,
                                                    std::uint64_t id) {
        if (!ensureOpen()) return std::nullopt;
        QSqlQuery query(db_);
        query.prepare(QString::fromLatin1(kMessageSelect) +
                      QStringLiteral("WHERE m.peer_key=? AND m.id=? LIMIT 1"));
        query.addBindValue(peer_key);
        query.addBindValue(static_cast<qint64>(id));
        if (!query.exec()) {
            setError(QStringLiteral("message"), query);
            return std::nullopt;
        }
        if (!query.next()) return std::nullopt;
        return mapMessage(query);
    }

    QVector<fennec::domain::ChatMessage> messages(const QString& peer_key,
                                               std::uint64_t before_local_seq, int limit) {
        QVector<fennec::domain::ChatMessage> out;
        if (!ensureOpen()) return out;
        const int capped = qBound(1, limit, 500);
        QSqlQuery query(db_);
        query.prepare(QString::fromLatin1(kMessageSelect) +
                      QStringLiteral(
                          "WHERE m.peer_key=? AND (?=0 OR m.local_seq < ?) "
                          "ORDER BY m.local_seq DESC LIMIT ?"));
        query.addBindValue(peer_key);
        query.addBindValue(static_cast<qint64>(before_local_seq));
        query.addBindValue(static_cast<qint64>(before_local_seq));
        query.addBindValue(capped);
        if (!query.exec()) {
            setError(QStringLiteral("messages"), query);
            return out;
        }
        while (query.next()) out.push_back(mapMessage(query));
        return out;
    }

    void updateDelivery(const QString& peer_key, std::uint64_t id,
                        fennec::domain::DeliveryState state) {
        if (!ensureOpen()) return;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "UPDATE messages SET delivery=? WHERE peer_key=? AND id=?"));
        query.addBindValue(static_cast<int>(state));
        query.addBindValue(peer_key);
        query.addBindValue(static_cast<qint64>(id));
        if (!query.exec()) setError(QStringLiteral("updateDelivery"), query);
    }

    void updateTransfer(const QString& peer_key, std::uint64_t id,
                        fennec::domain::TransferState state) {
        if (!ensureOpen()) return;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "UPDATE messages SET transfer=? WHERE peer_key=? AND id=?"));
        query.addBindValue(static_cast<int>(state));
        query.addBindValue(peer_key);
        query.addBindValue(static_cast<qint64>(id));
        if (!query.exec()) setError(QStringLiteral("updateTransfer"), query);
    }

    void updateAttachment(const QString& peer_key, std::uint64_t id,
                          const fennec::domain::AttachmentMeta& attachment) {
        if (!ensureOpen()) return;
        // A late transfer event can outlive its message (peer switch/delete); the
        // composite foreign key would otherwise turn it into a noisy SQL failure.
        if (!hasMessage(peer_key, id)) return;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "INSERT INTO attachments(message_peer, message_id, name, size, sha256, caption, "
            "local_path, mime, transfer_id, purpose, thumbnail_path) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT(message_peer, message_id) DO UPDATE SET "
            "name=excluded.name, size=excluded.size, sha256=excluded.sha256, "
            "caption=excluded.caption, local_path=excluded.local_path, mime=excluded.mime, "
            "transfer_id=excluded.transfer_id, purpose=excluded.purpose, "
            "thumbnail_path=excluded.thumbnail_path"));
        bindAttachment(query, peer_key, id, attachment);
        if (!query.exec()) setError(QStringLiteral("updateAttachment"), query);
    }

    std::uint64_t messageIdForTransfer(const QString& peer_key,
                                        std::uint32_t transfer_id) {
        if (transfer_id == 0) return 0;
        if (!ensureOpen()) return 0;
        QSqlQuery query(db_);
        query.prepare(QStringLiteral(
            "SELECT message_id FROM attachments WHERE message_peer=? AND transfer_id=? "
            "ORDER BY rowid DESC LIMIT 1"));
        query.addBindValue(peer_key);
        query.addBindValue(static_cast<qint64>(transfer_id));
        if (!query.exec()) {
            setError(QStringLiteral("messageIdForTransfer"), query);
            return 0;
        }
        if (!query.next()) return 0;
        return toU64(query.value(0));
    }

    void markConversationSeen(const QString& peer_key) {
        if (!ensureOpen()) return;
        if (!db_.transaction()) return;
        {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "UPDATE messages SET seen=1 WHERE peer_key=? AND direction=?"));
            query.addBindValue(peer_key);
            query.addBindValue(static_cast<int>(fennec::domain::MessageDirection::In));
            if (!query.exec()) {
                setError(QStringLiteral("markSeen.messages"), query);
                db_.rollback();
                return;
            }
        }
        {
            QSqlQuery query(db_);
            query.prepare(QStringLiteral(
                "UPDATE conversations SET unread_count=0 WHERE peer_key=?"));
            query.addBindValue(peer_key);
            if (!query.exec()) {
                setError(QStringLiteral("markSeen.conversation"), query);
                db_.rollback();
                return;
            }
        }
        db_.commit();
    }

private:
    bool migrate() {
        QSqlQuery version_query(db_);
        if (!version_query.exec(QStringLiteral("PRAGMA user_version")) ||
            !version_query.next()) {
            last_error_ = version_query.lastError().text();
            return false;
        }
        const int version = version_query.value(0).toInt();
        if (version >= kSchemaVersion) return true;
        if (version != 0) {
            last_error_ = QStringLiteral("不支持的数据库版本 %1").arg(version);
            return false;
        }
        if (!db_.transaction()) {
            last_error_ = db_.lastError().text();
            return false;
        }
        QSqlQuery query(db_);
        for (const auto& statement : schemaStatements()) {
            if (!query.exec(statement)) {
                setError(QStringLiteral("migrate.schema"), query);
                db_.rollback();
                return false;
            }
        }
        if (!query.exec(QStringLiteral("PRAGMA user_version=%1").arg(kSchemaVersion))) {
            setError(QStringLiteral("migrate.version"), query);
            db_.rollback();
            return false;
        }
        if (!db_.commit()) {
            last_error_ = db_.lastError().text();
            db_.rollback();
            return false;
        }
        return true;
    }

    void setError(const QString& context, const QSqlQuery& query) {
        last_error_ = context + QStringLiteral(": ") + query.lastError().text();
        qWarning() << "sqlite message repository:" << last_error_;
    }

    QString path_;
    QString connection_name_;
    QSqlDatabase db_;
    QString last_error_;
};

SqliteMessageRepository::SqliteMessageRepository(QString database_path)
    : database_path_(std::move(database_path)) {
    thread_.setObjectName(QStringLiteral("st-chat-db"));
    worker_ = new Worker(database_path_);
    worker_->moveToThread(&thread_);
    QObject::connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    thread_.start();
}

SqliteMessageRepository::~SqliteMessageRepository() {
    if (thread_.isRunning()) {
        QMetaObject::invokeMethod(
            worker_, [this]() { worker_->close(); }, Qt::BlockingQueuedConnection);
        thread_.quit();
        thread_.wait(5000);
    }
    worker_ = nullptr;
}

bool SqliteMessageRepository::ensureReady() {
    return call([](Worker& worker) { return worker.ensureOpen(); });
}

bool SqliteMessageRepository::isOpen() const {
    return call([](Worker& worker) { return worker.isOpen(); });
}

QString SqliteMessageRepository::lastError() const {
    return call([](Worker& worker) { return worker.lastError(); });
}

void SqliteMessageRepository::ensureConversation(const QString& peer_key,
                                                 const QString& peer_name) {
    call([&](Worker& worker) { worker.ensureConversation(peer_key, peer_name); });
}

std::optional<fennec::domain::Conversation> SqliteMessageRepository::conversation(
    const QString& peer_key) const {
    return call([&](Worker& worker) { return worker.conversation(peer_key); });
}

QVector<fennec::domain::Conversation> SqliteMessageRepository::conversations() const {
    return call([](Worker& worker) { return worker.conversations(); });
}

bool SqliteMessageRepository::hasMessage(const QString& peer_key, std::uint64_t id) const {
    return call([&](Worker& worker) { return worker.hasMessage(peer_key, id); });
}

std::uint64_t SqliteMessageRepository::appendMessage(
    const fennec::domain::ChatMessage& message) {
    return call([&](Worker& worker) { return worker.appendMessage(message); });
}

std::optional<fennec::domain::ChatMessage> SqliteMessageRepository::message(
    const QString& peer_key, std::uint64_t id) const {
    return call([&](Worker& worker) { return worker.message(peer_key, id); });
}

QVector<fennec::domain::ChatMessage> SqliteMessageRepository::messages(
    const QString& peer_key, std::uint64_t before_local_seq, int limit) const {
    return call([&](Worker& worker) {
        return worker.messages(peer_key, before_local_seq, limit);
    });
}

void SqliteMessageRepository::updateDelivery(const QString& peer_key, std::uint64_t id,
                                             fennec::domain::DeliveryState state) {
    call([&](Worker& worker) { worker.updateDelivery(peer_key, id, state); });
}

void SqliteMessageRepository::updateTransfer(const QString& peer_key, std::uint64_t id,
                                             fennec::domain::TransferState state) {
    call([&](Worker& worker) { worker.updateTransfer(peer_key, id, state); });
}

void SqliteMessageRepository::updateAttachment(
    const QString& peer_key, std::uint64_t id,
    const fennec::domain::AttachmentMeta& attachment) {
    call([&](Worker& worker) { worker.updateAttachment(peer_key, id, attachment); });
}

std::uint64_t SqliteMessageRepository::messageIdForTransfer(
    const QString& peer_key, std::uint32_t transfer_id) const {
    return call([&](Worker& worker) {
        return worker.messageIdForTransfer(peer_key, transfer_id);
    });
}

void SqliteMessageRepository::markConversationSeen(const QString& peer_key) {
    call([&](Worker& worker) { worker.markConversationSeen(peer_key); });
}

}  // namespace fennec::host