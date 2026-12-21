// Small, GUI-thread-only on-disk cache for normalized 64x64 favicon PNGs.
#pragma once

#include <QByteArray>
#include <QString>

#include "fennec/addon/addon_api.h"

namespace fennec::favicon {

class FaviconCache final {
public:
    explicit FaviconCache(QString directory);

    [[nodiscard]] QByteArray load(const QString& cache_key) const;
    [[nodiscard]] bool store(const QString& cache_key, const QByteArray& png);
    [[nodiscard]] bool remove(const QString& cache_key);
    void clear();

    [[nodiscard]] bool is_fresh(const QString& cache_key, int ttl_days) const;
    [[nodiscard]] fennec::addon::FaviconStats stats() const;

    // Removes expired entries first, then the oldest entries until both limits
    // are satisfied. Called once after startup; safe to call repeatedly.
    void cleanup(int max_entries, qint64 max_bytes, int max_age_days);

    [[nodiscard]] const QString& directory() const { return directory_; }

private:
    [[nodiscard]] QString file_path(const QString& cache_key) const;

    QString directory_;
};

}  // namespace fennec::favicon