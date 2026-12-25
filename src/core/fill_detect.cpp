#include "core/fill_detect.h"
#include "core/edit_content.h"
#include "core/fill_form.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <set>

namespace folio::fill {

namespace {
struct Collector {
    fz_device base;
    QVector<QRectF>* out;
};
void addPath(fz_context* ctx, fz_device* dev, const fz_path* path, const fz_stroke_state* stroke, fz_matrix ctm) {
    auto* c = reinterpret_cast<Collector*>(dev);
    (void)stroke;
    fz_rect r = fz_transform_rect(fz_bound_path(ctx, path, nullptr, fz_identity), ctm);   // centre-line bounds: a ruled line has ~0 height
    if (fz_is_infinite_rect(r) || r.x1 < r.x0) return;
    c->out->push_back(QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0));
}
void fillPath(fz_context* ctx, fz_device* dev, const fz_path* p, int, fz_matrix m, fz_colorspace*, const float*, float, fz_color_params) { addPath(ctx, dev, p, nullptr, m); }
void strokePath(fz_context* ctx, fz_device* dev, const fz_path* p, const fz_stroke_state* s, fz_matrix m, fz_colorspace*, const float*, float, fz_color_params) { addPath(ctx, dev, p, s, m); }
} // namespace

QVector<QRectF> pagePaths(const PdfDoc& d, int page) {
    QVector<QRectF> out;
    fz_context* ctx = d.ctx();
    PdfDoc::PageRef pr(d, page);
    guard(ctx, [&] {
        fz_device* dev = fz_new_device_of_size(ctx, sizeof(Collector));
        auto* c = reinterpret_cast<Collector*>(dev);
        c->out = &out;
        dev->fill_path = fillPath;
        dev->stroke_path = strokePath;
        fz_try(ctx) fz_run_page_contents(ctx, pr.page, dev, fz_identity, nullptr);
        fz_always(ctx) { fz_close_device(ctx, dev); fz_drop_device(ctx, dev); }
        fz_catch(ctx) fz_rethrow(ctx);
    });
    return out;
}

namespace {
double weight(QChar c) {
    if (c == '_') return 2;
    if (c == QChar(0x2026)) return 3;
    if (c == '.' || c == QChar(0xB7)) return 1;
    return 0;
}
struct Cand { Area a; QString pre; };
}

