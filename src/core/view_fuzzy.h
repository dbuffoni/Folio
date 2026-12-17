// Fuzzy matching for the command palette (FR-APP-09). No widgets.
#pragma once
#include <QString>
#include <QVector>

namespace folio::view {
struct FuzzyResult { bool matched = false; int score = 0; QVector<int> positions; };
/// Subsequence match, case-insensitive. Higher score = better: consecutive runs, word starts and prefix matches win.
/// Every whitespace-separated word of `query` must match somewhere in `text`.
FuzzyResult fuzzyMatch(const QString& query, const QString& text);
}
