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

bool isPictureOnly(const PdfDoc& d, int page) {
    if (!pagePaths(d, page).isEmpty() || !listPageFields(d, page).isEmpty()) return false;
    return !edit::pageImages(const_cast<PdfDoc&>(d), page).isEmpty();
}

QVector<Area> detectPage(const PdfDoc& d, int page) {
    const QVector<TextLine> lines = d.textLines(page);
    QVector<Area> a = detectAreas(page, pagePaths(d, page), lines);
    if (a.isEmpty() && isPictureOnly(d, page)) a = detectFromLabels(page, lines, d.pageSize(page));   // scans: no ruled boxes, only the recognised labels
    return a;
}

} // namespace folio::fill