QVector<Area> detectAreas(int page, const QVector<QRectF>& paths, const QVector<TextLine>& lines) {
    QVector<Cand> found;
    // ---- boxes: comb rows, check squares, free boxes
    QVector<QRectF> boxes;
    for (auto& b : paths) if (b.height() >= 8 && b.height() <= 70 && b.width() >= 8) boxes << b;
    std::stable_sort(boxes.begin(), boxes.end(), [](const QRectF& a, const QRectF& b) { return a.top() != b.top() ? a.top() < b.top() : a.left() < b.left(); });
    // drop exact duplicates (fill + stroke of the same rectangle)
    QVector<QRectF> uniq;
    for (auto& b : boxes) {
        bool dup = false;
        for (auto& u : uniq) if (std::abs(u.left() - b.left()) < 0.6 && std::abs(u.top() - b.top()) < 0.6 && std::abs(u.width() - b.width()) < 0.6 && std::abs(u.height() - b.height()) < 0.6) { dup = true; break; }
        if (!dup) uniq << b;
    }
    boxes = uniq;
    QVector<bool> used(boxes.size(), false);
    for (int i = 0; i < boxes.size(); ++i) {
        if (used[i]) continue;
        QVector<int> row{i};
        for (;;) {
            const QRectF& last = boxes[row.last()];
            int next = -1;
            for (int k = 0; k < boxes.size(); ++k) {
                if (used[k] || row.contains(k)) continue;
                const QRectF& o = boxes[k];
                if (std::abs(o.top() - last.top()) < 1.5 && std::abs(o.height() - last.height()) < 1.5 && std::abs(o.width() - last.width()) < 1.5 && std::abs(o.left() - last.right()) < 2.5) { next = k; break; }
            }
            if (next < 0) break;
            row << next;
        }
        if (row.size() >= 3 && boxes[i].width() <= 40) {
            QRectF u;
            for (int k : row) { used[k] = true; u = u.united(boxes[k]); }
            Cand c; c.a.page = page; c.a.rect = u; c.a.kind = AreaKind::Comb; c.a.cells = int(row.size());
            found << c;
        }
    }
    for (int i = 0; i < boxes.size(); ++i) {
        if (used[i]) continue;
        used[i] = true;
        const QRectF& b = boxes[i];
        bool square = std::abs(b.width() - b.height()) <= 3 && b.width() <= 20;
        Cand c; c.a.page = page; c.a.rect = b;
        if (square) { c.a.kind = AreaKind::Checkbox; found << c; }
        else if (b.width() >= 30) { c.a.kind = AreaKind::Text; found << c; }
    }
    // ---- ruled lines: a thin wide path with free space above it
    for (auto& l : paths) {
        if (l.height() > 3 || l.width() < 40) continue;
        double mid = l.top() + l.height() / 2;
        QRectF area(l.left(), mid - 16, l.width(), 16);
        QRectF textZone(l.left(), mid - 12, l.width(), 10);
        QRectF boxZone(l.left(), mid - 7, l.width(), 6);
        bool crowded = false;
        for (auto& tl : lines) if (tl.box.intersects(textZone)) { crowded = true; break; }
        if (!crowded) for (auto& f : found) if (f.a.rect.intersects(boxZone)) { crowded = true; break; }
        if (!crowded) { Cand c; c.a.page = page; c.a.rect = area; c.a.kind = AreaKind::Text; c.a.lineY = mid; found << c; }
    }
    // ---- leaders inside text
    for (const auto& line : lines) {
        const auto& ch = line.chars;
        int n = ch.size();
        int start = -1;
        for (int i = 0; i <= n; ++i) {
            bool leader = i < n && weight(ch[i].ch) > 0;
            if (leader && start < 0) start = i;
            if (!leader && start >= 0) {
                double wsum = 0; bool allUnd = true;
                for (int k = start; k < i; ++k) { wsum += weight(ch[k].ch); if (ch[k].ch != '_') allUnd = false; }
                auto isLetter = [&](int k) { return k >= 0 && k < n && ch[k].ch.isLetter(); };
                bool inWord = allUnd && (i - start) >= 2 && (isLetter(start - 1) || isLetter(i));
                if (inWord || (wsum >= 6 && !(ch[start].ch == '_' && i - start < 4))) {
                    QRectF u;
                    for (int k = start; k < i; ++k) if (ch[k].box.width() > 0) u = u.united(ch[k].box);
                    if (!u.isEmpty()) {
                        double gap = std::min(3.0, std::max(0.0, (u.width() - 12) / 2));
                        double h = std::max(14.0, u.height());
                        Cand c; c.a.page = page; c.a.kind = AreaKind::Text; c.a.leader = true;
                        c.a.rect = QRectF(u.left() + gap, u.bottom() - h, u.width() - 2 * gap, h);
                        c.a.lineY = u.bottom() - u.height() * 0.2;
                        // words before the leader on this line name it
                        int from = start;
                        while (from > 0 && start - from < 60 && weight(ch[from - 1].ch) == 0) --from;
                        QString before;
                        for (int k = from; k < start; ++k) before += ch[k].ch;
                        before.remove(QRegularExpression("[:\\s]+$"));
                        before = before.trimmed();
                        static const QRegularExpression two("\\p{L}{2}");
                        if (two.match(before).hasMatch()) c.pre = before;
                        else if (inWord) {
                            int a = start; while (a > 0 && !ch[a - 1].ch.isSpace()) --a;
                            int b = i, words = 0;
                            while (b < n && words < 2) { while (b < n && !ch[b].ch.isSpace()) ++b; ++words; while (b < n && ch[b].ch.isSpace()) ++b; }
                            QString t; for (int k = a; k < b; ++k) t += ch[k].ch;
                            t.remove(QRegularExpression("_+")); t = t.simplified();
                            bool anyLetter = false; for (QChar q : t) if (q.isLetter()) anyLetter = true;
                            if (anyLetter) c.pre = t;
                        }
                        found << c;
                    }
                }
                start = -1;
            }
        }
    }
    // ---- labels
    struct Label { QString text; QRectF rect; };
    QVector<Label> labels;
    for (const auto& tl : lines) {
        QString t = tl.text();
        t.remove(QRegularExpression("[_.\\x{2026}\\x{B7}]{2,}"));
        t.remove(QRegularExpression("[:\\s]+$"));
        t = t.trimmed();
        if (!t.isEmpty()) labels << Label{t, tl.box};
    }
    auto labelFor = [&](const Cand& c) -> QString {
        if (!c.pre.isEmpty()) return c.pre;
        const QRectF& r = c.a.rect;
        double best = 1e9; QString bt;
        double midY = r.top() + r.height() / 2;
        for (const auto& l : labels) {
            double lMid = l.rect.top() + l.rect.height() / 2;
            bool sameRow = std::abs(lMid - midY) <= std::max(8.0, r.height() * 0.6);
            double score = 1e9;
            if (sameRow && c.a.kind != AreaKind::Checkbox && l.rect.right() <= r.left() + 4) score = r.left() - l.rect.right();
            else if (sameRow && c.a.kind == AreaKind::Checkbox && l.rect.left() >= r.right() - 2) score = l.rect.left() - r.right();
            else if (l.rect.bottom() <= r.top() + 2 && r.top() - l.rect.bottom() < 16 && l.rect.left() < r.right() && l.rect.right() > r.left() - 4) score = 40 + (r.top() - l.rect.bottom());
            else if (sameRow && c.a.kind != AreaKind::Checkbox && l.rect.left() < r.right() && l.rect.right() > r.left()) score = 5;
            if (score < 220 && score < best) { best = score; bt = l.text; }
        }
        return bt;
    };
    QVector<Area> out;
    for (auto& c : found) { c.a.label = labelFor(c); out << c.a; }
    std::sort(out.begin(), out.end(), [](const Area& a, const Area& b) { return a.rect.top() != b.rect.top() ? a.rect.top() < b.rect.top() : a.rect.left() < b.rect.left(); });
    for (int i = 0; i < out.size(); ++i) out[i].id = QString("p%1-a%2").arg(page + 1).arg(i + 1);
    return out;
}

