#include "web_search.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <QUrlQuery>

#include <algorithm>
#include <utility>

namespace fennec::negone {
namespace {

constexpr const char* kGoogleTemplate = "https://www.google.com/search?q=%s";
constexpr const char* kBaiduTemplate = "https://www.baidu.com/s?wd=%s";
constexpr const char* kBingTemplate = "https://www.bing.com/search?q=%s";
constexpr int kMaxSuggestions = 10;
constexpr int kMaxSuggestionQueryLength = 200;

QStringList clean_suggestions(const QStringList& raw) {
    QStringList result;
    QSet<QString> seen;
    for (const QString& value : raw) {
        const QString item = value.trimmed();
        if (item.isEmpty() || item.size() > kMaxSuggestionQueryLength) continue;
        if (seen.contains(item)) continue;
        seen.insert(item);
        result.push_back(item);
        if (result.size() >= kMaxSuggestions) break;
    }
    return result;
}

QStringList string_array(const QJsonArray& array) {
    QStringList result;
    for (const QJsonValue& value : array) {
        if (value.isString()) result.push_back(value.toString());
    }
    return result;
}

QStringList parse_google_payload(const QJsonDocument& document) {
    if (!document.isArray()) return {};
    const QJsonArray root = document.array();
    if (root.size() < 2 || !root.at(1).isArray()) return {};
    return string_array(root.at(1).toArray());
}

QStringList parse_bing_payload(const QJsonDocument& document) {
    if (document.isArray()) return parse_google_payload(document);
    if (!document.isObject()) return {};

    const QJsonObject as = document.object().value(QStringLiteral("AS")).toObject();
    const QJsonArray results = as.value(QStringLiteral("Results")).toArray();
    QStringList raw;
    for (const QJsonValue& result_value : results) {
        const QJsonObject result = result_value.toObject();
        const QJsonArray suggests = result.value(QStringLiteral("Suggests")).toArray();
        for (const QJsonValue& suggest_value : suggests) {
            const QString text =
                suggest_value.toObject().value(QStringLiteral("Txt")).toString();
            if (!text.isEmpty()) raw.push_back(text);
        }
    }
    return raw;
}

QStringList suggestions_from_baidu_object(const QJsonObject& object) {
    QStringList raw;
    const QJsonArray grouped = object.value(QStringLiteral("g")).toArray();
    for (const QJsonValue& value : grouped) {
        const QString text = value.toObject().value(QStringLiteral("q")).toString();
        if (!text.isEmpty()) raw.push_back(text);
    }
    if (!raw.isEmpty()) return raw;
    return string_array(object.value(QStringLiteral("s")).toArray());
}

QStringList parse_baidu_payload(const QByteArray& payload) {
    QJsonParseError error{};
    QJsonDocument document = QJsonDocument::fromJson(payload, &error);
    if (document.isObject()) {
        const QStringList raw = suggestions_from_baidu_object(document.object());
        if (!raw.isEmpty()) return raw;
    }

    // suggestion.baidu.com wraps an object in a JSONP callback; the object may
    // use unquoted keys. Extract the object first, then fall back to the `s`
    // array, which is plain JSON in both Baidu response formats.
    const QByteArray trimmed = payload.trimmed();
    const int object_start = trimmed.indexOf('{');
    const int object_end = trimmed.lastIndexOf('}');
    if (object_start >= 0 && object_end > object_start) {
        document = QJsonDocument::fromJson(
            trimmed.mid(object_start, object_end - object_start + 1), &error);
        if (document.isObject()) {
            const QStringList raw = suggestions_from_baidu_object(document.object());
            if (!raw.isEmpty()) return raw;
        }
    }

    static const QRegularExpression s_array(
        QStringLiteral(R"(\bs\s*:\s*(\[[^\]]*\]))"));
    const QRegularExpressionMatch match =
        s_array.match(QString::fromUtf8(trimmed));
    if (match.hasMatch()) {
        document = QJsonDocument::fromJson(match.captured(1).toUtf8(), &error);
        if (document.isArray()) return string_array(document.array());
    }
    return {};
}

bool starts_with_http(const QString& value) {
    return value.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive) ||
           value.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive);
}

