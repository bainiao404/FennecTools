#include "doctest/doctest.h"

#include "fennec/domain/taskbar/taskbar_model.h"

using fennec::domain::TaskbarItem;

TEST_CASE("taskbar model: snapshot diff includes order and every field") {
    TaskbarItem a;
    a.id = 1;
    a.state = 0;
    a.icon_id = "00112233445566778899aabbccddeeff";
    a.title = "A";
    TaskbarItem b = a;
    b.id = 2;

    CHECK(!fennec::domain::taskbar::has_changed({a, b}, {a, b}));
    CHECK(fennec::domain::taskbar::has_changed({a}, {a, b}));
    CHECK(fennec::domain::taskbar::has_changed({a, b}, {b, a}));
    b = a;
    b.state = 2;
    CHECK(fennec::domain::taskbar::has_changed({a}, {b}));
    b = a;
    b.title = "B";
    CHECK(fennec::domain::taskbar::has_changed({a}, {b}));
}

TEST_CASE("taskbar model: title truncation keeps UTF-8 code points intact") {
    CHECK(fennec::domain::taskbar::truncate_title(QStringLiteral("Notepad")) ==
          QStringLiteral("Notepad"));
    CHECK(fennec::domain::taskbar::truncate_title(QStringLiteral("abcd😀"), 6) ==
          QStringLiteral("abcd"));
    CHECK(fennec::domain::taskbar::truncate_title(QStringLiteral("abcd😀"), 8) ==
          QStringLiteral("abcd😀"));
    CHECK(fennec::domain::taskbar::truncate_title(QStringLiteral("abcd😀"), 7) ==
          QStringLiteral("abcd"));
}

TEST_CASE("taskbar model: icon ids and pinned ids are stable lowercase hashes") {
    const QString id1 = fennec::domain::taskbar::compute_icon_id(
        QStringLiteral("C:/Windows/System32/notepad.exe"));
    const QString id2 = fennec::domain::taskbar::compute_icon_id(
        QStringLiteral("c:/windows/system32/NOTEPAD.EXE"));
    CHECK(id1 == id2);
    CHECK(id1.size() == 32);
    CHECK(id1 == id1.toLower());
    CHECK(id1 != fennec::domain::taskbar::compute_icon_id(QStringLiteral("aumid:App!X")));

    const auto pinned1 =
        fennec::domain::taskbar::stable_item_id(QStringLiteral("C:/pins/a.lnk"));
    const auto pinned2 =
        fennec::domain::taskbar::stable_item_id(QStringLiteral("c:/PINS/A.lnk"));
    CHECK(pinned1 == pinned2);
    CHECK(pinned1 !=
          fennec::domain::taskbar::stable_item_id(QStringLiteral("C:/pins/b.lnk")));
}