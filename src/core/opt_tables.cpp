#include <QMutexLocker>
#include "core/opt_tables.h"
#include "core/edit_text.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace folio::opt {

namespace {
double median(QVector<double> v) { if (v.isEmpty()) return 0; std::sort(v.begin(), v.end()); return v[v.size() / 2]; }
bool inside(const QRectF& r, const QRectF& a) { QPointF c = r.center(); return c.x() >= a.left() && c.x() <= a.right() && c.y() >= a.top() && c.y() <= a.bottom(); }
QString joinWords(QVector<TableWord> w) {
    if (w.isEmpty()) return {};
    QVector<double> hs; for (auto& x : w) hs << x.rect.height();
    double h = median(hs); if (h <= 0) h = 10;
    std::sort(w.begin(), w.end(), [h](const TableWord& a, const TableWord& b) {
        double dy = a.rect.center().y() - b.rect.center().y();
        return std::fabs(dy) > h * 0.5 ? dy < 0 : a.rect.x() < b.rect.x();
    });
    QStringList parts; for (auto& x : w) parts << x.text;
    return parts.join(' ').simplified();
}
QVector<double> cluster(QVector<double> v, double tol) {
    std::sort(v.begin(), v.end());
    QVector<double> out, group;
    auto flush = [&] { if (!group.isEmpty()) out << std::accumulate(group.begin(), group.end(), 0.0) / group.size(); group.clear(); };
    for (double x : v) { if (!group.isEmpty() && x - group.last() > tol) flush(); group << x; }
    flush();
    return out;
}
std::optional<TableResult> ruledGrid(const QVector<TableWord>& words, const QVector<QRectF>& rules, const QRectF& area) {
    QVector<double> hy, vx;
    int nh = 0, nv = 0;
    for (const QRectF& r : rules) {
        if (r.height() <= 3 && r.width() >= 12 && inside(r, area)) { hy << r.center().y(); ++nh; }
        if (r.width() <= 3 && r.height() >= 8 && inside(r, area)) { vx << r.center().x(); ++nv; }
    }
    if (nh < 2 || nv < 2) return std::nullopt;
    QVector<double> ys = cluster(hy, 2.5), xs = cluster(vx, 2.5);
    if (ys.size() < 2 || xs.size() < 2) return std::nullopt;
    TableResult t; t.ruled = true;
    for (int r = 0; r + 1 < ys.size(); ++r) {
        QStringList row;
        for (int c = 0; c + 1 < xs.size(); ++c) {
            QRectF cell(xs[c], ys[r], xs[c + 1] - xs[c], ys[r + 1] - ys[r]);
            QVector<TableWord> in; for (auto& w : words) if (inside(w.rect, cell)) in << w;
            row << joinWords(in);
        }
        t.rows << row;
    }
    t.bounds = QRectF(xs.first(), ys.first(), xs.last() - xs.first(), ys.last() - ys.first());
    return t;
}

Rows dropEmptyColumns(const Rows& rows) {
    int width = 0; for (auto& r : rows) width = std::max(width, int(r.size()));
    QVector<bool> keep(width, false);
    for (auto& r : rows) for (int c = 0; c < r.size(); ++c) if (!r[c].isEmpty()) keep[c] = true;
    Rows out;
    for (auto& r : rows) { QStringList n; for (int c = 0; c < r.size(); ++c) if (keep[c]) n << r[c]; out << n; }
    return out;
}

struct Seg { QVector<TableWord> words; double x0, x1; };

std::optional<TableResult> alignedGrid(const QVector<TableWord>& words) {
    if (words.size() < 2) return std::nullopt;
    QVector<double> hs; for (auto& w : words) hs << w.rect.height();
    double h = median(hs); if (h <= 0) h = 10;
    QVector<TableWord> sorted = words;
    std::sort(sorted.begin(), sorted.end(), [](const TableWord& a, const TableWord& b) { return a.rect.center().y() < b.rect.center().y(); });
    QVector<QVector<TableWord>> lines;
    for (auto& w : sorted) {
        double cy = w.rect.center().y();
        if (!lines.isEmpty()) {
            double sum = 0; for (auto& x : lines.last()) sum += x.rect.center().y();
            if (std::fabs(sum / lines.last().size() - cy) <= h * 0.55) { lines.last() << w; continue; }
        }
        lines.push_back({w});
    }
    for (auto& l : lines) std::sort(l.begin(), l.end(), [](const TableWord& a, const TableWord& b) { return a.rect.x() < b.rect.x(); });
    const double gap = std::max(h * 0.9, 5.0);
    auto segmentsOf = [&](const QVector<TableWord>& l) {
        QVector<Seg> segs;
        for (auto& w : l) {
            if (!segs.isEmpty() && w.rect.x() - segs.last().x1 <= gap) { segs.last().words << w; segs.last().x1 = std::max(segs.last().x1, w.rect.right()); }
            else segs.push_back({{w}, w.rect.x(), w.rect.right()});
        }
        return segs;
    };
    int first = -1, last = -1;
    for (int i = 0; i < lines.size(); ++i) if (segmentsOf(lines[i]).size() >= 2) { if (first < 0) first = i; last = i; }
    if (first > 0 || (last >= 0 && last < lines.size() - 1)) lines = lines.mid(first, last - first + 1);
    if (lines.isEmpty()) { if (first < 0 && last < 0) {} }
    QVector<QVector<Seg>> segments;
    for (auto& l : lines) segments << segmentsOf(l);
    QVector<QPair<double, double>> cover;
    for (auto& ss : segments) for (auto& s : ss) cover << qMakePair(s.x0, s.x1);
    std::sort(cover.begin(), cover.end());
    QVector<QPair<double, double>> merged;
    for (auto& cv : cover) {
        if (!merged.isEmpty() && cv.first <= merged.last().second + gap * 0.5) merged.last().second = std::max(merged.last().second, cv.second);
        else merged << cv;
    }
    bool anyMulti = false; for (auto& ss : segments) if (ss.size() >= 2) anyMulti = true;
    if (merged.size() < 2 && !anyMulti) return std::nullopt;
    QVector<double> edges;
    for (int i = 0; i < merged.size(); ++i) edges << (i == 0 ? merged[0].first - 1 : (merged[i - 1].second + merged[i].first) / 2);
    edges << merged.last().second + 1;
    auto colOf = [&](double x) { for (int i = edges.size() - 2; i >= 0; --i) if (x >= edges[i]) return i; return 0; };
    int cols = edges.size() - 1;
    Rows rows; QVector<double> rowBottom;
    for (int n = 0; n < segments.size(); ++n) {
        double lineTop = 1e18, lineBottom = -1e18;
        for (auto& w : lines[n]) { lineTop = std::min(lineTop, w.rect.top()); lineBottom = std::max(lineBottom, w.rect.bottom()); }
        QStringList cells; for (int i = 0; i < cols; ++i) cells << QString();
        QVector<int> used;
        for (auto& s : segments[n]) {
            int c = colOf(s.x0); QString t = joinWords(s.words);
            cells[c] = cells[c].isEmpty() ? t : cells[c] + ' ' + t;
            used << c;
        }
        bool tight = !rows.isEmpty() && lineTop - rowBottom.last() < h * 0.6;
        bool allAfter0 = std::all_of(used.begin(), used.end(), [](int c) { return c > 0; });
        if (!rows.isEmpty() && tight && cells[0].isEmpty() && !rows.last()[0].isEmpty() && allAfter0) {
            for (int c : used) rows.last()[c] = rows.last()[c].isEmpty() ? cells[c] : rows.last()[c] + ' ' + cells[c];
            rowBottom.last() = lineBottom;
            continue;
        }
        rows << cells; rowBottom << lineBottom;
    }
    QRectF b; bool f = true; for (auto& w : words) { b = f ? w.rect : b.united(w.rect); f = false; }
    TableResult t; t.rows = dropEmptyColumns(rows); t.bounds = b;
    return t;
}
} // namespace

