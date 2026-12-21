#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrlQuery>

#include "web_search.h"

using namespace fennec::negone;

TEST_CASE("web search: resolves URLs and search terms") {
    const QString google = web_search_engine_template(WebSearchEngine::Google);
    CHECK(resolve_web_search_input(QStringLiteral("https://example.com/a"), 
                                   WebSearchEngine::Google, {}) ==
          QStringLiteral("https://example.com/a"));
    CHECK(resolve_web_search_input(QStringLiteral("example.com"), WebSearchEngine::Google, {})
              .startsWith(QStringLiteral("https://example.com")));
    CHECK(resolve_web_search_input(QStringLiteral("www.example.com/path"),
                                   WebSearchEngine::Google, {})
              .startsWith(QStringLiteral("https://www.example.com/path")));
    CHECK(resolve_web_search_input(QStringLiteral("localhost:8080"),
                                   WebSearchEngine::Google, {})
              .startsWith(QStringLiteral("https://localhost:8080")));
    CHECK(resolve_web_search_input(QStringLiteral("192.168.1.20"),
                                   WebSearchEngine::Google, {})
              .startsWith(QStringLiteral("https://192.168.1.20")));
    CHECK(resolve_web_search_input(QString(), WebSearchEngine::Google, {}).isEmpty());
    // A bare number must not be normalized into 0.0.0.123 and opened directly.
    const QString numeric = resolve_web_search_input(QStringLiteral("123"),
                                                     WebSearchEngine::Google, {});
    CHECK(numeric.startsWith(QStringLiteral("https://www.google.com/search?q=")));

    const QString query = resolve_web_search_input(QStringLiteral("hello world"),
                                                   WebSearchEngine::Google, {});
    CHECK(query.startsWith(QStringLiteral("https://www.google.com/search?q=")));
    CHECK(query.contains(QStringLiteral("hello%20world")));

    // Non-http(s) schemes must not be handed to the browser directly.
    for (const QString& unsafe :
         {QStringLiteral("file:///C:/Windows/win.ini"),
          QStringLiteral("javascript:alert(1)"), QStringLiteral("ftp://example.com/file"),
          QStringLiteral("data:text/plain,hello")}) {
        const QString resolved = resolve_web_search_input(unsafe, WebSearchEngine::Google, {});
        CHECK(resolved.startsWith(QStringLiteral("https://www.google.com/search?q=")));
        CHECK_FALSE(resolved.startsWith(QStringLiteral("file:")));
        CHECK_FALSE(resolved.startsWith(QStringLiteral("javascript:")));
    }

    const QString chinese = resolve_web_search_input(QStringLiteral("你好 世界"),
                                                     WebSearchEngine::Google, {});
    CHECK(chinese.contains(QStringLiteral("%E4%BD%A0%E5%A5%BD%20%E4%B8%96%E7%95%8C")));
    CHECK(google.contains(QStringLiteral("%s")));

    CHECK(is_direct_web_input(QStringLiteral("example.com")));
    CHECK(is_direct_web_input(QStringLiteral("https://example.com")));
    CHECK(is_direct_web_input(QStringLiteral("localhost:8080")));
    CHECK_FALSE(is_direct_web_input(QStringLiteral("hello world")));
    CHECK_FALSE(is_direct_web_input(QStringLiteral("123")));
    CHECK_FALSE(is_direct_web_input(QStringLiteral("ftp://example.com")));
}

TEST_CASE("web search: engine templates and custom fallback") {
    const QString query = QStringLiteral("simple touch");
    CHECK(build_web_search_url(WebSearchEngine::Google, {}, query)
              .startsWith(QStringLiteral("https://www.google.com/search?q=simple%20touch")));
    CHECK(build_web_search_url(WebSearchEngine::Baidu, {}, query)
              .startsWith(QStringLiteral("https://www.baidu.com/s?wd=simple%20touch")));
    CHECK(build_web_search_url(WebSearchEngine::Bing, {}, query)
              .startsWith(QStringLiteral("https://www.bing.com/search?q=simple%20touch")));
    CHECK(valid_web_search_template(
        QStringLiteral("https://search.example.com/find?q=%s")));
    CHECK(build_web_search_url(
              WebSearchEngine::Custom, QStringLiteral("https://search.example.com/find?q=%s"),
              query) == QStringLiteral("https://search.example.com/find?q=simple%20touch"));
    // A template that is valid with a probe but invalid once a query with a
    // space is substituted must still fall back to a safe built-in URL.
    CHECK(build_web_search_url(
              WebSearchEngine::Custom,
              QStringLiteral("https://%s.example.com/find?q=%s"),
              QStringLiteral("hello world"))
              .startsWith(QStringLiteral("https://www.google.com/search?q=")));

    // Invalid custom templates fall back to Google rather than producing a
    // malformed or unsafe URL.
    for (const QString& bad :
         {QStringLiteral("https://example.com/find"),
          QStringLiteral("ftp://example.com/find?q=%s"),
          QStringLiteral("javascript:alert(%s)"), QString()}) {
        CHECK_FALSE(valid_web_search_template(bad));
        CHECK(build_web_search_url(WebSearchEngine::Custom, bad, query)
                  .startsWith(QStringLiteral("https://www.google.com/search?q=")));
    }
}

