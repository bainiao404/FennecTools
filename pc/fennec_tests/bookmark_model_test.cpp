#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "bookmark_model.h"

using namespace fennec::negone;

TEST_CASE("bookmarks: chromium JSON tree and search") {
    const QByteArray json = R"({
      "version": 1,
      "roots": {
        "bookmark_bar": {
          "type": "folder",
          "name": "Bookmarks bar",
          "children": [
            {"type":"url","name":"Synthetic A","url":"https://example.com/a"},
            {"type":"folder","name":"Tools","children":[
              {"type":"url","name":"Synthetic B","url":"http://example.com/b"}
            ]}
          ]
        },
        "other": {"type":"folder","name":"Other bookmarks","children":[]}
      }
    })";
    BookmarkTree tree;
    QString error;
    REQUIRE(parse_chromium_bookmarks(json, &tree, &error));
    REQUIRE(tree.root.children.size() == 2);
    CHECK(tree.url_count == 2);
    CHECK(tree.root.children.at(0).title == QStringLiteral("Bookmarks bar"));
    auto hits = search_bookmark_tree(tree.root, QString(), 100);
    REQUIRE(hits.size() == 2);
    CHECK(hits.at(0).title == QStringLiteral("Synthetic A"));
    CHECK(hits.at(1).folder_path.contains(QStringLiteral("Tools")));

    auto filtered = search_bookmark_tree(tree.root, QStringLiteral("synthetic b"), 100);
    REQUIRE(filtered.size() == 1);
    CHECK(filtered.first().url == QStringLiteral("http://example.com/b"));

    BookmarkTree bad;
    CHECK_FALSE(parse_chromium_bookmarks(QByteArrayLiteral("{broken"), &bad, &error));
    CHECK_FALSE(error.isEmpty());
}

TEST_CASE("bookmarks: IE InternetShortcut parsing and Favorites tree") {
    CHECK(parse_ie_url_shortcut(QByteArrayLiteral(
              "[InternetShortcut]\r\nURL=https://example.com/a?x=1&y=2\r\n")) ==
          QStringLiteral("https://example.com/a?x=1&y=2"));

    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString root_path = temp.path();
    REQUIRE(QDir(root_path).mkpath(QStringLiteral("Sub")));
    QFile alpha(QDir(root_path).filePath(QStringLiteral("Alpha.url")));
    REQUIRE(alpha.open(QIODevice::WriteOnly));
    alpha.write("[InternetShortcut]\nURL=https://example.com/alpha\n");
    alpha.close();
    QFile nested(QDir(root_path).filePath(QStringLiteral("Sub/Beta.url")));
    REQUIRE(nested.open(QIODevice::WriteOnly));
    nested.write("[InternetShortcut]\nURL=http://example.com/beta\n");
    nested.close();
    QFile ignored(QDir(root_path).filePath(QStringLiteral("Noise.lnk")));
    REQUIRE(ignored.open(QIODevice::WriteOnly));
    ignored.write("binary");
    ignored.close();

    BookmarkTree tree;
    QString error;
    REQUIRE(parse_favorites_directory(root_path, &tree, &error));
    CHECK(tree.url_count == 2);
    auto hits = search_bookmark_tree(tree.root, QStringLiteral("beta"), 20);
    REQUIRE(hits.size() == 1);
    CHECK(hits.first().title == QStringLiteral("Beta"));
    CHECK(hits.first().folder_path.contains(QStringLiteral("Sub")));
}

TEST_CASE("bookmarks: firefox row tree unwraps virtual root") {
    const QVector<FirefoxBookmarkRow> rows = {
        {1, 0, 2, 0, QString(), QString(), QStringLiteral("root________")},
        {2, 1, 2, 0, QString(), QString(), QStringLiteral("toolbar_____")},
        {3, 1, 2, 1, QString(), QString(), QStringLiteral("menu________")},
        {4, 2, 1, 0, QStringLiteral("Synthetic"), QStringLiteral("https://example.com/f"), QString()},
        {5, 2, 2, 1, QStringLiteral("Folder"), QString(), QString()},
        {6, 5, 1, 0, QStringLiteral("Nested"), QStringLiteral("http://example.com/n"), QString()},
    };
    BookmarkTree tree;
    QString error;
    REQUIRE(build_firefox_bookmark_tree(rows, &tree, &error));
    REQUIRE(tree.root.children.size() == 2);
    CHECK(tree.root.children.at(0).title == QStringLiteral("书签工具栏"));
    CHECK(tree.root.children.at(1).title == QStringLiteral("书签菜单"));
    auto hits = search_bookmark_tree(tree.root, QString(), 20);
    REQUIRE(hits.size() == 2);
    CHECK(hits.at(0).title == QStringLiteral("Synthetic"));
    CHECK(hits.at(1).folder_path.contains(QStringLiteral("Folder")));
}

