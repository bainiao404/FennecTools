#include "doctest/doctest.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "todo_store.h"

namespace {

QStringList texts(const fennec::negone::TodoStore& store) {
    QStringList out;
    for (const auto& item : store.items()) out.append(item.text);
    return out;
}

QJsonObject legacy(const QString& text, bool done = false) {
    return QJsonObject{{QStringLiteral("text"), text},
                       {QStringLiteral("done"), done}};
}

}  // namespace

TEST_CASE("todo store: add, persist, toggle, star and due") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    quint64 first = 0;
    {
        fennec::negone::TodoStore store(dir.path());
        CHECK(store.items().isEmpty());
        CHECK(store.persistent());
        first = store.add(QStringLiteral("  买牛奶  "));
        REQUIRE(first != 0);
        CHECK(store.items().front().text == QStringLiteral("买牛奶"));
        CHECK(store.items().front().id == first);
        CHECK(!store.items().front().done);
        CHECK(store.add(QStringLiteral("   ")) == 0);
        CHECK(store.add(QString(201, QLatin1Char('x'))) == 0);

        CHECK(store.setDone(first, true));
        const auto* item = store.find(first);
        REQUIRE(item != nullptr);
        CHECK(item->done);
        CHECK(item->done_at_ms > 0);
        CHECK(store.doneCount() == 1);
        CHECK(store.setDone(first, false));
        CHECK(store.find(first)->done_at_ms == 0);

        CHECK(store.setStarred(first, true));
        CHECK(store.find(first)->starred);
        const qint64 due = QDateTime(QDate(2030, 1, 2), QTime(23, 59, 59, 999))
                               .toMSecsSinceEpoch();
        CHECK(store.setDue(first, due));
        CHECK(store.find(first)->due_at_ms == due);
        CHECK(store.setDue(first, -1));
        CHECK(store.find(first)->due_at_ms == 0);
    }
    {
        fennec::negone::TodoStore reloaded(dir.path());
        REQUIRE(reloaded.items().size() == 1);
        CHECK(reloaded.items().front().text == QStringLiteral("买牛奶"));
        CHECK(reloaded.items().front().id == first);
    }
}

TEST_CASE("todo store: limit, undo delete and clear completed") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    fennec::negone::TodoStore store(dir.path());
    const auto a = store.add(QStringLiteral("A"));
    const auto b = store.add(QStringLiteral("B"));
    const auto c = store.add(QStringLiteral("C"));
    CHECK(a != 0);
    CHECK(b != 0);
    CHECK(c != 0);
    CHECK(store.setDone(b, true));
    CHECK(store.remove(a));
    CHECK(texts(store) == QStringList({QStringLiteral("B"), QStringLiteral("C")}));
    CHECK(store.canUndo());
    CHECK(store.undo());
    CHECK(texts(store) == QStringList({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));

    CHECK(store.clearDone());
    CHECK(texts(store) == QStringList({QStringLiteral("A"), QStringLiteral("C")}));
    CHECK(store.undo());
    CHECK(texts(store) == QStringList({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));
    CHECK(store.find(b)->done);

    for (int i = 3; i < fennec::negone::TodoStore::MaxItems; ++i) {
        REQUIRE(store.add(QStringLiteral("item %1").arg(i)) != 0);
    }
    CHECK(store.items().size() == fennec::negone::TodoStore::MaxItems);
    CHECK(store.add(QStringLiteral("overflow")) == 0);
}

TEST_CASE("todo store: filtered visible reorder keeps hidden slots") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    fennec::negone::TodoStore store(dir.path());
    const auto a = store.add(QStringLiteral("A"));
    const auto b = store.add(QStringLiteral("B"));
    const auto c = store.add(QStringLiteral("C"));
    const auto d = store.add(QStringLiteral("D"));
    REQUIRE(store.applyVisibleOrder({c, a}));
    CHECK(texts(store) == QStringList({QStringLiteral("C"), QStringLiteral("B"),
                                       QStringLiteral("A"), QStringLiteral("D")}));
    CHECK(!store.applyVisibleOrder({}));
    CHECK(!store.applyVisibleOrder({a, a}));
    CHECK(!store.applyVisibleOrder({a, 999999}));
    CHECK(b != 0);
    CHECK(d != 0);

    const auto e = store.add(QStringLiteral("E"));
    CHECK(store.moveToFront(e));
    CHECK(store.items().front().text == QStringLiteral("E"));
}

TEST_CASE("todo store: legacy import dedups and merges done/star/due") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    fennec::negone::TodoStore store(dir.path());
    const auto a = store.add(QStringLiteral("A"));
    REQUIRE(a != 0);
    QJsonArray legacy_items;
    legacy_items.append(legacy(QStringLiteral("A"), true));
    legacy_items.append(legacy(QStringLiteral("B")));
    QJsonObject with_due{{QStringLiteral("text"), QStringLiteral("C")},
                         {QStringLiteral("starred"), true},
                         {QStringLiteral("dueAtMs"), 123456789}};
    legacy_items.append(with_due);
    CHECK(store.importLegacy(legacy_items));
    CHECK(store.items().size() == 3);
    CHECK(store.find(a)->done);
    const auto& items = store.items();
    CHECK(items.at(1).text == QStringLiteral("B"));
    CHECK(items.at(2).text == QStringLiteral("C"));
    CHECK(items.at(2).starred);
    CHECK(items.at(2).due_at_ms == 123456789);
    // Re-import is idempotent.
    CHECK(store.importLegacy(legacy_items));
    CHECK(store.items().size() == 3);
}

TEST_CASE("todo store: corrupt file backs up and starts empty") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("todo.json"));
    {
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("{ not json");
    }
    fennec::negone::TodoStore store(dir.path());
    CHECK(store.items().isEmpty());
    CHECK(store.freshlyCreated());
    CHECK(QFile::exists(path + QStringLiteral(".bak")));
}