QVector<Area> detectFromLabels(int page, const QVector<TextLine>& lines, const QSizeF& pageSize) {
    QVector<Area> out;
    for (const TextLine& l : lines) {
        const QString t = l.text().trimmed();
        if (t.size() < 2 || t.size() > 60 || !t.endsWith(':')) continue;
        double right = pageSize.width() - 36;
        for (const TextLine& o : lines) {
            if (&o == &l || o.box.left() <= l.box.right()) continue;
            if (std::abs(o.box.center().y() - l.box.center().y()) < l.box.height() * 0.6) right = std::min(right, o.box.left() - 6);
        }
        const double x0 = l.box.right() + 6;
        if (right - x0 < 40) continue;
        Area a;
        a.page = page; a.kind = AreaKind::Text; a.label = t.left(t.size() - 1).trimmed(); a.confidence = 0.6;
        const double h = std::max(14.0, l.box.height() * 1.3);
        a.rect = QRectF(x0, l.box.center().y() - h / 2, right - x0, h);
        a.lineY = l.box.bottom();
        a.id = QStringLiteral("p%1-l%2").arg(page + 1).arg(out.size() + 1);
        out << a;
    }
    return out;
}

// Right edge of the printed words of a recognised line: the leader characters (dots, underscores) a scan reads after them do not count.
static double wordsRight(const TextLine& tl) {
    // tokens made only of punctuation (what a scan makes of a dotted leader: "..........,") are not words
    double r = tl.box.left(), tokRight = r;
    bool alnum = false;
    auto flush = [&] { if (alnum) r = std::max(r, tokRight); alnum = false; };
    for (const TextChar& c : tl.chars) {
        if (c.ch.isSpace()) { flush(); continue; }
        if (c.ch.isLetterOrNumber()) alnum = true;
        tokRight = c.box.right();
    }
    flush();
    return r;
}

struct Tok { QString text; double l, r; };
// The words of a recognised line, each with its horizontal extent. Dotted leaders misread as letters make noise tokens: callers
// only take tokens that end before the leader starts.
static QVector<Tok> tokensOf(const TextLine& tl) {
    QVector<Tok> out; Tok cur{QString(), 0, 0};
    auto flush = [&] { if (!cur.text.isEmpty()) out << cur; cur = Tok{QString(), 0, 0}; };
    for (const TextChar& c : tl.chars) {
        if (c.ch.isSpace()) { flush(); continue; }
        if (cur.text.isEmpty()) cur.l = c.box.left();
        cur.text += c.ch; cur.r = c.box.right();
    }
    flush();
    return out;
}
static bool hasAlnum(const QString& t) { for (QChar c : t) if (c.isLetterOrNumber()) return true; return false; }

// Estimated tilt of a scan in degrees (the rotation that makes the ink rows sharpest): ruled lines and text baselines line up.
static double estimateSkew(const QImage& g, int thr) {
    const int W = g.width(), H = g.height();
    QVector<QPoint> pts;
    for (int y = 0; y < H; y += 2) { const uchar* r = g.constScanLine(y); for (int x = 0; x < W; x += 2) if (r[x] < thr) pts << QPoint(x, y); }
    if (pts.size() < 500) return 0;
    QVector<int> hist((H + W) / 2 + 8);
    auto score = [&](double a) {
        const double sn = std::sin(a * M_PI / 180), cs = std::cos(a * M_PI / 180);
        std::fill(hist.begin(), hist.end(), 0);
        for (const QPoint& p : pts) { const int yy = int((p.x() * sn + p.y() * cs + W) / 2.0); if (yy >= 0 && yy < hist.size()) ++hist[yy]; }   // 2 px bins
        double sc = 0; for (int v : hist) sc += double(v) * v;
        return sc;
    };
    double best = 0, bestScore = score(0);
    for (double a = -3.0; a <= 3.001; a += 0.25) { const double sc = score(a); if (sc > bestScore * 1.01) { bestScore = sc; best = a; } }
    const double centre = best;
    for (double a = centre - 0.2; a <= centre + 0.201; a += 0.05) { const double sc = score(a); if (sc > bestScore) { bestScore = sc; best = a; } }
    return best;
}

