// SQLite MessageRepository (Qt6::Sql / QSQLITE). The database lives on one dedicated
// worker thread; every public call is a blocking round trip so callers stay simple while
// UI/core threads never execute SQL themselves. Schema version = 1.
#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <QThread>

#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

#include "fennec/domain/messages/message_repository.h"

namespace fennec::host {

class SqliteMessageRepository final : public fennec::domain::MessageRepository {
public:
    explicit SqliteMessageRepository(QString database_path);
    ~SqliteMessageRepository() override;

    SqliteMessageRepository(const SqliteMessageRepository&) = delete;
    SqliteMessageRepository& operator=(const SqliteMessageRepository&) = delete;

    // Opens/creates the database and applies migrations. Safe to call repeatedly.
    bool ensureReady();
    [[nodiscard]] bool isOpen() const;
    [[nodiscard]] QString lastError() const;
    [[nodiscard]] QString databasePath() const { return database_path_; }

    void ensureConversation(const QString& peer_key, const QString& peer_name) override;
    [[nodiscard]] std::optional<fennec::domain::Conversation> conversation(
        const QString& peer_key) const override;
    [[nodiscard]] QVector<fennec::domain::Conversation> conversations() const override;
    [[nodiscard]] bool hasMessage(const QString& peer_key,
                                  std::uint64_t id) const override;
    std::uint64_t appendMessage(const fennec::domain::ChatMessage& message) override;
    [[nodiscard]] std::optional<fennec::domain::ChatMessage> message(
        const QString& peer_key, std::uint64_t id) const override;
    [[nodiscard]] QVector<fennec::domain::ChatMessage> messages(const QString& peer_key,
                                                            std::uint64_t before_local_seq,
                                                            int limit) const override;
    void updateDelivery(const QString& peer_key, std::uint64_t id,
                        fennec::domain::DeliveryState state) override;
    void updateTransfer(const QString& peer_key, std::uint64_t id,
                        fennec::domain::TransferState state) override;
    void updateAttachment(const QString& peer_key, std::uint64_t id,
                          const fennec::domain::AttachmentMeta& attachment) override;
    [[nodiscard]] std::uint64_t messageIdForTransfer(
        const QString& peer_key, std::uint32_t transfer_id) const override;
    void markConversationSeen(const QString& peer_key) override;

private:
    class Worker;

    template <typename Fn>
    auto call(Fn&& fn) const -> decltype(fn(std::declval<Worker&>())) {
        using Result = decltype(fn(std::declval<Worker&>()));
        if (worker_ == nullptr || !thread_.isRunning()) return Result{};
        if (QThread::currentThread() == &thread_) return fn(*worker_);
        if constexpr (std::is_void_v<Result>) {
            QMetaObject::invokeMethod(
                worker_, [&fn, this]() { fn(*worker_); }, Qt::BlockingQueuedConnection);
            return;
        } else {
            std::optional<Result> result;
            QMetaObject::invokeMethod(
                worker_,
                [&fn, &result, this]() {
                    result.emplace(fn(*worker_));
                },
                Qt::BlockingQueuedConnection);
            return result.has_value() ? std::move(*result) : Result{};
        }
    }

    QString database_path_;
    QThread thread_;
    Worker* worker_ = nullptr;
};

}  // namespace fennec::host