#include "github_contrib.h"

#include <QRegularExpression>

#include <algorithm>

namespace fennec::negone {
namespace {

QString tag_attribute(const QString& tag, const QString& name) {
    const QRegularExpression re(
        QStringLiteral("\\b%1=\"([^\"]*)\"").arg(QRegularExpression::escape(name)));
    const auto match = re.match(tag);
    return match.hasMatch() ? match.captured(1) : QString();
}

bool fail(QString* error, const QString& message) {
    if (error != nullptr) *error = message;
    return false;
}

}  // namespace

bool parse_github_contributions(const QByteArray& html, GithubContributions* out,
                                QString* error) {
    if (error != nullptr) error->clear();
    if (out != nullptr) *out = GithubContributions{};
    if (html.isEmpty()) return fail(error, QStringLiteral("响应为空"));

    const QString text = QString::fromUtf8(html);
    const QRegularExpression header_re(
        QStringLiteral("id=\"js-contribution-activity-description\"[^>]*>(.*?)</h2>"),
        QRegularExpression::DotMatchesEverythingOption);
    const auto header = header_re.match(text);
    if (!header.hasMatch()) return fail(error, QStringLiteral("未找到贡献统计"));

    QString header_text = header.captured(1);
    header_text.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    header_text = header_text.simplified();

    const QRegularExpression total_re(QStringLiteral("([\\d,]+)\\s+contributions?"));
    const auto total_match = total_re.match(header_text);
    if (!total_match.hasMatch()) return fail(error, QStringLiteral("未找到贡献总数"));
    QString total_text = total_match.captured(1);
    total_text.remove(QLatin1Char(','));
    bool total_ok = false;
    const int total = total_text.toInt(&total_ok);
    if (!total_ok) return fail(error, QStringLiteral("贡献总数无效"));

    QString period;
    const QRegularExpression period_re(
        QStringLiteral("contributions?\\s+in\\s+(.+)$"));
    const auto period_match = period_re.match(header_text);
    if (period_match.hasMatch()) period = period_match.captured(1).trimmed();

    QVector<GithubContributionDay> days;
    const QRegularExpression td_re(QStringLiteral("<td\\b[^>]*>"));
    auto it = td_re.globalMatch(text);
    while (it.hasNext()) {
        const QString tag = it.next().captured(0);
        if (!tag.contains(QStringLiteral("ContributionCalendar-day"))) continue;
        const QString date_text = tag_attribute(tag, QStringLiteral("data-date"));
        if (date_text.isEmpty()) continue;
        const QDate date = QDate::fromString(date_text, QStringLiteral("yyyy-MM-dd"));
        if (!date.isValid()) continue;
        const QString level_text = tag_attribute(tag, QStringLiteral("data-level"));
        if (level_text.isEmpty()) continue;
        bool level_ok = false;
        const int level = level_text.toInt(&level_ok);
        if (!level_ok) continue;
        GithubContributionDay day;
        day.date = date;
        day.level = std::clamp(level, 0, 4);
        days.push_back(day);
    }
    if (days.isEmpty()) return fail(error, QStringLiteral("未找到贡献数据"));

    std::sort(days.begin(), days.end(),
              [](const GithubContributionDay& left, const GithubContributionDay& right) {
                  return left.date < right.date;
              });

    if (out != nullptr) {
        out->total = total;
        out->period = period;
        out->days = std::move(days);
    }
    return true;
}

}  // namespace fennec::negone