Area areaFromLine(int page, const QRectF& line, bool dotted, const QVector<TextLine>& lines) {
    Area a; a.page = page; a.kind = AreaKind::Text; a.leader = dotted; a.confidence = 0.7; a.lineY = line.y();
    const double h = 16;
    a.rect = QRectF(line.left(), line.y() - h, line.width(), h + 1);
    // label: text on the same row to the left (nearest), else the text line right above
    double best = 1e9; QString bt;
    for (const TextLine& tl : lines) {
        const double mid = tl.box.center().y();
        double score = 1e9; QString t;
        if (std::abs(mid - (line.y() - 5)) < 9) {
            // the words of this row that end where the line starts (what the scan read over the dots is noise)
            double right = -1;
            for (const Tok& k : tokensOf(tl)) if (k.r <= line.left() + 8 && k.l < line.left() && hasAlnum(k.text)) { t += (t.isEmpty() ? "" : " ") + k.text; right = std::max(right, k.r); }
            if (right >= 0) score = std::max(0.0, line.left() - right);
        }
        if (score >= 1e9) {
            t = tl.text(); t.remove(QRegularExpression("[_.\\x{2026}\\x{B7}]{2,}"));
            if (tl.box.bottom() <= line.y() && line.y() - tl.box.bottom() < 14 && tl.box.left() < a.rect.right() && tl.box.right() > a.rect.left()) score = 60 + line.y() - tl.box.bottom();
        }
        t.remove(QRegularExpression("[\\s:;,.\\-_\\x{2026}\\x{B7}]+$")); t = t.trimmed();
        if (t.isEmpty()) continue;
        if (score < 200 && score < best) { best = score; bt = t; }
    }
    a.label = bt;
    // start after the printed words of the label on this row, and do not climb into the text line above
    for (const TextLine& tl : lines) if (std::abs(tl.box.center().y() - (line.y() - 5)) < 9)
        for (const Tok& k : tokensOf(tl)) if (hasAlnum(k.text) && k.l < a.rect.left() - 0.5 && k.r > a.rect.left() && k.r < a.rect.left() + 12) a.rect.setLeft(k.r + 4);
    double top = line.y() - 16;
    for (const TextLine& tl : lines)
        if (tl.box.bottom() < line.y() - 4 && tl.box.bottom() > top - 1 && tl.box.right() > a.rect.left() && tl.box.left() < a.rect.right()) top = std::max(top, tl.box.bottom() + 1);
    a.rect.setTop(std::min(top, line.y() - 10));
    return a;
}

