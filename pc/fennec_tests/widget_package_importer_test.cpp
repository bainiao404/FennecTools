#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "widget_package_importer.h"

using fennec::negone::import_widget_package_folder;
using fennec::negone::import_widget_package_zip;
using fennec::negone::WidgetPackageManifest;

namespace {

QString fixture(const QString& name) {
    return QDir(QStringLiteral(FENNEC_WIDGET_FIXTURES_PATH)).filePath(name);
}

bool copy_demo(const QString& target) {
    const QString source = fixture(QStringLiteral("demo"));
    if (!QDir().mkpath(target)) return false;
    for (const auto& name : {QStringLiteral("widget.json"), QStringLiteral("widget.js"),
                             QStringLiteral("readme.txt")}) {
        if (!QFile::copy(QDir(source).filePath(name), QDir(target).filePath(name))) {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST_CASE("widget importer: folder package installs under its id") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString widgets = QDir(temp.path()).filePath(QStringLiteral("widgets"));
    const QString source = QDir(temp.path()).filePath(QStringLiteral("source-demo"));
    REQUIRE(copy_demo(source));
    QString installed;
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(import_widget_package_folder(source, widgets, &installed, &manifest, &error));
    CHECK(error.isEmpty());
    CHECK(manifest.id == QStringLiteral("com.example.demo"));
    CHECK(manifest.widgets.size() == 2);
    CHECK(installed == QDir(widgets).filePath(QStringLiteral("com.example.demo")));
    CHECK(QFile::exists(QDir(installed).filePath(QStringLiteral("widget.js"))));
    CHECK(QFile::exists(QDir(installed).filePath(QStringLiteral("readme.txt"))));

    CHECK_FALSE(import_widget_package_folder(source, widgets, &installed, &manifest,
                                             &error));
    CHECK(error.contains(QStringLiteral("已存在")));
}

TEST_CASE("widget importer: folder rejects executables and escaped files") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString widgets = QDir(temp.path()).filePath(QStringLiteral("widgets"));
    const QString source = QDir(temp.path()).filePath(QStringLiteral("source-demo"));
    REQUIRE(copy_demo(source));
    QFile evil(QDir(source).filePath(QStringLiteral("run.exe")));
    REQUIRE(evil.open(QIODevice::WriteOnly));
    evil.write("MZ");
    evil.close();
    QString installed;
    WidgetPackageManifest manifest;
    QString error;
    CHECK_FALSE(import_widget_package_folder(source, widgets, &installed, &manifest,
                                             &error));
    CHECK(error.contains(QStringLiteral("不允许")));
    CHECK_FALSE(QFileInfo::exists(QDir(widgets).filePath(
        QStringLiteral("com.example.demo"))));
}

TEST_CASE("widget importer: ZIP package supports root and wrapped layouts") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString widgets = QDir(temp.path()).filePath(QStringLiteral("widgets"));
    QString installed;
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(import_widget_package_zip(fixture(QStringLiteral("demo-package.zip")), widgets,
                                      &installed, &manifest, &error));
    CHECK(manifest.id == QStringLiteral("com.example.demo"));
    CHECK(manifest.widgets.size() == 2);
    CHECK(QFile::exists(QDir(installed).filePath(QStringLiteral("widget.js"))));

    const QString widgets_two = QDir(temp.path()).filePath(QStringLiteral("widgets2"));
    REQUIRE(import_widget_package_zip(fixture(QStringLiteral("demo-wrapped.zip")),
                                      widgets_two, &installed, &manifest, &error));
    CHECK(QFile::exists(QDir(installed).filePath(QStringLiteral("readme.txt"))));
}

TEST_CASE("widget importer: malicious ZIP entries are rejected before install") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString widgets = QDir(temp.path()).filePath(QStringLiteral("widgets"));
    QString installed;
    WidgetPackageManifest manifest;
    QString error;

    CHECK_FALSE(import_widget_package_zip(fixture(QStringLiteral("evil-path.zip")), widgets,
                                          &installed, &manifest, &error));
    CHECK(error.contains(QStringLiteral("不安全路径")));

    error.clear();
    CHECK_FALSE(import_widget_package_zip(fixture(QStringLiteral("evil-exe.zip")), widgets,
                                          &installed, &manifest, &error));
    CHECK(error.contains(QStringLiteral("不允许")));

    error.clear();
    CHECK_FALSE(import_widget_package_zip(fixture(QStringLiteral("evil-ratio.zip")),
                                          widgets, &installed, &manifest, &error));
    CHECK(error.contains(QStringLiteral("压缩比")));

    error.clear();
    CHECK_FALSE(import_widget_package_zip(fixture(QStringLiteral("evil-dup.zip")), widgets,
                                          &installed, &manifest, &error));
    CHECK(error.contains(QStringLiteral("重复")));

    CHECK_FALSE(QFileInfo::exists(QDir(widgets).filePath(
        QStringLiteral("com.example.demo"))));
    const auto staging = QDir(widgets).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    CHECK(staging.isEmpty());
}

TEST_CASE("widget importer: native package installs with its provider DLL") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString source = QDir(temp.path()).filePath(QStringLiteral("native-source"));
    REQUIRE(QDir().mkpath(source));
    REQUIRE(QFile::copy(fixture(QStringLiteral("native-demo/widget.json")),
                        QDir(source).filePath(QStringLiteral("widget.json"))));
    REQUIRE(QFile::copy(
        QDir(QStringLiteral(FENNEC_NATIVE_FIXTURES_DIR))
            .filePath(QStringLiteral("native-demo/provider.dll")),
        QDir(source).filePath(QStringLiteral("provider.dll"))));
    const QString widgets = QDir(temp.path()).filePath(QStringLiteral("widgets"));
    QString installed;
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(import_widget_package_folder(source, widgets, &installed, &manifest, &error));
    CHECK(manifest.kind == QStringLiteral("native"));
    CHECK(manifest.provider == QStringLiteral("provider.dll"));
    CHECK(QFile::exists(QDir(installed).filePath(QStringLiteral("provider.dll"))));
}

TEST_CASE("widget importer: declarative package rejects DLL assets") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString source = QDir(temp.path()).filePath(QStringLiteral("source-demo"));
    REQUIRE(copy_demo(source));
    REQUIRE(QFile::copy(
        QDir(QStringLiteral(FENNEC_NATIVE_FIXTURES_DIR))
            .filePath(QStringLiteral("native-demo/provider.dll")),
        QDir(source).filePath(QStringLiteral("extra.dll"))));
    const QString widgets = QDir(temp.path()).filePath(QStringLiteral("widgets"));
    QString installed;
    WidgetPackageManifest manifest;
    QString error;
    CHECK_FALSE(import_widget_package_folder(source, widgets, &installed, &manifest,
                                             &error));
    CHECK(error.contains(QStringLiteral("不允许")));
}
