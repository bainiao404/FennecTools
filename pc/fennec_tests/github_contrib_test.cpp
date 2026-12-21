#include "doctest/doctest.h"

#include <QByteArray>

#include "github_contrib.h"

using fennec::negone::GithubContributions;
using fennec::negone::parse_github_contributions;

namespace {

const char* kValidPage = R"HTML(
<div class="js-yearly-contributions">
  <h2 tabindex="-1" id="js-contribution-activity-description" class="f4 text-normal mb-2">
      1,234
      contributions
        in the last year
  </h2>
  <table>
    <td tabindex="0" data-ix="0" data-date="2025-12-07" id="contribution-day-component-0-0"
        data-level="0" role="gridcell" class="ContributionCalendar-day"></td>
    <td tabindex="0" data-ix="0" id="contribution-day-component-1-0" data-date="2025-12-08"
        data-level="4" role="gridcell" class="ContributionCalendar-day"></td>
    <td tabindex="0" data-ix="0" data-date="2025-12-09"
        data-level="7" role="gridcell" class="ContributionCalendar-day"></td>
    <td class="something-else" data-date="2025-12-10" data-level="2"></td>
  </table>
</div>
)HTML";

}  // namespace

TEST_CASE("github contributions: parses total, period, dates and levels") {
    GithubContributions data;
    QString error;
    REQUIRE(parse_github_contributions(QByteArray(kValidPage), &data, &error));
    CHECK(error.isEmpty());
    CHECK(data.total == 1234);
    CHECK(data.period == QStringLiteral("the last year"));
    REQUIRE(data.days.size() == 3);
    CHECK(data.days[0].date == QDate(2025, 12, 7));
    CHECK(data.days[0].level == 0);
    CHECK(data.days[1].date == QDate(2025, 12, 8));
    CHECK(data.days[1].level == 4);
    CHECK(data.days[2].date == QDate(2025, 12, 9));
    CHECK(data.days[2].level == 4);  // invalid level 7 is clamped
}

TEST_CASE("github contributions: calendar-year header without comma") {
    const QByteArray html = QByteArray(R"HTML(
<h2 id="js-contribution-activity-description">8 contributions in 2025</h2>
<td data-date="2025-01-01" data-level="1" class="ContributionCalendar-day"></td>
)HTML");
    GithubContributions data;
    REQUIRE(parse_github_contributions(html, &data));
    CHECK(data.total == 8);
    CHECK(data.period == QStringLiteral("2025"));
    REQUIRE(data.days.size() == 1);
    CHECK(data.days[0].date == QDate(2025, 1, 1));
    CHECK(data.days[0].level == 1);
}

TEST_CASE("github contributions: singular one-contribution header") {
    const QByteArray html = QByteArray(R"HTML(
<h2 id="js-contribution-activity-description">1 contribution in 2023</h2>
<td data-date="2023-05-01" data-level="1" class="ContributionCalendar-day"></td>
)HTML");
    GithubContributions data;
    REQUIRE(parse_github_contributions(html, &data));
    CHECK(data.total == 1);
    CHECK(data.period == QStringLiteral("2023"));
}

TEST_CASE("github contributions: rejects pages without header or cells") {
    GithubContributions data;
    QString error;
    CHECK_FALSE(parse_github_contributions(QByteArray("<html></html>"), &data, &error));
    CHECK_FALSE(error.isEmpty());

    error.clear();
    const QByteArray no_cells = QByteArray(R"HTML(
<h2 id="js-contribution-activity-description">3 contributions in 2026</h2>
)HTML");
    CHECK_FALSE(parse_github_contributions(no_cells, &data, &error));
    CHECK(error == QStringLiteral("未找到贡献数据"));
}

TEST_CASE("github contributions: empty response is rejected") {
    GithubContributions data;
    QString error;
    CHECK_FALSE(parse_github_contributions({}, &data, &error));
    CHECK(error == QStringLiteral("响应为空"));
}