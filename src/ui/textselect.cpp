#include "ui/textselect.h"
#include <QApplication>
#include <QPalette>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <cmath>

namespace folio {
TextSelection::TextSelection(DocView* v) : Overlay(v), m_view(v) {
    connect(v->doc(), &PdfDoc::changed, this, [this] { m_cache.clear(); clear(); });
}

const TextSelection::PageText& TextSelection::pageText(int page) {
    PageText& pt = m_cache[page];
    if (pt.gen != m_view->doc()->generation() || pt.lines.isEmpty()) {
        pt = PageText();
        pt.gen = m_view->doc()->generation();
        try { pt.lines = m_view->doc()->textLines(page); } catch (...) {}
        int n = 0;
        for (const auto& l : pt.lines) { pt.lineStart << n; n += int(l.chars.size()); }
        pt.total = n;
    }
    return pt;
}

TextSelection::Pos TextSelection::charAt(int page, const QPointF& pt) {
    const PageText& t = pageText(page);
    if (t.lines.isEmpty()) return {};
    int bestLine = -1; double bestD = 1e18;
    for (int i = 0; i < t.lines.size(); ++i) {
        const QRectF& b = t.lines[i].box;
        double dy = pt.y() < b.top() ? b.top() - pt.y() : (pt.y() > b.bottom() ? pt.y() - b.bottom() : 0);
        double dx = pt.x() < b.left() ? b.left() - pt.x() : (pt.x() > b.right() ? pt.x() - b.right() : 0);
        double d = dy * 4 + dx * 0.25;
        if (d < bestD) { bestD = d; bestLine = i; }
    }
    const auto& ln = t.lines[bestLine];
    int best = 0; double bd = 1e18;
    for (int i = 0; i < ln.chars.size(); ++i) {
        double cx = ln.chars[i].box.center().x();
        double d = std::abs(pt.x() - cx);
        if (d < bd) { bd = d; best = i; }
    }
    return {page, t.lineStart[bestLine] + best};
}

QVector<QRectF> TextSelection::rectsFor(int page, int a, int b) {
    QVector<QRectF> out;
    const PageText& t = pageText(page);
    for (int li = 0; li < t.lines.size(); ++li) {
        int s = t.lineStart[li], e = s + int(t.lines[li].chars.size()) - 1;
        int lo = std::max(a, s), hi = std::min(b, e);
        if (lo > hi) continue;
        QRectF r;
        for (int i = lo; i <= hi; ++i) r = r.united(t.lines[li].chars[i - s].box);
        out << r;
    }
    return out;
}

QString TextSelection::textFor(int page, int a, int b) {
    QString out;
    const PageText& t = pageText(page);
    for (int li = 0; li < t.lines.size(); ++li) {
        int s = t.lineStart[li], e = s + int(t.lines[li].chars.size()) - 1;
        int lo = std::max(a, s), hi = std::min(b, e);
        if (lo > hi) continue;
        if (!out.isEmpty()) out += '\n';
        for (int i = lo; i <= hi; ++i) out += t.lines[li].chars[i - s].ch;
    }
    return out;
}

QList<SelectedPage> TextSelection::pages() const {
    QList<SelectedPage> out;
    if (!m_has) return out;
    auto* self = const_cast<TextSelection*>(this);
    Pos a = m_anchor < m_head ? m_anchor : m_head, b = m_anchor < m_head ? m_head : m_anchor;
    for (int p = a.page; p <= b.page; ++p) {
        int lo = p == a.page ? a.idx : 0;
        int hi = p == b.page ? b.idx : self->pageText(p).total - 1;
        SelectedPage sp; sp.page = p; sp.rects = self->rectsFor(p, lo, hi); sp.text = self->textFor(p, lo, hi);
        if (!sp.rects.isEmpty()) out << sp;
    }
    return out;
}

QString TextSelection::text() const {
    QStringList parts;
    for (const auto& p : pages()) parts << p.text;
    return parts.join('\n');
}

void TextSelection::clear() {
    if (!m_has) return;
    m_has = false; m_dragging = false;
    emit changed(); emit updateRequested();
}

void TextSelection::selectAll() {
    int n = m_view->pageCount();
    if (n == 0) return;
    m_anchor = {0, 0}; m_head = {n - 1, std::max(0, pageText(n - 1).total - 1)};
    m_has = true;
    emit changed(); emit updateRequested();
}

void TextSelection::selectRange(int page, int a, int b) {
    m_anchor = {page, a}; m_head = {page, b}; m_has = true;
    emit changed(); emit updateRequested();
}

void TextSelection::paintPage(QPainter& p, DocView&, int page) {
    if (!m_has) return;
    Pos a = m_anchor < m_head ? m_anchor : m_head, b = m_anchor < m_head ? m_head : m_anchor;
    if (page < a.page || page > b.page) return;
    int lo = page == a.page ? a.idx : 0;
    int hi = page == b.page ? b.idx : pageText(page).total - 1;
    QColor c = QApplication::palette().color(QPalette::Highlight); c.setAlpha(110);
    for (const QRectF& r : rectsFor(page, lo, hi)) p.fillRect(r, c);
}

bool TextSelection::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || !h.valid()) return false;
    Pos p = charAt(h.page, h.pt);
    if (p.page < 0) { clear(); return false; }
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_clicks = (now - m_lastClick < 450 && m_has && m_anchor == m_head) ? m_clicks + 1 : 1;
    m_lastClick = now;
    if (m_clicks == 3) {   // line
        const PageText& t = pageText(p.page);
        for (int li = 0; li < t.lines.size(); ++li) {
            int s = t.lineStart[li], en = s + int(t.lines[li].chars.size()) - 1;
            if (p.idx >= s && p.idx <= en) { selectRange(p.page, s, en); break; }
        }
        m_dragging = false; return true;
    }
    m_anchor = m_head = p; m_has = true; m_dragging = true;
    emit changed(); emit updateRequested();
    return true;
}

