#include "fennec/favicon/favicon_service.h"

#include <QDateTime>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <utility>

#include "fennec/favicon/favicon_url.h"

namespace fennec::favicon {
namespace {

constexpr int kMaxConcurrent = 4;
constexpr int kMaxQueue = 64;
constexpr qint64 kMaxImageBytes = 512 * 1024;
constexpr qint64 kMaxHomepageBytes = 128 * 1024;
constexpr int kTimeoutMs = 5000;
constexpr int kCacheTtlDays = 30;
constexpr int kMaxCacheEntries = 512;
constexpr qint64 kMaxCacheBytes = 4 * 1024 * 1024;
constexpr int kNegativeMs = 15 * 60 * 1000;

qint64 now_ms() {
    return QDateTime::currentMSecsSinceEpoch();
}

QNetworkRequest make_request(const QUrl& url, bool homepage) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(3);
    request.setTransferTimeout(kTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("FennecTools-Agent-Favicon/1.0"));
    request.setRawHeader(
        "Accept", homepage
                      ? "text/html,application/xhtml+xml;q=0.9,*/*;q=0.1"
                      : "image/avif,image/webp,image/png,image/svg+xml,"
                        "image/*;q=0.9,*/*;q=0.1");
    return request;
}

}  // namespace

FaviconService::FaviconService(QString cache_dir, QObject* parent)
    : QObject(parent),
      cache_(std::move(cache_dir)),
      network_(this) {
    // Keep startup snappy: pruning hundreds of tiny files is not urgent.
    QTimer::singleShot(0, this, [this]() {
        cache_.cleanup(kMaxCacheEntries, kMaxCacheBytes, kCacheTtlDays);
    });
}

FaviconService::~FaviconService() {
    generation_++;
    const QSet<QNetworkReply*> replies = replies_;
    replies_.clear();
    for (QNetworkReply* reply : replies) {
        if (reply != nullptr) reply->abort();
    }
    queue_.clear();
    waiters_.clear();
    fetches_.clear();
}

QByteArray FaviconService::cached_png(const QUrl& page_url) const {
    const QString key = cache_key(page_url);
    if (key.isEmpty()) return {};
    const auto memory = memory_.constFind(key);
    if (memory != memory_.constEnd()) return memory.value();
    const QByteArray png = cache_.load(key);
    if (!png.isEmpty()) memory_.insert(key, png);
    return png;
}

void FaviconService::request(const QUrl& page_url, QObject* context,
                             std::function<void(const QByteArray&)> callback) {
    if (!callback) return;
    const QString key = cache_key(page_url);
    if (key.isEmpty()) {
        fail_queued(page_url, context, std::move(callback));
        return;
    }

    const QByteArray cached = cached_png(page_url);
    if (!cached.isEmpty()) {
        deliver_one(context, std::move(callback), cached);
        // Show the stale icon immediately, then refresh it in the background.
        if (!cache_.is_fresh(key, kCacheTtlDays) &&
            !active_keys_.contains(key) && !queued_keys_.contains(key) &&
            queue_.size() < kMaxQueue) {
            queued_keys_.insert(key);
            queue_.enqueue(QueuedFetch{key, page_url, generation_});
            pump();
        }
        return;
    }

    if (is_negative(key)) {
        fail_queued(page_url, context, std::move(callback));
        return;
    }

    if (waiters_.contains(key) || active_keys_.contains(key) ||
        queued_keys_.contains(key)) {
        waiters_[key].push_back(Waiter{context, std::move(callback)});
        return;
    }

    if (queue_.size() >= kMaxQueue) {
        fail_queued(page_url, context, std::move(callback));
        return;
    }

    waiters_[key].push_back(Waiter{context, std::move(callback)});
    queued_keys_.insert(key);
    queue_.enqueue(QueuedFetch{key, page_url, generation_});
    pump();
}

fennec::addon::FaviconStats FaviconService::stats() const {
    return cache_.stats();
}

void FaviconService::clear_cache() {
    ++generation_;
    const QSet<QNetworkReply*> replies = replies_;
    replies_.clear();
    for (QNetworkReply* reply : replies) {
        if (reply != nullptr) reply->abort();
    }

    queue_.clear();
    queued_keys_.clear();
    active_keys_.clear();
    fetches_.clear();
    active_count_ = 0;
    memory_.clear();
    cache_.clear();

    QHash<QString, QVector<Waiter>> old_waiters;
    old_waiters.swap(waiters_);
    for (auto it = old_waiters.constBegin(); it != old_waiters.constEnd(); ++it) {
        for (const Waiter& waiter : it.value()) {
            deliver_one(waiter.context, waiter.callback, {});
        }
    }
    failed_until_ms_.clear();
}

void FaviconService::pump() {
    while (active_count_ < kMaxConcurrent && !queue_.isEmpty()) {
        const QueuedFetch item = queue_.dequeue();
        queued_keys_.remove(item.key);
        if (item.generation != generation_) continue;

        active_keys_.insert(item.key);
        ++active_count_;
        fetches_.insert(item.key,
                        Fetch{item.key, item.page_url, 0, {}, 0,
                              item.generation});
        start_direct(item.key);
    }
}

void FaviconService::start_direct(const QString& key) {
    const auto it = fetches_.constFind(key);
    if (it == fetches_.constEnd()) return;
    const QUrl direct = direct_favicon_url(it->page_url);
    if (!direct.isValid()) {
        finish_failure(key);
        return;
    }
    send_request(key, direct, 0, kMaxImageBytes);
}