QVector<Area> detectFromRaster(int page, const QImage& img, double scale, const QVector<TextLine>& lines) {
    QVector<Area> out;
    if (img.isNull() || scale <= 0) return out;
    QImage g = img.format() == QImage::Format_Grayscale8 ? img : img.convertToFormat(QImage::Format_Grayscale8);
    int W = g.width(), H = g.height();
    // paper level = a high percentile of the brightness; "ink" is clearly darker than that
    int hist[256] = {};
    for (int y = 0; y < H; y += 2) { const uchar* r = g.constScanLine(y); for (int x = 0; x < W; x += 2) ++hist[r[x]]; }
    long total = 0; for (int v : hist) total += v;
    long acc = 0; int paper = 255;
    for (int v = 255; v >= 0; --v) { acc += hist[v]; if (acc > total * 0.35) { paper = v; break; } }   // the brightest third is paper
    const int thr = std::max(60, int(paper * 0.62));
    // a crooked scan breaks every long line into short pieces: straighten it first, and map the findings back
    QTransform back;                                           // straightened pixels -> picture pixels
    const double skew = estimateSkew(g, thr);
    if (std::abs(skew) >= 0.25) {
        QTransform rot; rot.translate(W / 2.0, H / 2.0); rot.rotate(skew); rot.translate(-W / 2.0, -H / 2.0);
        const QTransform tm = QImage::trueMatrix(rot, W, H);
        QImage straight = g.transformed(rot, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
        // transformed() fills the corners with black: make them paper
        QImage mask(g.size(), QImage::Format_Grayscale8); mask.fill(255);
        const QImage maskT = mask.transformed(rot, Qt::FastTransformation).convertToFormat(QImage::Format_Grayscale8);
        for (int y = 0; y < straight.height(); ++y) { uchar* r = straight.scanLine(y); const uchar* m = maskT.constScanLine(y); for (int x = 0; x < straight.width(); ++x) if (m[x] < 128) r[x] = uchar(paper); }
        g = straight; W = g.width(); H = g.height(); back = tm.inverted();
    }
    auto dark = [&](const uchar* row, int x) { return row[x] < thr; };
    struct Seg { int x0, x1, y0, y1; bool dotted; };
    QVector<Seg> segs;
    const int minSolid = int(40 * scale), minDots = int(18 * scale), gapOk = std::max(1, int(1.2 * scale));
    const int maxDotLen = std::max(2, int(2.4 * scale)), maxDotGap = int(6 * scale);
    for (int y = 0; y < H; ++y) {
        const uchar* row = g.constScanLine(y);
        int x = 0;
        while (x < W) {
            while (x < W && !dark(row, x)) ++x;
            if (x >= W) break;
            // one chain: runs of ink separated by small gaps (solid, gap <= gapOk) or by regular dot gaps
            int start = x, lastEnd = x, runs = 0, solid = 0, curSolid = 0, shortRuns = 0, cur = x;
            QVector<QPair<int,int>> runPos;
            while (cur < W) {
                int rs = cur; while (cur < W && dark(row, cur)) ++cur;
                const int len = cur - rs;
                ++runs; if (len <= maxDotLen) ++shortRuns;
                lastEnd = cur;
                int ge = cur; while (ge < W && !dark(row, ge)) ++ge;
                const int gap = ge - cur;
                curSolid += len;
                runPos << qMakePair(rs, cur);
                if (ge >= W || gap > maxDotGap) { solid = std::max(solid, curSolid); cur = ge; break; }
                if (gap <= gapOk) curSolid += gap;
                else { solid = std::max(solid, curSolid); curSolid = 0; if (len > maxDotLen * 2) { cur = ge; break; } }
                cur = ge;
            }
            const int span = lastEnd - start;
            const bool isSolid = solid >= minSolid * 0.9 && span >= minSolid && solid >= span * 0.85;
            // dots: the longest stretch of tiny, evenly spaced marks (the chain may also hold the letters of the word before them)
            int dStart = 0, dEnd = 0;
            if (!isSolid) {
                const int n = runPos.size();
                int bestLen = 0;
                for (int i = 0; i < n; ++i) {
                    if (runPos[i].second - runPos[i].first > maxDotLen) continue;
                    double mean = 0; int cnt = 0, j = i;
                    while (j + 1 < n && runPos[j + 1].second - runPos[j + 1].first <= maxDotLen) {
                        const int gp = runPos[j + 1].first - runPos[j].second;
                        if (cnt >= 2 && (gp < mean * 0.6 || gp > mean * 1.5)) break;
                        if (gp > maxDotGap || gp < int(1.2 * scale)) break;
                        mean = (mean * cnt + gp) / (cnt + 1); ++cnt; ++j;
                    }
                    if (j - i + 1 > bestLen) { bestLen = j - i + 1; dStart = runPos[i].first; dEnd = runPos[j].second; }
                }
                if (bestLen < 8) dStart = dEnd = 0;
            }
            const bool isDots = !isSolid && dEnd - dStart >= minDots;
            if (isDots) { start = dStart; lastEnd = dEnd; }
            if (isSolid || isDots) segs.append({start, lastEnd, y, y, isDots});
            x = std::max(cur, lastEnd + 1);
        }
    }
    // merge rows of the same line (same x range within a few px, consecutive rows)
    QVector<Seg> lineSegs;
    std::sort(segs.begin(), segs.end(), [](const Seg& a, const Seg& b) { return a.y0 != b.y0 ? a.y0 < b.y0 : a.x0 < b.x0; });
    QVector<bool> used(segs.size(), false);
    const int tol = int(3 * scale);
    for (int i = 0; i < segs.size(); ++i) {
        if (used[i]) continue;
        Seg s = segs[i]; used[i] = true;
        bool grew = true;
        while (grew) {
            grew = false;
            for (int j = i + 1; j < segs.size(); ++j) {
                if (used[j]) continue;
                const Seg& o = segs[j];
                if (o.y0 > s.y1 + 1) break;
                if (o.y0 >= s.y0 && std::abs(o.x0 - s.x0) <= tol * 4 && std::abs(o.x1 - s.x1) <= tol * 4 && o.dotted == s.dotted) {
                    s.y1 = std::max(s.y1, o.y1); s.x0 = std::min(s.x0, o.x0); s.x1 = std::max(s.x1, o.x1); used[j] = true; grew = true;
                }
            }
        }
        // underlines are thin; a thick bar is a table edge, a frame or a heading rule
        if (s.y1 - s.y0 + 1 > std::max(4, int(2.5 * scale))) continue;
        // a rule or a leader stands alone: little other ink right below it, and (for dots) none right above
        auto density = [&](int ya, int yb) {
            long ink = 0, n = 0;
            for (int yy = std::max(0, ya); yy <= std::min(H - 1, yb); ++yy) { const uchar* r = g.constScanLine(yy); for (int xx = s.x0; xx <= std::min(W - 1, s.x1); ++xx) { ++n; if (r[xx] < thr) ++ink; } }
            return n ? double(ink) / n : 0.0;
        };
        const int gapPx = std::max(2, int(1.2 * scale)), bandPx = std::max(3, int(2.5 * scale));
        const double below = density(s.y1 + gapPx, s.y1 + gapPx + bandPx);
        const double above = density(s.y0 - gapPx - bandPx, s.y0 - gapPx);
        if (below > 0.12 || above > 0.15) continue;
        lineSegs << s;
    }
    // to page space; skip underlines of printed words (heading underline) and keep the rest
    struct Cand { QRectF line; bool dotted; };
    QVector<Cand> cands;
    for (const Seg& s : lineSegs) {
        const QPointF q0 = back.map(QPointF(s.x0, (s.y0 + s.y1) / 2.0)), q1 = back.map(QPointF(s.x1, (s.y0 + s.y1) / 2.0));
        const double x0 = std::min(q0.x(), q1.x()) / scale, x1 = std::max(q0.x(), q1.x()) / scale, y = (q0.y() + q1.y()) / 2.0 / scale;
        bool underlinesText = false;
        for (const TextLine& tl : lines) {
            if (tl.box.bottom() > y + 1.5 || tl.box.bottom() < y - 5) continue;
            const double ov = std::min(x1, tl.box.right()) - std::max(x0, tl.box.left());
            if (ov > 0 && ov >= 0.7 * (x1 - x0) && !tl.text().contains(QRegularExpression("[_.\\x{2026}\\x{B7}]{3,}")) && tl.box.width() >= 0.7 * (x1 - x0) && !s.dotted) { underlinesText = true; break; }
        }
        if (!underlinesText) cands << Cand{QRectF(x0, y, x1 - x0, 0), s.dotted};
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.line.y() != b.line.y() ? a.line.y() < b.line.y() : a.line.x() < b.line.x(); });
    for (int i = 0; i < cands.size(); ++i)                       // two chains on one row that overlap are one line
        for (int j = i + 1; j < cands.size();) {
            const QRectF &a = cands[i].line, &b = cands[j].line;
            const double ov = std::min(a.right(), b.right()) - std::max(a.left(), b.left());
            const double gapX = std::max(a.left(), b.left()) - std::min(a.right(), b.right());          // > 0: apart
            const bool joinable = cands[i].dotted == cands[j].dotted && std::abs(a.y() - b.y()) < 2.5 && gapX > 0 && gapX < (cands[i].dotted ? 14 : 8);   // one line broken by noise
            if (joinable || (std::abs(a.y() - b.y()) < 3 && ov > 0.5 * std::min(a.width(), b.width()))) {
                cands[i].line = QRectF(std::min(a.left(), b.left()), a.y(), std::max(a.right(), b.right()) - std::min(a.left(), b.left()), 0);
                cands.remove(j);
            } else ++j;
        }
    for (const Cand& c : cands) {
        Area a = areaFromLine(page, c.line, c.dotted, lines);
        a.id = QStringLiteral("p%1-r%2").arg(page + 1).arg(out.size() + 1);
        out << a;
    }
    // ---- check boxes: small hollow squares (a closed outline with nothing inside), labelled by the words to their right
    {
        const int minSide = std::max(5, int(6.5 * scale)), maxSide = int(16 * scale);
        QVector<uchar> seen(size_t(W) * H, 0);
        QVector<int> stack;
        auto isDark = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H && g.constScanLine(y)[x] < thr; };
        auto darkNear = [&](int x, int y, int r) { for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) if (isDark(x + dx, y + dy)) return true; return false; };
        for (int y0 = 0; y0 < H; ++y0) {
            const uchar* row = g.constScanLine(y0);
            for (int x0 = 0; x0 < W; ++x0) {
                if (row[x0] >= thr || seen[size_t(y0) * W + x0]) continue;
                int minX = x0, maxX = x0, minY = y0, maxY = y0; long n = 0;
                stack.clear(); stack << (y0 * W + x0); seen[size_t(y0) * W + x0] = 1;
                while (!stack.isEmpty()) {
                    const int v = stack.takeLast(); const int x = v % W, y = v / W; ++n;
                    minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y);
                    const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
                    for (int k = 0; k < 4; ++k) if (isDark(nx[k], ny[k]) && !seen[size_t(ny[k]) * W + nx[k]]) { seen[size_t(ny[k]) * W + nx[k]] = 1; stack << (ny[k] * W + nx[k]); }
                }
                const int bw = maxX - minX + 1, bh = maxY - minY + 1;
                if (bw < minSide || bh < minSide || bw > maxSide || bh > maxSide) continue;
                const double ratio = double(bw) / bh;
                if (ratio < 0.75 || ratio > 1.33) continue;
                // sharp corners (a letter "O" has none), a closed outline on every side, and an empty inside
                const int cin = 1;
                if (!darkNear(minX + cin, minY + cin, 1) || !darkNear(maxX - cin, minY + cin, 1) || !darkNear(minX + cin, maxY - cin, 1) || !darkNear(maxX - cin, maxY - cin, 1)) continue;
                const int band = std::max(2, int(0.18 * std::min(bw, bh)));
                int good = 0, total = 0;
                for (int i = int(0.2 * bw); i <= int(0.8 * bw); ++i) {
                    ++total; bool t = false, b = false;
                    for (int k = 0; k < band && !(t && b); ++k) { t = t || isDark(minX + i, minY + k); b = b || isDark(minX + i, maxY - k); }
                    good += t && b ? 1 : 0;
                }
                for (int j = int(0.2 * bh); j <= int(0.8 * bh); ++j) {
                    ++total; bool l = false, r = false;
                    for (int k = 0; k < band && !(l && r); ++k) { l = l || isDark(minX + k, minY + j); r = r || isDark(maxX - k, minY + j); }
                    good += l && r ? 1 : 0;
                }
                if (good < total * 0.9) continue;
                long inner = 0, innerN = 0;
                for (int y = minY + int(0.3 * bh); y <= maxY - int(0.3 * bh); ++y) for (int x = minX + int(0.3 * bw); x <= maxX - int(0.3 * bw); ++x) { ++innerN; if (isDark(x, y)) ++inner; }
                if (innerN == 0 || double(inner) / innerN > 0.1) continue;
                const QPointF c = back.map(QPointF((minX + maxX + 1) / 2.0, (minY + maxY + 1) / 2.0));
                Area a; a.page = page; a.kind = AreaKind::Checkbox; a.confidence = 0.7;
                const double side = (bw + bh) / 2.0 / scale;
                a.rect = QRectF(c.x() / scale - side / 2, c.y() / scale - side / 2, side, side);
                // label: the words on the same row that start just right of the box
                QString label; double edge = a.rect.right();
                for (const TextLine& tl : lines) {
                    if (std::abs(tl.box.center().y() - a.rect.center().y()) > 8) continue;
                    for (const Tok& k : tokensOf(tl)) {
                        if (!hasAlnum(k.text) || k.l < a.rect.right() - 1) continue;
                        if (label.isEmpty() ? k.l - a.rect.right() > 18 : k.l - edge > 8) continue;
                        label += (label.isEmpty() ? "" : " ") + k.text; edge = k.r;
                    }
                }
                a.label = label.trimmed();
                bool dup = false; for (const Area& o : out) if (o.kind == AreaKind::Checkbox && o.rect.intersects(a.rect)) { dup = true; break; }
                if (dup) continue;
                a.id = QStringLiteral("p%1-c%2").arg(page + 1).arg(out.size() + 1);
                out << a;
            }
        }
    }
    return out;
}

