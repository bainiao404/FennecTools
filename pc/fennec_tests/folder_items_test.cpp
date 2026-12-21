#include "doctest/doctest.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "folder_items.h"

using fennec::negone::folder_append_paths;
using fennec::negone::folder_effective_label;
using fennec::negone::folder_merge_into;
using fennec::negone::folder_normalized_label;
using fennec::negone::folder_remove_indexes;
using fennec::negone::folder_valid_items;

namespace {

QJsonObject item(const QString& path, const QString& label = {}) {
    QJsonObject value{{QStringLiteral("path"), path}};
    if (!label.isEmpty()) value.insert(QStringLiteral("label"), label);
    return value;
}

}  // namespace

TEST_CASE("folder items: valid filtering and dedupe") {
    QJsonObject config{
        {QStringLiteral("items"),
         QJsonArray{
             item(QStringLiteral("C:/Alpha"), QStringLiteral("Alpha")),
             item(QString()),
             item(QStringLiteral("C:/alpha"), QStringLiteral("duplicate")),
             item(QStringLiteral("  C:/Beta  ")),
             QStringLiteral("not-an-object"),
         }},
    };
    const QJsonArray valid = folder_valid_items(config);
    REQUIRE(valid.size() == 2);
    CHECK(valid.at(0).toObject().value(QStringLiteral("path")).toString() ==
          QStringLiteral("C:/Alpha"));
    CHECK(valid.at(0).toObject().value(QStringLiteral("label")).toString() ==
          QStringLiteral("Alpha"));
    CHECK(valid.at(1).toObject().value(QStringLiteral("path")).toString() ==
          QStringLiteral("C:/Beta"));
}

TEST_CASE("folder items: effective and normalized labels") {
    QJsonObject empty;
    CHECK(folder_effective_label(empty) == QStringLiteral("空磁贴组"));
    empty.insert(QStringLiteral("items"), QJsonArray{item(QStringLiteral("C:/A"))});
    CHECK(folder_effective_label(empty) == QStringLiteral("磁贴组"));
    empty.insert(QStringLiteral("label"), QStringLiteral("  工作  "));
    CHECK(folder_effective_label(empty) == QStringLiteral("工作"));
    CHECK(folder_normalized_label(QStringLiteral("  Work \n Group  ")) ==
          QStringLiteral("Work Group"));
    CHECK(folder_normalized_label(QString(40, QChar('x'))).size() == 32);
    CHECK(folder_normalized_label(QStringLiteral("   ")).isEmpty());
}

TEST_CASE("folder items: append preserves label and skips duplicates") {
    QJsonObject config{
        {QStringLiteral("label"), QStringLiteral("工作")},
        {QStringLiteral("futureKey"), 7},
        {QStringLiteral("items"),
         QJsonArray{item(QStringLiteral("C:/A")), item(QString())}},
    };
    CHECK(folder_append_paths(&config,
                              {QStringLiteral("c:/a"), QStringLiteral(" C:/B "),
                               QStringLiteral("")}) == 1);
    const QJsonArray items = folder_valid_items(config);
    REQUIRE(items.size() == 2);
    CHECK(items.at(1).toObject().value(QStringLiteral("path")).toString() ==
          QStringLiteral("C:/B"));
    CHECK(config.value(QStringLiteral("label")).toString() == QStringLiteral("工作"));
    CHECK(config.value(QStringLiteral("futureKey")).toInt() == 7);
}

TEST_CASE("folder items: merge keeps target name and adopts source name") {
    QJsonObject target{
        {QStringLiteral("label"), QStringLiteral("工作")},
        {QStringLiteral("futureKey"), QStringLiteral("keep")},
        {QStringLiteral("items"), QJsonArray{item(QStringLiteral("C:/A"))}},
    };
    QJsonObject source{
        {QStringLiteral("label"), QStringLiteral("来源")},
        {QStringLiteral("items"),
         QJsonArray{item(QStringLiteral("c:/a"), QStringLiteral("dup")),
                    item(QStringLiteral("C:/B"), QStringLiteral("B"))}},
    };
    CHECK(folder_merge_into(&target, source) == 1);
    REQUIRE(folder_valid_items(target).size() == 2);
    CHECK(target.value(QStringLiteral("label")).toString() == QStringLiteral("工作"));
    CHECK(target.value(QStringLiteral("futureKey")).toString() ==
          QStringLiteral("keep"));

    QJsonObject unnamed{
        {QStringLiteral("items"), QJsonArray{item(QStringLiteral("D:/A"))}}};
    CHECK(folder_merge_into(&unnamed, source) == 2);
    CHECK(unnamed.value(QStringLiteral("label")).toString() ==
          QStringLiteral("来源"));
    REQUIRE(folder_valid_items(unnamed).size() == 3);
}

TEST_CASE("folder items: remove selected indexes") {
    QJsonObject config{
        {QStringLiteral("label"), QStringLiteral("工作")},
        {QStringLiteral("items"),
         QJsonArray{item(QStringLiteral("C:/A")), item(QStringLiteral("C:/B")),
                    item(QStringLiteral("C:/C"))}},
    };
    CHECK(folder_remove_indexes(&config, QVector<int>{0, 2}) == 2);
    const QJsonArray items = folder_valid_items(config);
    REQUIRE(items.size() == 1);
    CHECK(items.at(0).toObject().value(QStringLiteral("path")).toString() ==
          QStringLiteral("C:/B"));
    CHECK(config.value(QStringLiteral("label")).toString() == QStringLiteral("工作"));
    CHECK(folder_remove_indexes(&config, QVector<int>{9}) == 0);
}