std::optional<TableResult> detectTable(const QVector<TableWord>& words, const QRectF& area, const QVector<QRectF>& rules) {
    QVector<TableWord> in;
    for (auto& w : words) if (!w.text.trimmed().isEmpty() && inside(w.rect, area)) in << w;
    if (!rules.isEmpty()) {
        auto r = ruledGrid(in, rules, area);
        if (r) for (auto& row : r->rows) for (auto& c : row) if (!c.isEmpty()) return r;
    }
    auto a = alignedGrid(in);
    if (a && !a->rows.isEmpty()) return a;
    return std::nullopt;
}

QVector<TableWord> wordsOf(PdfDoc& d, int page, bool* skipped) {
    QVector<TableWord> out;
    bool rotated = false;
    for (const auto& run : edit::textRuns(d, page)) {
        double a = std::fmod(run.angle + 360.0, 360.0);
        if (!run.horizontal || (a > 1 && a < 359)) { rotated = true; continue; }
        QString text; QRectF rect;
        auto flush = [&] { if (!text.isEmpty() && !rect.isNull()) out.push_back({text, rect}); text.clear(); rect = QRectF(); };
        for (int i = 0; i < run.text.size(); ++i) {
            QChar ch = run.text[i];
            if (ch.isSpace()) { flush(); continue; }
            text += ch;
            if (i < run.charBoxes.size()) rect = rect.isNull() ? run.charBoxes[i] : rect.united(run.charBoxes[i]);
        }
        flush();
    }
    if (skipped) *skipped = rotated;
    return out;
}