bool valid_ipv4_host(const QString& host) {
    static const QRegularExpression pattern(
        QStringLiteral(R"(^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$)"));
    const auto match = pattern.match(host);
    if (!match.hasMatch()) return false;
    for (int i = 1; i <= 4; ++i) {
        if (match.captured(i).toInt() > 255) return false;
    }
    return true;
}

bool looks_like_host(const QString& value) {
    if (value.contains(QLatin1Char(' ')) || value.contains(QLatin1Char('\t'))) {
        return false;
    }
    QUrl candidate(QStringLiteral("https://") + value, QUrl::TolerantMode);
    if (!candidate.isValid() || candidate.host().isEmpty()) return false;
    const QString host = candidate.host().toLower();
    if (host == QStringLiteral("localhost")) return true;
    // QUrl normalizes a bare number such as "123" to 0.0.0.123; only treat
    // strings that were actually dotted IPv4 literals as direct hosts.
    if (value.count(QLatin1Char('.')) == 3 && valid_ipv4_host(host)) return true;

    static const QRegularExpression domain(
        QStringLiteral(R"(^(?:[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?\.)+)"
                       R"([A-Za-z]{2,63}$)"));
    return domain.match(host).hasMatch();
}

}  // namespace

WebSearchEngine web_search_engine_from_value(const QString& value) {
    const QString normalized = value.trimmed();
    if (normalized.compare(QStringLiteral("百度"), Qt::CaseInsensitive) == 0 ||
        normalized.compare(QStringLiteral("baidu"), Qt::CaseInsensitive) == 0) {
        return WebSearchEngine::Baidu;
    }
    if (normalized.compare(QStringLiteral("Bing"), Qt::CaseInsensitive) == 0 ||
        normalized.compare(QStringLiteral("bing"), Qt::CaseInsensitive) == 0) {
        return WebSearchEngine::Bing;
    }
    if (normalized.compare(QStringLiteral("自定义"), Qt::CaseInsensitive) == 0 ||
        normalized.compare(QStringLiteral("custom"), Qt::CaseInsensitive) == 0) {
        return WebSearchEngine::Custom;
    }
    return WebSearchEngine::Google;
}

QString web_search_engine_value(WebSearchEngine engine) {
    switch (engine) {
        case WebSearchEngine::Baidu:
            return QStringLiteral("百度");
        case WebSearchEngine::Bing:
            return QStringLiteral("Bing");
        case WebSearchEngine::Custom:
            return QStringLiteral("自定义");
        case WebSearchEngine::Google:
        default:
            return QStringLiteral("Google");
    }
}

QString web_search_engine_template(WebSearchEngine engine) {
    switch (engine) {
        case WebSearchEngine::Baidu:
            return QString::fromLatin1(kBaiduTemplate);
        case WebSearchEngine::Bing:
            return QString::fromLatin1(kBingTemplate);
        case WebSearchEngine::Custom:
        case WebSearchEngine::Google:
        default:
            return QString::fromLatin1(kGoogleTemplate);
    }
}

bool web_search_engine_supports_suggestions(WebSearchEngine engine) {
    return engine == WebSearchEngine::Google || engine == WebSearchEngine::Baidu ||
           engine == WebSearchEngine::Bing;
}

QUrl web_search_suggestion_url(WebSearchEngine engine, const QString& query) {
    const QString text = query.trimmed();
    if (!web_search_engine_supports_suggestions(engine) || text.isEmpty() ||
        text.size() > kMaxSuggestionQueryLength) {
        return {};
    }

    QUrl url;
    url.setScheme(QStringLiteral("https"));
    QUrlQuery parameters;
    switch (engine) {
        case WebSearchEngine::Baidu:
            url.setHost(QStringLiteral("www.baidu.com"));
            url.setPath(QStringLiteral("/sugrec"));
            parameters.addQueryItem(QStringLiteral("prod"), QStringLiteral("pc"));
            parameters.addQueryItem(QStringLiteral("wd"), text);
            parameters.addQueryItem(QStringLiteral("ie"), QStringLiteral("utf-8"));
            break;
        case WebSearchEngine::Bing:
            url.setHost(QStringLiteral("api.bing.com"));
            url.setPath(QStringLiteral("/qsonhs.aspx"));
            parameters.addQueryItem(QStringLiteral("type"), QStringLiteral("cb"));
            parameters.addQueryItem(QStringLiteral("q"), text);
            break;
        case WebSearchEngine::Google:
        default:
            url.setHost(QStringLiteral("suggestqueries.google.com"));
            url.setPath(QStringLiteral("/complete/search"));
            parameters.addQueryItem(QStringLiteral("client"),
                                    QStringLiteral("firefox"));
            parameters.addQueryItem(QStringLiteral("q"), text);
            break;
    }
    url.setQuery(parameters);
    return url;
}