void FaviconService::start_homepage(const QString& key) {
    auto it = fetches_.find(key);
    if (it == fetches_.end()) return;
    it->stage = 1;
    const QUrl homepage = site_root_url(it->page_url);
    if (!homepage.isValid()) {
        finish_failure(key);
        return;
    }
    send_request(key, homepage, 1, kMaxHomepageBytes);
}

void FaviconService::start_candidate(const QString& key) {
    auto it = fetches_.find(key);
    if (it == fetches_.end()) return;
    it->stage = 2;
    if (it->candidate_index < 0 ||
        it->candidate_index >= static_cast<int>(it->candidates.size())) {
        finish_failure(key);
        return;
    }
    const QUrl candidate = QUrl(it->candidates.at(it->candidate_index));
    if (!candidate.isValid()) {
        finish_failure(key);
        return;
    }
    send_request(key, candidate, 2, kMaxImageBytes);
}

void FaviconService::send_request(const QString& key, const QUrl& url, int stage,
                                  qint64 max_bytes) {
    if (url.scheme() != QStringLiteral("http") &&
        url.scheme() != QStringLiteral("https")) {
        finish_failure(key);
        return;
    }

    QNetworkReply* reply = network_.get(make_request(url, stage == 1));
    reply->setProperty("favicon_key", key);
    reply->setProperty("favicon_stage", stage);
    reply->setProperty("favicon_gen",
                       QVariant::fromValue<qulonglong>(generation_));
    replies_.insert(reply);
    connect(reply, &QNetworkReply::downloadProgress, this,
            [reply, max_bytes](qint64 received, qint64 total) {
                if (received > max_bytes || total > max_bytes) reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]() { on_reply_finished(reply); });
}

void FaviconService::on_reply_finished(QNetworkReply* reply) {
    if (reply == nullptr) return;
    replies_.remove(reply);

    const QString key = reply->property("favicon_key").toString();
    const int stage = reply->property("favicon_stage").toInt();
    const quint64 generation =
        reply->property("favicon_gen").value<qulonglong>();
    if (key.isEmpty() || generation != generation_) {
        reply->deleteLater();
        return;
    }

    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool ok = reply->error() == QNetworkReply::NoError &&
                    status >= 200 && status < 300;
    const QByteArray data = reply->readAll();

    if (stage == 0) {
        if (ok && data.size() <= kMaxImageBytes) {
            const QByteArray png = normalize_favicon_png(data);
            if (!png.isEmpty()) {
                finish_success(key, png);
                reply->deleteLater();
                return;
            }
        }
        start_homepage(key);
        reply->deleteLater();
        return;
    }

    if (stage == 1) {
        // A homepage larger than the cap is deliberately truncated by abort().
        // Parsing the partial body is still useful because icon links live in
        // <head>, which is almost always within the first 128 KiB.
        if (!data.isEmpty()) {
            const QStringList candidates =
                parse_icon_links(data, reply->url(), 4);
            auto it = fetches_.find(key);
            if (!candidates.isEmpty() && it != fetches_.end()) {
                it->stage = 2;
                it->candidates = candidates;
                it->candidate_index = 0;
                reply->deleteLater();
                start_candidate(key);
                return;
            }
        }
        finish_failure(key);
        reply->deleteLater();
        return;
    }

    if (stage == 2) {
        if (ok && data.size() <= kMaxImageBytes) {
            const QByteArray png = normalize_favicon_png(data);
            if (!png.isEmpty()) {
                finish_success(key, png);
                reply->deleteLater();
                return;
            }
        }
        auto it = fetches_.find(key);
        if (it != fetches_.end()) {
            ++it->candidate_index;
            reply->deleteLater();
            start_candidate(key);
            return;
        }
        finish_failure(key);
        reply->deleteLater();
        return;
    }

    finish_failure(key);
    reply->deleteLater();
}

void FaviconService::finish_success(const QString& key, const QByteArray& png) {
    memory_.insert(key, png);
    (void)cache_.store(key, png);
    failed_until_ms_.remove(key);
    if (fetches_.remove(key)) {
        active_keys_.remove(key);
        if (active_count_ > 0) --active_count_;
    }
    deliver(key, png);
    pump();
}

void FaviconService::finish_failure(const QString& key) {
    failed_until_ms_.insert(key, now_ms() + kNegativeMs);
    if (fetches_.remove(key)) {
        active_keys_.remove(key);
        if (active_count_ > 0) --active_count_;
    }
    deliver(key, {});
    pump();
}

void FaviconService::deliver(const QString& key, const QByteArray& png) {
    const auto it = waiters_.find(key);
    if (it == waiters_.end()) return;
    const QVector<Waiter> waiters = it.value();
    waiters_.erase(it);
    for (const Waiter& waiter : waiters) {
        deliver_one(waiter.context, waiter.callback, png);
    }
}

void FaviconService::deliver_one(
    QObject* context, std::function<void(const QByteArray&)> callback,
    const QByteArray& png) {
    if (!callback || context == nullptr) return;
    QPointer<QObject> guard(context);
    QTimer::singleShot(0, context,
                       [guard, callback = std::move(callback), png]() mutable {
                           if (guard) callback(png);
                       });
}

void FaviconService::fail_queued(
    const QUrl& page_url, QObject* context,
    std::function<void(const QByteArray&)> callback) {
    Q_UNUSED(page_url);
    deliver_one(context, std::move(callback), {});
}

bool FaviconService::is_negative(const QString& key) const {
    const auto it = failed_until_ms_.constFind(key);
    return it != failed_until_ms_.constEnd() && now_ms() < it.value();
}

}  // namespace fennec::favicon