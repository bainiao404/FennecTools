// Parse the public GitHub contribution-calendar HTML fragment (no auth/token).
// Kept UI-free so the date/level grid rules are unit-testable.
#pragma once

#include <QByteArray>
#include <QDate>
#include <QString>
#include <QVector>

namespace fennec::negone {

struct GithubContributionDay {
    QDate date;
    int level = 0;  // 0..4, GitHub's contribution intensity buckets
};

struct GithubContributions {
    int total = 0;
    QString period;  // e.g. "the last year" or "2025"
    QVector<GithubContributionDay> days;
};

bool parse_github_contributions(const QByteArray& html, GithubContributions* out,
                                QString* error = nullptr);

}  // namespace fennec::negone