QStringList parse_web_search_suggestions(WebSearchEngine engine,
                                         const QByteArray& payload) {
    if (payload.isEmpty() || payload.size() > 256 * 1024 ||
        !web_search_engine_supports_suggestions(engine)) {
        return {};
    }

    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(payload, &error);
    switch (engine) {
        case WebSearchEngine::Baidu:
            return clean_suggestions(parse_baidu_payload(payload));
        case WebSearchEngine::Bing:
            return clean_suggestions(parse_bing_payload(document));
        case WebSearchEngine::Google:
            return clean_suggestions(parse_google_payload(document));
        case WebSearchEngine::Custom:
        default:
            return {};
    }
}

bool valid_web_search_template(const QString& value) {
    const QString template_value = value.trimmed();
    if (!starts_with_http(template_value) ||
        !template_value.contains(QStringLiteral("%s"))) {
        return false;
    }
    QString probe = template_value;
    probe.replace(QStringLiteral("%s"), QStringLiteral("test"));
    return is_safe_web_url(QUrl(probe, QUrl::TolerantMode));
}

QString build_web_search_url(WebSearchEngine engine, const QString& custom_template,
                             const QString& query) {
    const QString text = query.trimmed();
    if (text.isEmpty()) return {};

    QString template_value = web_search_engine_template(engine);
    if (engine == WebSearchEngine::Custom) {
        if (valid_web_search_template(custom_template)) {
            template_value = custom_template.trimmed();
        } else {
            template_value = QString::fromLatin1(kGoogleTemplate);
        }
    }
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(text));
    QString result = template_value;
    result.replace(QStringLiteral("%s"), encoded);
    if (!is_safe_web_url(QUrl(result, QUrl::TolerantMode))) {
        result = QString::fromLatin1(kGoogleTemplate);
        result.replace(QStringLiteral("%s"), encoded);
    }
    return result;
}

bool is_safe_web_url(const QUrl& url) {
    if (!url.isValid() || url.host().isEmpty()) return false;
    const QString scheme = url.scheme().toLower();
    return scheme == QStringLiteral("http") || scheme == QStringLiteral("https");
}

bool is_direct_web_input(const QString& input) {
    const QString text = input.trimmed();
    if (text.isEmpty()) return false;
    if (starts_with_http(text)) {
        return is_safe_web_url(QUrl(text, QUrl::TolerantMode));
    }
    if (looks_like_host(text)) {
        return is_safe_web_url(QUrl(QStringLiteral("https://") + text,
                                    QUrl::TolerantMode));
    }
    return false;
}

QString resolve_web_search_input(const QString& input, WebSearchEngine engine,
                                 const QString& custom_template) {
    const QString text = input.trimmed();
    if (text.isEmpty()) return {};

    if (starts_with_http(text)) {
        const QUrl url(text, QUrl::TolerantMode);
        if (is_safe_web_url(url)) return url.toString(QUrl::FullyEncoded);
        return build_web_search_url(engine, custom_template, text);
    }

    // A bare host (including host:port) is more common than a custom scheme
    // here, so test the host form before rejecting any "word:" prefix.
    if (looks_like_host(text)) {
        const QUrl url(QStringLiteral("https://") + text, QUrl::TolerantMode);
        if (is_safe_web_url(url)) return url.toString(QUrl::FullyEncoded);
    }

    // ftp://, file://, javascript: and similar values never reach ShellExecute;
    // they deliberately fall through to the search engine.
    return build_web_search_url(engine, custom_template, text);
}