void uniformFieldHeight(QVector<Area>& a, const QVector<TextLine>& lines) {
    auto base = [](const Area& x) { return x.lineY > 0 ? x.lineY : x.rect.bottom(); };
    auto standing = [&](const Area& x) { return x.kind == AreaKind::Text && x.lineY > 0; };
    double h = 18;
    for (int i = 0; i < a.size(); ++i) {
        if (!standing(a[i])) continue;
        for (int j = i + 1; j < a.size(); ++j) {
            if (!standing(a[j]) || a[i].page != a[j].page) continue;
            const double ov = std::min(a[i].rect.right(), a[j].rect.right()) - std::max(a[i].rect.left(), a[j].rect.left());
            const double d = std::abs(base(a[i]) - base(a[j]));
            if (ov > 4 && d > 3) h = std::min(h, d - 1);         // two boxes one above the other must not touch
        }
        for (const TextLine& tl : lines) {                          // nor climb into the text row above
            const double clear = base(a[i]) - tl.box.bottom();
            if (clear > 3 && clear < 16 && tl.box.right() > a[i].rect.left() + 2 && tl.box.left() < a[i].rect.right() - 2) h = std::min(h, clear - 0.5);
        }
    }
    const double room = std::clamp(h, 11.0, 18.0);
    h = std::clamp(h, 11.0, 16.0);
    for (Area& x : a) {
        if (!standing(x)) continue;
        x.room = room;
        x.rect = QRectF(x.rect.left(), base(x) - h, x.rect.width(), h);
        x.fontSize = std::clamp(std::floor(h * 0.85), 9.0, 12.0);
    }
}