TEST_CASE("bookmarks: Firefox places.sqlite loader is read-only") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString path = QDir(temp.path()).filePath(QStringLiteral("places.sqlite"));
    const QString connection = QStringLiteral("bookmark-model-test");
    {
        QSqlDatabase db =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setDatabaseName(path);
        REQUIRE(db.open());
        QSqlQuery query(db);
        REQUIRE(query.exec(QStringLiteral(
            "CREATE TABLE moz_places (id INTEGER PRIMARY KEY, url TEXT, title TEXT)")));
        REQUIRE(query.exec(QStringLiteral(
            "CREATE TABLE moz_bookmarks (id INTEGER PRIMARY KEY, type INTEGER, "
            "fk INTEGER, parent INTEGER, position INTEGER, title TEXT, guid TEXT)")));
        REQUIRE(query.exec(QStringLiteral(
            "INSERT INTO moz_places (id,url,title) VALUES (10,'https://example.com/f','')")));
        REQUIRE(query.exec(QStringLiteral(
            "INSERT INTO moz_bookmarks (id,type,fk,parent,position,title,guid) VALUES "
            "(1,2,0,0,0,'','root________'),"
            "(2,2,0,1,0,'','toolbar_____'),"
            "(3,1,10,2,0,'Synthetic',''),"
            "(4,2,0,2,1,'Folder',''),"
            "(5,1,10,4,0,'Nested','')")));
        db.close();
    }
    QSqlDatabase::removeDatabase(connection);

    BookmarkTree tree;
    QString error;
    REQUIRE_MESSAGE(load_firefox_places_file(path, &tree, &error), error.toStdString());
    auto hits = search_bookmark_tree(tree.root, QString(), 20);
    REQUIRE(hits.size() == 2);
    CHECK(hits.at(0).title == QStringLiteral("Synthetic"));
    CHECK(hits.at(1).title == QStringLiteral("Nested"));
}

TEST_CASE("bookmarks: URL safety and title fallback") {
    CHECK(is_web_bookmark_url(QStringLiteral("https://example.com")));
    CHECK(is_web_bookmark_url(QStringLiteral("http://localhost:8080")));
    CHECK_FALSE(is_web_bookmark_url(QStringLiteral("javascript:alert(1)")));
    CHECK_FALSE(is_web_bookmark_url(QStringLiteral("file:///C:/x")));
    CHECK_FALSE(is_web_bookmark_url(QStringLiteral("chrome://settings")));
    CHECK_FALSE(is_web_bookmark_url(QString()));
    CHECK(bookmark_title_or_fallback(QString(), QStringLiteral("https://example.com/x")) ==
          QStringLiteral("example.com"));
    CHECK(bookmark_title_or_fallback(QStringLiteral("Title"), QString()) ==
          QStringLiteral("Title"));
}
TEST_CASE("bookmarks: optional live Chromium file smoke") {
    const QString path = qEnvironmentVariable("FENNEC_CHROME_BOOKMARKS");
    if (path.isEmpty()) return;
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    BookmarkTree tree;
    QString error;
    REQUIRE_MESSAGE(parse_chromium_bookmarks(file.readAll(), &tree, &error),
                    error.toStdString());
    MESSAGE("chrome live: urls=" << tree.url_count
                                  << " folders=" << tree.folder_count
                                  << " truncated=" << tree.truncated);
    CHECK(tree.folder_count > 0);
}

TEST_CASE("bookmarks: optional live Firefox places smoke") {
    const QString path = qEnvironmentVariable("FENNEC_FIREFOX_PLACES");
    if (path.isEmpty()) return;
    BookmarkTree tree;
    QString error;
    REQUIRE_MESSAGE(load_firefox_places_file(path, &tree, &error),
                    error.toStdString());
    MESSAGE("firefox live: urls=" << tree.url_count
                                   << " folders=" << tree.folder_count
                                   << " truncated=" << tree.truncated);
    CHECK(tree.folder_count > 0);
}