TEST_CASE("web search: suggestion endpoints and response parsing") {
    CHECK(web_search_engine_supports_suggestions(WebSearchEngine::Google));
    CHECK(web_search_engine_supports_suggestions(WebSearchEngine::Baidu));
    CHECK(web_search_engine_supports_suggestions(WebSearchEngine::Bing));
    CHECK_FALSE(web_search_engine_supports_suggestions(WebSearchEngine::Custom));
    CHECK_FALSE(web_search_suggestion_url(WebSearchEngine::Custom, QStringLiteral("x"))
                    .isValid());
    CHECK_FALSE(web_search_suggestion_url(WebSearchEngine::Google, QString()).isValid());
    CHECK_FALSE(web_search_suggestion_url(WebSearchEngine::Google,
                                          QString(201, QLatin1Char('a')))
                    .isValid());

    const QString query = QStringLiteral("你好 & hi");
    const QUrl google = web_search_suggestion_url(WebSearchEngine::Google, query);
    CHECK(google.host() == QStringLiteral("suggestqueries.google.com"));
    CHECK(google.path() == QStringLiteral("/complete/search"));
    CHECK(QUrlQuery(google).queryItemValue(QStringLiteral("q"),
                                           QUrl::FullyDecoded) == query);
    CHECK(QUrlQuery(google).queryItemValue(QStringLiteral("client")) ==
          QStringLiteral("firefox"));

    const QUrl baidu = web_search_suggestion_url(WebSearchEngine::Baidu, query);
    CHECK(baidu.host() == QStringLiteral("www.baidu.com"));
    CHECK(QUrlQuery(baidu).queryItemValue(QStringLiteral("wd"),
                                          QUrl::FullyDecoded) == query);

    const QUrl bing = web_search_suggestion_url(WebSearchEngine::Bing, query);
    CHECK(bing.host() == QStringLiteral("api.bing.com"));
    CHECK(QUrlQuery(bing).queryItemValue(QStringLiteral("q"),
                                         QUrl::FullyDecoded) == query);

    const QByteArray google_payload =
        R"(["hello",["hello","hello kitty","hello","","你好"]])";
    CHECK(parse_web_search_suggestions(WebSearchEngine::Google, google_payload) ==
          QStringList{QStringLiteral("hello"), QStringLiteral("hello kitty"),
                      QStringLiteral("你好")});

    const QByteArray baidu_payload =
        R"({"q":"hello","g":[{"q":"hello"},{"q":"hello world"}],"s":["ignored"]})";
    CHECK(parse_web_search_suggestions(WebSearchEngine::Baidu, baidu_payload) ==
          QStringList{QStringLiteral("hello"), QStringLiteral("hello world")});

    const QByteArray baidu_jsonp =
        R"(({q:"hello",p:false,s:["hello","你好","hello"]});)";
    CHECK(parse_web_search_suggestions(WebSearchEngine::Baidu, baidu_jsonp) ==
          QStringList{QStringLiteral("hello"), QStringLiteral("你好")});

    const QByteArray bing_payload =
        R"({"AS":{"Results":[{"Suggests":[{"Txt":"hello"},{"Txt":"hello project"}]},)"
        R"({"Suggests":[{"Txt":"hello world"}]}]}})";
    CHECK(parse_web_search_suggestions(WebSearchEngine::Bing, bing_payload) ==
          QStringList{QStringLiteral("hello"), QStringLiteral("hello project"),
                      QStringLiteral("hello world")});

    CHECK(parse_web_search_suggestions(WebSearchEngine::Google, "not json").isEmpty());
    CHECK(parse_web_search_suggestions(WebSearchEngine::Baidu, "{}").isEmpty());
    CHECK(parse_web_search_suggestions(WebSearchEngine::Bing, "{}").isEmpty());
    CHECK(parse_web_search_suggestions(WebSearchEngine::Custom, google_payload)
              .isEmpty());
}