void uniformFontSize(QVector<Area>& a) {
    double minH = 1e9;
    for (const Area& x : a) if (x.kind == AreaKind::Text && x.fontSize <= 0) minH = std::min(minH, x.rect.height());
    if (minH > 1e8) return;
    const double fs = std::clamp(std::floor(minH * 0.85), 8.0, 12.0);
    for (Area& x : a) if (x.kind == AreaKind::Text && x.fontSize <= 0) x.fontSize = fs;
}

static bool garbledWord(const QString& w) {
    if (w.size() < 4) return false;
    bool lower = false, letters = false, digits = false;
    for (int i = 0; i < w.size(); ++i) {
        const QChar c = w[i];
        if (c.isDigit()) digits = true;
        if (c.isLetter()) letters = true;
        if (c.isLower()) lower = true;
        else if (c.isUpper() && i > 0 && lower && !w[i - 1].isUpper()) return true;     // a capital after lower case inside a word
    }
    return letters && digits;
}
static int editDistance(const QString& a, const QString& b) {
    QVector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (int j = 0; j <= b.size(); ++j) prev[j] = j;
    for (int i = 1; i <= a.size(); ++i) {
        cur[0] = i;
        for (int j = 1; j <= b.size(); ++j) cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
        std::swap(prev, cur);
    }
    return prev[b.size()];
}
QString fixGarbledLabel(const QString& label, const QStringList& vocab) {
    QStringList out;
    for (const QString& w : label.split(' ', Qt::SkipEmptyParts)) {
        if (!garbledWord(w)) { out << w; continue; }
        QString best; int bd = 3;
        for (const QString& v : vocab) {
            if (garbledWord(v) || std::abs(v.size() - w.size()) > 2) continue;
            const int d = editDistance(w.toLower(), v.toLower());
            if (d < bd) { bd = d; best = v; }
        }
        if (!best.isEmpty() && bd <= 2 && bd * 2 < w.size()) {
            if (w.at(0).isUpper() && best.at(0).isLower()) best[0] = best.at(0).toUpper();
            out << best;
        } else out << w;
    }
    return out.join(' ');
}
void cleanLabels(QVector<Area>& a, const QVector<TextLine>& lines) {
    QStringList vocab;
    for (const TextLine& tl : lines) for (const QString& w : tl.text().split(QRegularExpression("[^\\p{L}\\p{N}]+"), Qt::SkipEmptyParts)) if (w.size() >= 3 && !vocab.contains(w)) vocab << w;
    for (Area& x : a) if (!x.label.isEmpty()) {
        QString t = x.label; t.replace(QRegularExpression("[^\\p{L}\\p{N}\\s]"), " ");
        const QString fixed = fixGarbledLabel(t.simplified(), vocab);
        if (fixed != t.simplified()) x.label = fixed;
    }
}

