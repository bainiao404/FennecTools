// Host-owned favicon fetch/cache service. GUI thread only; no UI dependency.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <functional>

#include "fennec/addon/addon_api.h"
#include "fennec/favicon/favicon_cache.h"

namespace fennec::favicon {

class FaviconService final : public QObject, public fennec::addon::IFaviconService {
public:
    explicit FaviconService(QString cache_dir, QObject* parent = nullptr);
    ~FaviconService() override;

    FaviconService(const FaviconService&) = delete;
    FaviconService& operator=(const FaviconService&) = delete;

    [[nodiscard]] QByteArray cached_png(const QUrl& page_url) const override;
    void request(const QUrl& page_url, QObject* context,
                 std::function<void(const QByteArray&)> callback) override;
    [[nodiscard]] fennec::addon::FaviconStats stats() const override;
    void clear_cache() override;

private:
    struct Waiter {
        QPointer<QObject> context;
        std::function<void(const QByteArray&)> callback;
    };

    struct Fetch {
        QString key;
        QUrl page_url;
        int stage = 0;  // 0=direct, 1=homepage, 2=link candidate
        QStringList candidates;
        int candidate_index = 0;
        quint64 generation = 0;
    };

    struct QueuedFetch {
        QString key;
        QUrl page_url;
        quint64 generation = 0;
    };

    void pump();
    void start_direct(const QString& key);
    void start_homepage(const QString& key);
    void start_candidate(const QString& key);
    void send_request(const QString& key, const QUrl& url, int stage,
                      qint64 max_bytes);
    void on_reply_finished(QNetworkReply* reply);
    void finish_success(const QString& key, const QByteArray& png);
    void finish_failure(const QString& key);
    void deliver(const QString& key, const QByteArray& png);
    void deliver_one(QObject* context,
                     std::function<void(const QByteArray&)> callback,
                     const QByteArray& png);
    void fail_queued(const QUrl& page_url, QObject* context,
                     std::function<void(const QByteArray&)> callback);
    [[nodiscard]] bool is_negative(const QString& key) const;

    FaviconCache cache_;
    QNetworkAccessManager network_;
    mutable QHash<QString, QByteArray> memory_;
    QHash<QString, QVector<Waiter>> waiters_;
    QHash<QString, Fetch> fetches_;
    QQueue<QueuedFetch> queue_;
    QSet<QString> active_keys_;
    QSet<QString> queued_keys_;
    QSet<QNetworkReply*> replies_;
    QHash<QString, qint64> failed_until_ms_;
    int active_count_ = 0;
    quint64 generation_ = 0;
};

}  // namespace fennec::favicon