QVector<WebSiteEntry> parse_web_site_entries(const QString& text, int max_count) {
    QVector<WebSiteEntry> result;
    if (max_count <= 0) return result;

    QStringList lines = text.split(QRegularExpression(QStringLiteral("[\r\n]+")),
                                   Qt::SkipEmptyParts);
    QSet<QString> seen;
    for (const auto& raw_line : lines) {
        const QString line = raw_line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;

        const int separator = line.indexOf(QLatin1Char('|'));
        QString name = separator >= 0 ? line.left(separator).trimmed() : QString();
        QString url_text = separator >= 0 ? line.mid(separator + 1).trimmed() : line;
        if (url_text.isEmpty()) continue;

        const QUrl url(url_text, QUrl::TolerantMode);
        if (!is_safe_web_url(url)) continue;
        const QString normalized = url.toString(QUrl::FullyEncoded);
        if (seen.contains(normalized)) continue;
        seen.insert(normalized);

        if (name.isEmpty()) {
            name = url.host();
            if (name.startsWith(QStringLiteral("www."), Qt::CaseInsensitive)) {
                name.remove(0, 4);
            }
        }
        if (name.isEmpty()) name = normalized;

        WebSiteEntry entry;
        entry.name = name;
        entry.url = normalized;
        result.push_back(std::move(entry));
        if (result.size() >= max_count) break;
    }
    return result;
}

QString web_search_default_sites_text() {
    return QStringLiteral(
        "GitHub|https://github.com\n"
        "Bilibili|https://www.bilibili.com\n"
        "知乎|https://www.zhihu.com\n"
        "百度|https://www.baidu.com\n"
        "Bing|https://www.bing.com\n"
        "YouTube|https://www.youtube.com");
}

QString browser_exe_from_command(const QString& command) {
    const QString value = command.trimmed();
    if (value.isEmpty()) return {};

    if (value.startsWith(QLatin1Char('"'))) {
        const int end = value.indexOf(QLatin1Char('"'), 1);
        if (end > 1) return value.mid(1, end - 1).trimmed();
    }

    const int exe_pos = value.indexOf(QStringLiteral(".exe"), 0, Qt::CaseInsensitive);
    if (exe_pos >= 0) {
        QString candidate = value.left(exe_pos + 4).trimmed();
        if (candidate.startsWith(QLatin1Char('"'))) candidate.remove(0, 1);
        return candidate;
    }

    const int space = value.indexOf(QRegularExpression(QStringLiteral("\\s")));
    QString candidate = space >= 0 ? value.left(space) : value;
    candidate = candidate.trimmed();
    if (candidate.startsWith(QLatin1Char('"'))) candidate.remove(0, 1);
    if (candidate.endsWith(QLatin1Char('"'))) candidate.chop(1);
    return candidate;
}

WebSearchHistory::WebSearchHistory(QString path, int limit)
    : path_(std::move(path)), limit_(std::max(1, limit)) {}

void WebSearchHistory::set_path(QString path) { path_ = std::move(path); }

void WebSearchHistory::load() {
    entries_.clear();
    if (path_.isEmpty()) return;
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    QJsonArray items;
    if (document.isArray()) {
        items = document.array();
    } else if (document.isObject()) {
        items = document.object().value(QStringLiteral("items")).toArray();
    }
    for (const auto& value : items) {
        const QString entry = value.toString().trimmed();
        if (entry.isEmpty() || entries_.contains(entry)) continue;
        entries_.push_back(entry);
        if (entries_.size() >= limit_) break;
    }
}

void WebSearchHistory::add(const QString& entry) {
    const QString text = entry.trimmed();
    if (text.isEmpty()) return;
    entries_.removeAll(text);
    entries_.prepend(text);
    trim_to_limit();
    static_cast<void>(save());
}

void WebSearchHistory::clear() {
    entries_.clear();
    if (!path_.isEmpty()) QFile::remove(path_);
}

bool WebSearchHistory::save(QString* error) const {
    if (error != nullptr) error->clear();
    if (path_.isEmpty()) return true;
    const QFileInfo info(path_);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error != nullptr) *error = QStringLiteral("无法创建搜索历史目录");
        return false;
    }
    QJsonArray items;
    for (const auto& entry : entries_) items.append(entry);
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("items"), items);

    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    return true;
}

void WebSearchHistory::trim_to_limit() {
    while (entries_.size() > limit_) entries_.removeLast();
}

}  // namespace fennec::negone