QVector<Area> detectScan(const PdfDoc& d, int page, const QVector<TextLine>& lines) {
    RenderOptions ro; ro.scale = 3; ro.annotations = false;
    const QImage im = const_cast<PdfDoc&>(d).render(page, ro);
    QVector<Area> a = detectFromRaster(page, im, ro.scale, lines);
    for (const Area& l : detectFromLabels(page, lines, d.pageSize(page))) {
        bool covered = false;
        for (const Area& r : a) if (r.rect.adjusted(-2, -6, 2, 6).intersects(l.rect)) { covered = true; break; }
        // a colon that ends a wrapped line of a paragraph has text right below it: not a blank to fill
        for (const TextLine& tl : lines) if (!covered && tl.box.top() > l.rect.center().y() && tl.box.top() < l.rect.bottom() + 8 && tl.box.right() > l.rect.left() && tl.box.left() < l.rect.right()) covered = true;
        if (!covered) a << l;
    }
    uniformFieldHeight(a, lines);
    cleanLabels(a, lines);
    std::sort(a.begin(), a.end(), [](const Area& x, const Area& y) { return x.rect.top() != y.rect.top() ? x.rect.top() < y.rect.top() : x.rect.left() < y.rect.left(); });
    for (int i = 0; i < a.size(); ++i) a[i].id = QStringLiteral("p%1-s%2").arg(page + 1).arg(i + 1);
    return a;
}

bool isPictureOnly(const PdfDoc& d, int page) {
    if (!listPageFields(d, page).isEmpty()) return false;
    const auto imgs = edit::pageImages(const_cast<PdfDoc&>(d), page);
    if (imgs.isEmpty()) return false;
    // a scan often carries a clip or background rectangle as big as the picture or the page: that is not a drawn box or line
    const QSizeF ps = d.pageSize(page);
    for (const QRectF& r : pagePaths(d, page)) {
        if (r.width() >= 0.85 * ps.width() && r.height() >= 0.85 * ps.height()) continue;
        bool pictureEdge = false;
        for (const auto& im : imgs) if (r.adjusted(-3, -3, 3, 3).contains(im.box) || im.box.adjusted(-3, -3, 3, 3).contains(r)) { pictureEdge = true; break; }
        if (!pictureEdge) return false;
    }
    return true;
}

bool snapToWholeCandidate(Area& m, const QVector<Area>& local) {
    if (m.kind != AreaKind::Text && m.kind != AreaKind::Comb) return false;
    const double mw = m.rect.width();
    if (mw <= 0) return false;
    const Area* best = nullptr; double bestScore = 1e9;
    for (const Area& l : local) {
        if (l.page != m.page || (l.kind != AreaKind::Text && l.kind != AreaKind::Comb)) continue;
        const double ly = l.lineY >= 0 ? l.lineY : l.rect.bottom(), my = m.lineY >= 0 ? m.lineY : m.rect.bottom();
        const double dy = std::abs(ly - my), dx = std::abs(l.rect.left() - m.rect.left());
        const double ratio = l.rect.width() / mw;
        if (dy > 6 || dx > 12 || ratio < 0.8 || ratio > 1.25) continue;    // not the same line, or only a piece of it / a longer run
        const double score = dy + dx;
        if (score < bestScore) { bestScore = score; best = &l; }
    }
    if (!best) return false;
    const QString label = m.label;
    const double conf = m.confidence;
    const QString id = m.id;
    m = *best;
    if (!label.isEmpty()) m.label = label;                              // the model read the whole label
    m.confidence = std::max(conf, best->confidence);
    m.id = id;
    return true;
}

bool looksFragmented(const QVector<Area>& a) {
    const int n = a.size();
    if (n < 3) return true;
    if (n > 25) return true;
    if (n < 6) return false;
    QList<double> w; int shortOnes = 0, unlabeled = 0;
    for (const Area& x : a) { w << x.rect.width(); if (x.rect.width() < 45) ++shortOnes; if (x.label.isEmpty()) ++unlabeled; }
    std::sort(w.begin(), w.end());
    return w[w.size() / 2] < 45 || shortOnes * 10 >= n * 4 || unlabeled * 2 >= n;
}

AiReason aiReasonForAreas(bool pictureOnly, const QVector<Area>& a) {
    if (pictureOnly) return AiReason::Scanned;
    if (a.size() < 3) return AiReason::Few;
    return looksFragmented(a) ? AiReason::Fragmented : AiReason::None;
}
AiReason aiReasonForValues(bool pictureOnly, int rows, int low) {
    if (pictureOnly) return AiReason::Scanned;
    if (rows < 3) return AiReason::Few;
    return low * 2 > rows ? AiReason::LowConfidence : AiReason::None;
}

QVector<Area> detectPage(const PdfDoc& d, int page) {
    const QVector<TextLine> lines = d.textLines(page);
    if (isPictureOnly(d, page)) return detectScan(d, page, lines);   // scans: lines and dotted leaders from the picture, plus the recognised labels
    QVector<Area> a = detectAreas(page, pagePaths(d, page), lines);
    uniformFieldHeight(a, lines);                                       // areas standing on a line (dot/underscore leaders) line up with each other
    uniformFontSize(a);                                                 // and every field of the page gets the same type size
    cleanLabels(a, lines);
    return a;
}

} // namespace folio::fill