TEST_CASE("web search: site entry parsing") {
    const QString text = QStringLiteral(
        "GitHub|https://github.com\n"
        "https://www.bilibili.com\n"
        "bad|file:///C:/x\n"
        "ftp|ftp://example.com\n"
        "GitHub|https://github.com\n"
        "知乎 | https://www.zhihu.com\n"
        "example|https://example.com\n"
        "seven|https://seven.example.com\n");
    const auto entries = parse_web_site_entries(text, 6);
    REQUIRE(entries.size() == 5);
    CHECK(entries.at(0).name == QStringLiteral("GitHub"));
    CHECK(entries.at(0).url == QStringLiteral("https://github.com"));
    CHECK(entries.at(1).name == QStringLiteral("bilibili.com"));
    CHECK(entries.at(1).url == QStringLiteral("https://www.bilibili.com"));
    CHECK(entries.at(2).name == QStringLiteral("知乎"));
    CHECK(entries.at(3).url == QStringLiteral("https://example.com"));
    CHECK(entries.at(4).name == QStringLiteral("seven"));

    CHECK(parse_web_site_entries(text, 0).isEmpty());
    CHECK(parse_web_site_entries(QStringLiteral("bad"), 6).isEmpty());
    const auto defaults = parse_web_site_entries(web_search_default_sites_text(), 6);
    CHECK(defaults.size() == 6);
    CHECK(defaults.first().name == QStringLiteral("GitHub"));
}

TEST_CASE("web search: browser command parsing") {
    CHECK(browser_exe_from_command(
              QStringLiteral("\"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe\" "
                             "-- \"%1\"")) ==
          QStringLiteral("C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe"));
    CHECK(browser_exe_from_command(
              QStringLiteral("C:\\Program Files\\Mozilla Firefox\\firefox.exe -osint -url "
                             "\"%1\"")) ==
          QStringLiteral("C:\\Program Files\\Mozilla Firefox\\firefox.exe"));
    CHECK(browser_exe_from_command(QStringLiteral("C:\\Windows\\System32\\msedge.exe %1")) ==
          QStringLiteral("C:\\Windows\\System32\\msedge.exe"));
    CHECK(browser_exe_from_command(QStringLiteral("browser.exe --new-window %1")) ==
          QStringLiteral("browser.exe"));
    CHECK(browser_exe_from_command(QStringLiteral("browser %1")) ==
          QStringLiteral("browser"));
    CHECK(browser_exe_from_command(QString()).isEmpty());
}

TEST_CASE("web search: recent history dedupe, limit and persistence") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString path = QDir(temp.path()).filePath(QStringLiteral("recents.json"));

    WebSearchHistory history(path, 3);
    history.load();
    history.add(QStringLiteral("alpha"));
    history.add(QStringLiteral("beta"));
    history.add(QStringLiteral("alpha"));
    CHECK(history.entries().size() == 2);
    CHECK(history.entries().first() == QStringLiteral("alpha"));
    history.add(QStringLiteral("gamma"));
    history.add(QStringLiteral("delta"));
    REQUIRE(history.entries().size() == 3);
    CHECK(history.entries().first() == QStringLiteral("delta"));
    CHECK(history.entries().last() == QStringLiteral("alpha"));

    WebSearchHistory loaded(path, 8);
    loaded.load();
    REQUIRE(loaded.entries().size() == 3);
    CHECK(loaded.entries().first() == QStringLiteral("delta"));

    loaded.clear();
    CHECK(loaded.entries().isEmpty());
    CHECK_FALSE(QFile::exists(path));
}

TEST_CASE("web search: history tolerates missing and array files") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString path = QDir(temp.path()).filePath(QStringLiteral("recents.json"));
    WebSearchHistory missing(path);
    missing.load();
    CHECK(missing.entries().isEmpty());
    CHECK(missing.save());

    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("[\"one\", \"two\", \"one\", \"\"]");
    file.close();
    WebSearchHistory legacy(path);
    legacy.load();
    REQUIRE(legacy.entries().size() == 2);
    CHECK(legacy.entries().at(0) == QStringLiteral("one"));
    CHECK(legacy.entries().at(1) == QStringLiteral("two"));
}