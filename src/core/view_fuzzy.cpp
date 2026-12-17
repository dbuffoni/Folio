#include "core/view_fuzzy.h"
#include <QStringList>

namespace folio::view {
static bool matchWord(const QString& w, const QString& t, FuzzyResult& out) {
    // Greedy with a preference for word starts: try the best of "contiguous substring" and "subsequence".
    const QString tl = t.toLower(), wl = w.toLower();
    int idx = tl.indexOf(wl);
    if (idx >= 0) {
        // prefer a match at a word start
        int best = idx;
        for (int i = idx; i >= 0; i = tl.indexOf(wl, i + 1)) { if (i == 0 || !tl[i - 1].isLetterOrNumber()) { best = i; break; } }
        int score = 100 + int(wl.size()) * 8 - best;
        if (best == 0 || !tl[best - 1].isLetterOrNumber()) score += 40;
        if (best == 0) score += 20;
        for (int i = 0; i < wl.size(); ++i) out.positions << best + i;
        out.score += score;
        return true;
    }
    int ti = 0, score = 0, prev = -2;
    QVector<int> pos;
    for (QChar qc : wl) {
        int found = -1;
        for (; ti < tl.size(); ++ti) if (tl[ti] == qc) { found = ti++; break; }
        if (found < 0) return false;
        pos << found;
        score += 4;
        if (found == prev + 1) score += 6;
        if (found == 0 || !tl[found - 1].isLetterOrNumber()) score += 8;
        prev = found;
    }
    out.positions += pos;
    out.score += score;
    return true;
}

FuzzyResult fuzzyMatch(const QString& query, const QString& text) {
    FuzzyResult r;
    const QStringList words = query.simplified().split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) { r.matched = true; return r; }
    for (const QString& w : words) if (!matchWord(w, text, r)) { r.matched = false; r.score = 0; r.positions.clear(); return r; }
    r.matched = true;
    r.score -= int(text.size()) / 8;   // shorter titles win ties
    return r;
}
}
