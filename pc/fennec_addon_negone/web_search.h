// Web search / URL helpers shared by the negative-one search widget and tests.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

namespace fennec::negone {

enum class WebSearchEngine {
    Google,
    Baidu,
    Bing,
    Custom,
};

struct WebSiteEntry {
    QString name;
    QString url;
};

inline constexpr int kWebSearchMaxSites = 6;
inline constexpr int kWebSearchMaxHistory = 8;

[[nodiscard]] WebSearchEngine web_search_engine_from_value(const QString& value);
[[nodiscard]] QString web_search_engine_value(WebSearchEngine engine);
[[nodiscard]] QString web_search_engine_template(WebSearchEngine engine);
[[nodiscard]] bool web_search_engine_supports_suggestions(WebSearchEngine engine);
// Built-in engine suggestion endpoint; custom/empty/oversized queries return
// an invalid QUrl.
[[nodiscard]] QUrl web_search_suggestion_url(WebSearchEngine engine,
                                             const QString& query);
// Parses the response format of the corresponding built-in engine. Invalid,
// unrelated or overlong payloads return an empty list; results are trimmed,
// deduplicated and capped at 10 entries.
[[nodiscard]] QStringList parse_web_search_suggestions(
    WebSearchEngine engine, const QByteArray& payload);
[[nodiscard]] bool valid_web_search_template(const QString& value);
[[nodiscard]] QString build_web_search_url(WebSearchEngine engine,
                                           const QString& custom_template,
                                           const QString& query);

// Returns the URL to open. Empty input returns an empty string; malformed or
// non-http(s) input is treated as a search term.
[[nodiscard]] QString resolve_web_search_input(const QString& input,
                                               WebSearchEngine engine,
                                               const QString& custom_template);
// True when the input itself is a URL/host (not a search term), useful for
// deciding whether a custom-search-template warning applies.
[[nodiscard]] bool is_direct_web_input(const QString& input);
[[nodiscard]] bool is_safe_web_url(const QUrl& url);

// Each non-empty line is "name|url" or just "url". Invalid/non-http(s) entries
// are dropped; the result is capped at max_count.
[[nodiscard]] QVector<WebSiteEntry> parse_web_site_entries(
    const QString& text, int max_count = kWebSearchMaxSites);
[[nodiscard]] QString web_search_default_sites_text();

// Extracts the executable from a Windows shell/open/command value, e.g.
//   "C:\Program Files\Google\Chrome\Application\chrome.exe" -- "%1"
// -> C:\Program Files\Google\Chrome\Application\chrome.exe
[[nodiscard]] QString browser_exe_from_command(const QString& command);

// Small local-only recent-input store. The path is normally the add-on data
// directory; an empty path keeps the list in memory without touching disk.
class WebSearchHistory {
public:
    explicit WebSearchHistory(QString path = {}, int limit = kWebSearchMaxHistory);

    void set_path(QString path);
    [[nodiscard]] const QString& path() const { return path_; }

    void load();
    void add(const QString& entry);
    void clear();
    [[nodiscard]] bool save(QString* error = nullptr) const;
    [[nodiscard]] const QVector<QString>& entries() const { return entries_; }

private:
    void trim_to_limit();

    QString path_;
    int limit_ = kWebSearchMaxHistory;
    QVector<QString> entries_;
};

}  // namespace fennec::negone