namespace {
struct RuleDev { fz_device base; QVector<QRectF>* out; };
void addRule(RuleDev* rd, fz_rect b) {
    QRectF r(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
    if (r.height() <= 3 || r.width() <= 3) rd->out->push_back(r);
    else if (r.width() < 700 && r.height() < 700) {
        rd->out->push_back(QRectF(r.left(), r.top(), r.width(), 0.5)); rd->out->push_back(QRectF(r.left(), r.bottom(), r.width(), 0.5));
        rd->out->push_back(QRectF(r.left(), r.top(), 0.5, r.height())); rd->out->push_back(QRectF(r.right(), r.top(), 0.5, r.height()));
    }
}
void fillPath(fz_context* c, fz_device* dev, const fz_path* p, int, fz_matrix ctm, fz_colorspace*, const float*, float, fz_color_params) { addRule(reinterpret_cast<RuleDev*>(dev), fz_bound_path(c, p, nullptr, ctm)); }
void strokePath(fz_context* c, fz_device* dev, const fz_path* p, const fz_stroke_state* s, fz_matrix ctm, fz_colorspace*, const float*, float, fz_color_params) { 
    // the stroked bound is padded by the miter limit; use the plain path bound plus half the line width
    fz_rect b = fz_bound_path(c, p, nullptr, ctm);
    float hw = std::max(0.25f, s ? s->linewidth * std::sqrt(std::fabs(ctm.a * ctm.d - ctm.b * ctm.c)) / 2 : 0.25f);
    b.x0 -= hw; b.y0 -= hw; b.x1 += hw; b.y1 += hw;
    addRule(reinterpret_cast<RuleDev*>(dev), b); }
}

QVector<QRectF> pageRules(PdfDoc& d, int page) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    QVector<QRectF> out;
    guard(c, [&] {
        PdfDoc::PageRef pr(d, page);
        auto* dev = reinterpret_cast<RuleDev*>(fz_new_device_of_size(c, sizeof(RuleDev)));
        dev->base.fill_path = fillPath; dev->base.stroke_path = strokePath;
        dev->out = &out;
        fz_try(c) { fz_run_page_contents(c, pr.page, &dev->base, fz_identity, nullptr); fz_close_device(c, &dev->base); }
        fz_always(c) fz_drop_device(c, &dev->base);
        fz_catch(c) fz_rethrow(c);
    });
    return out;
}

std::optional<TableResult> extractTable(PdfDoc& d, int page, const QRectF& areaIn, bool* skipped) {
    QRectF area = areaIn.isNull() ? QRectF(QPointF(0, 0), d.pageSize(page)) : areaIn;
    return detectTable(wordsOf(d, page, skipped), area, pageRules(d, page));
}

static QString field(const QString& v, QChar delim) {
    if (v.contains('"') || v.contains('\r') || v.contains('\n') || v.contains(delim)) { QString q = v; q.replace('"', "\"\""); return '"' + q + '"'; }
    return v;
}
QString toCsv(const Rows& rows, QChar delim, bool bom) {
    QString s = bom ? QString(QChar(0xFEFF)) : QString();
    for (auto& r : rows) { QStringList f; for (auto& c : r) f << field(c, delim); s += f.join(delim) + "\r\n"; }
    return s;
}
QString toTsv(const Rows& rows) {
    QStringList lines;
    for (auto& r : rows) { QStringList f; for (auto c : r) f << c.replace(QRegularExpression("[\\t\\r\\n]+"), " "); lines << f.join('\t'); }
    return lines.join('\n');
}

Rows square(const Rows& r) {
    int w = 0; for (auto& x : r) w = std::max(w, int(x.size()));
    Rows o; for (auto x : r) { while (x.size() < w) x << QString(); o << x; }
    return o;
}
Rows setCell(const Rows& r, int row, int col, const QString& v) { Rows o = square(r); if (row >= 0 && row < o.size() && col >= 0 && col < o[row].size()) o[row][col] = v; return o; }
Rows mergeColumns(const Rows& r, int c) {
    Rows o = square(r);
    for (auto& row : o) if (c + 1 < row.size()) { QStringList p; if (!row[c].isEmpty()) p << row[c]; if (!row[c + 1].isEmpty()) p << row[c + 1]; row[c] = p.join(' '); row.removeAt(c + 1); }
    return o;
}
Rows splitColumn(const Rows& r, int c) {
    Rows o = square(r);
    for (auto& row : o) {
        if (c < 0 || c >= row.size()) continue;
        QString t = row[c]; int sp = t.indexOf(QRegularExpression("\\s+"));
        QString head = sp < 0 ? t : t.left(sp), tail = sp < 0 ? QString() : t.mid(sp).trimmed();
        row[c] = head; row.insert(c + 1, tail);
    }
    return o;
}
Rows deleteRow(const Rows& r, int row) { Rows o = r; if (row >= 0 && row < o.size()) o.removeAt(row); return o; }
Rows deleteColumn(const Rows& r, int col) { Rows o = square(r); for (auto& row : o) if (col >= 0 && col < row.size()) row.removeAt(col); return o; }

} // namespace folio::opt