bool TextSelection::mouseMove(DocView& v, const PageHit&, QMouseEvent* e) {
    if (!m_dragging) return false;
    PageHit h = v.hitTest(e->position().toPoint(), true);
    if (!h.valid()) return true;
    Pos p = charAt(h.page, h.pt);
    if (p.page >= 0 && !(p == m_head)) { m_head = p; emit changed(); emit updateRequested(); }
    return true;
}

bool TextSelection::mouseRelease(DocView&, const PageHit&, QMouseEvent*) {
    bool was = m_dragging;
    m_dragging = false;
    if (was && m_anchor == m_head && m_clicks == 1) { m_has = false; emit changed(); emit updateRequested(); }
    return was;
}

bool TextSelection::mouseDoubleClick(DocView&, const PageHit& h, QMouseEvent*) {
    if (!h.valid()) return false;
    Pos p = charAt(h.page, h.pt);
    if (p.page < 0) return false;
    const PageText& t = pageText(p.page);
    int li = 0;
    while (li + 1 < t.lines.size() && t.lineStart[li + 1] <= p.idx) ++li;
    const auto& ln = t.lines[li];
    int s = t.lineStart[li], i = p.idx - s, a = i, b = i;
    auto word = [](QChar c) { return c.isLetterOrNumber() || c == '_'; };
    while (a > 0 && word(ln.chars[a - 1].ch)) --a;
    while (b + 1 < ln.chars.size() && word(ln.chars[b + 1].ch)) ++b;
    selectRange(p.page, s + a, s + b);
    m_clicks = 2; m_lastClick = QDateTime::currentMSecsSinceEpoch();
    return true;
}

QCursor TextSelection::cursorAt(DocView&, const PageHit& h) {
    if (!h.valid()) return {};
    for (const auto& ln : pageText(h.page).lines) if (ln.box.adjusted(-2, -2, 2, 2).contains(h.pt)) return QCursor(Qt::IBeamCursor);
    return {};
}
} // namespace folio
