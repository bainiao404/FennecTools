#include "fennec/favicon/favicon_url.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <utility>
#include <vector>

namespace fennec::favicon {
namespace {

bool is_web_url(const QUrl& url) {
    const QString scheme = url.scheme().toLower();
    return url.isValid() && !url.host().isEmpty() &&
           (scheme == QStringLiteral("http") || scheme == QStringLiteral("https"));
}

QUrl origin_url(const QUrl& page_url) {
    if (!is_web_url(page_url)) return {};
    QUrl result;
    result.setScheme(page_url.scheme().toLower());
    result.setHost(page_url.host());
    const int port = page_url.port(-1);
    if (port > 0) result.setPort(port);
    return result;
}

struct IconCandidate {
    QUrl url;
    int score = 0;
    int order = 0;
};

int icon_score(const QString& rel, const QString& sizes) {
    int score = 0;
    const QString rel_lower = rel.toLower();
    // Prefer canonical rel=icon assets over apple-touch art (which often has an
    // opaque background/rounded mask). Apple icons are still used when they are
    // the only candidates.
    if (rel_lower.contains(QStringLiteral("apple-touch-icon"))) score += 200;
    if (rel_lower.split(QRegularExpression(QStringLiteral("\\s+")),
                        Qt::SkipEmptyParts)
            .contains(QStringLiteral("shortcut"))) {
        score += 100;
    }

    const QString sizes_lower = sizes.toLower().trimmed();
    if (sizes_lower == QStringLiteral("any")) return score + 100000;
    const QRegularExpression size_re(
        QStringLiteral("(\\d+)\\s*[xX]\\s*(\\d+)"));
    auto it = size_re.globalMatch(sizes_lower);
    int best_area = 0;
    while (it.hasNext()) {
        const auto match = it.next();
        const int width = match.captured(1).toInt();
        const int height = match.captured(2).toInt();
        best_area = std::max(best_area, width * height);
    }
    if (best_area > 0) score += best_area;
    return score;
}

QString attribute_value(const QString& tag, const QString& name) {
    static const QRegularExpression attr_re(
        QStringLiteral(
            "([A-Za-z_:][-A-Za-z0-9_:.]*)\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s\"'=<>`]+))"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = attr_re.globalMatch(tag);
    while (it.hasNext()) {
        const auto match = it.next();
        if (match.captured(1).compare(name, Qt::CaseInsensitive) != 0) continue;
        if (!match.captured(2).isNull() && !match.captured(2).isEmpty()) {
            return match.captured(2);
        }
        if (!match.captured(3).isNull() && !match.captured(3).isEmpty()) {
            return match.captured(3);
        }
        return match.captured(4);
    }
    return {};
}

QByteArray encode_png(const QImage& image) {
    if (image.isNull()) return {};
    QByteArray png;
    QBuffer output(&png);
    if (!output.open(QIODevice::WriteOnly)) return {};
    if (!image.save(&output, "PNG")) return {};
    return png;
}

QImage decode_best_frame(const QByteArray& raw) {
    if (raw.isEmpty() || raw.size() > 1024 * 1024) return {};

    QBuffer input;
    input.setData(raw);
    if (!input.open(QIODevice::ReadOnly)) return {};

    QImageReader reader(&input);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    // Untrusted image data: cap the decoder allocation at 32 MiB and reject
    // absurd source dimensions before the GUI thread does any scaling work.
    reader.setAllocationLimit(32);
    if (!reader.canRead()) return {};

    const QSize source_size = reader.size();
    if (source_size.isValid() &&
        (source_size.width() > 2048 || source_size.height() > 2048)) {
        return {};
    }

    QImage best;
    qint64 best_area = 0;
    const int frames = reader.imageCount();
    if (frames > 1) {
        for (int index = 0; index < frames; ++index) {
            if (!reader.jumpToImage(index)) break;
            const QImage frame = reader.read();
            if (frame.isNull()) continue;
            if (frame.width() > 2048 || frame.height() > 2048) continue;
            const qint64 area = qint64(frame.width()) * frame.height();
            if (area > best_area) {
                best = frame;
                best_area = area;
            }
        }
    } else {
        best = reader.read();
        best_area = best.isNull() ? 0 : qint64(best.width()) * best.height();
    }

    if (best.isNull() || best.width() <= 0 || best.height() <= 0) return {};
    return best;
}

QImage square_canvas(const QImage& source) {
    if (source.isNull()) return {};
    QImage scaled =
        source.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (scaled.isNull()) return {};

    QImage canvas(64, 64, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const int x = (64 - scaled.width()) / 2;
    const int y = (64 - scaled.height()) / 2;
    painter.drawImage(QPoint(x, y), scaled);
    painter.end();
    return canvas;
}

}  // namespace

QString cache_key(const QUrl& page_url) {
    if (!is_web_url(page_url)) return {};
    QString host = page_url.host().toLower();
    while (host.endsWith(QLatin1Char('.'))) host.chop(1);
    if (host.isEmpty()) return {};

    QString key = host;
    const QString scheme = page_url.scheme().toLower();
    const int port = page_url.port(-1);
    const int default_port = scheme == QStringLiteral("https") ? 443 : 80;
    if (port > 0 && port != default_port) {
        key += QLatin1Char(':');
        key += QString::number(port);
    }
    return key;
}

QUrl site_root_url(const QUrl& page_url) {
    QUrl result = origin_url(page_url);
    if (result.isValid()) result.setPath(QStringLiteral("/"));
    return result;
}

QUrl direct_favicon_url(const QUrl& page_url) {
    QUrl result = origin_url(page_url);
    if (!result.isValid()) return {};
    result.setPath(QStringLiteral("/favicon.ico"));
    return result;
}

QStringList parse_icon_links(const QByteArray& html, const QUrl& base_url,
                             int max_results) {
    if (html.isEmpty() || !is_web_url(base_url) || max_results <= 0) {
        return {};
    }
    max_results = std::min(max_results, 16);

    static const QRegularExpression link_re(
        QStringLiteral("<link\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    std::vector<IconCandidate> candidates;
    QSet<QString> seen;
    int order = 0;

    auto it = link_re.globalMatch(QString::fromUtf8(html));
    while (it.hasNext()) {
        const QString tag = it.next().captured(0);
        const QString rel = attribute_value(tag, QStringLiteral("rel"));
        if (rel.isEmpty()) continue;

        const QStringList rel_tokens =
            rel.toLower().split(QRegularExpression(QStringLiteral("\\s+")),
                                Qt::SkipEmptyParts);
        const bool normal_icon = rel_tokens.contains(QStringLiteral("icon"));
        const bool apple_icon =
            rel_tokens.contains(QStringLiteral("apple-touch-icon")) ||
            rel_tokens.contains(QStringLiteral("apple-touch-icon-precomposed"));
        if (!normal_icon && !apple_icon) continue;

        QString href = attribute_value(tag, QStringLiteral("href")).trimmed();
        if (href.isEmpty()) continue;
        href.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        if (href.startsWith(QLatin1Char('#')) ||
            href.startsWith(QStringLiteral("data:"), Qt::CaseInsensitive) ||
            href.startsWith(QStringLiteral("javascript:"), Qt::CaseInsensitive)) {
            continue;
        }

        const QUrl resolved = base_url.resolved(QUrl(href));
        if (!is_web_url(resolved)) continue;
        const QString encoded = resolved.toString(QUrl::FullyEncoded);
        if (seen.contains(encoded)) continue;
        seen.insert(encoded);

        candidates.push_back(IconCandidate{
            resolved,
            icon_score(rel, attribute_value(tag, QStringLiteral("sizes"))),
            order++});
    }

    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const IconCandidate& left, const IconCandidate& right) {
                         if (left.score != right.score) return left.score > right.score;
                         return left.order < right.order;
                     });

    QStringList result;
    const int count =
        std::min(max_results, static_cast<int>(candidates.size()));
    result.reserve(count);
    for (int i = 0; i < count; ++i) {
        result.push_back(candidates[static_cast<size_t>(i)].url.toString(
            QUrl::FullyEncoded));
    }
    return result;
}

QByteArray normalize_favicon_png(const QByteArray& raw) {
    const QImage best = decode_best_frame(raw);
    if (best.isNull()) return {};
    return encode_png(square_canvas(best));
}

}  // namespace fennec::favicon