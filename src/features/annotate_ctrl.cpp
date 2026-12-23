#include "features/annotate_ctrl.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include "ui/textselect.h"
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace folio::annot {

StyleState& StyleState::instance() { static StyleState s; return s; }

QVector<QColor> markupPalette() {
    return {QColor(255, 213, 74), QColor(124, 222, 132), QColor(120, 190, 255), QColor(255, 143, 196), QColor(255, 170, 80), QColor(190, 150, 255)};
}
QString author() {
    QString a = settings::store().value("author").toString().trimmed();
    return a.isEmpty() ? defaultAuthor() : a;
}

AnnotController::AnnotController(DocumentPage* p) : QObject(p), m_page(p), m_doc(p->doc()), m_view(p->view()) {
    connect(m_doc, &PdfDoc::changed, this, &AnnotController::onDocChanged);
    m_primeTimer = new QTimer(this);
    m_primeTimer->setSingleShot(true);
    m_primeTimer->setInterval(0);
    connect(m_primeTimer, &QTimer::timeout, this, &AnnotController::prime);
    connect(m_view, &DocView::viewChanged, m_primeTimer, qOverload<>(&QTimer::start));
    m_primeTimer->start();
}

void AnnotController::onDocChanged(const QList<int>& pages) {
    if (pages.isEmpty()) m_cache.clear();
    else for (int p : pages) m_cache.remove(p);
    // drop selected annotations that no longer exist
    QVector<Ref> keep;
    for (const Ref& r : m_sel) { Spec s; if (r.page < m_doc->pageCount() && find(r, &s)) keep << r; }
    if (keep != m_sel) { m_sel = keep; emit selectionChanged(); }
    emit annotationsChanged(pages);
    m_primeTimer->start();
}

void AnnotController::prime() {          // fill the cache one page per tick, visible pages first
    if (m_view->pageCount() == 0) return;
    for (int p : m_view->visiblePages()) {
        if (p < m_doc->pageCount() && !m_cache.contains(p)) { try { specs(p); } catch (...) {} m_primeTimer->start(); return; }
    }
}

const QVector<Spec>& AnnotController::specs(int page) {
    auto it = m_cache.find(page);
    if (it != m_cache.end() && it->first == m_doc->generation()) return it->second;
    QVector<Spec> l;
    try { l = list(*m_doc, page); } catch (...) {}
    auto& e = m_cache[page];
    e = {m_doc->generation(), l};
    return e.second;
}
const QVector<Spec>* AnnotController::cached(int page) const {
    auto it = m_cache.constFind(page);
    return it != m_cache.constEnd() && it->first == m_doc->generation() ? &it->second : nullptr;
}
bool AnnotController::find(Ref r, Spec* out) {
    for (const Spec& s : specs(r.page)) if (s.objNum == r.objNum) { if (out) *out = s; return true; }
    return false;
}

static double segDist(const QPointF& p, const QPointF& a, const QPointF& b) {
    QPointF ab = b - a; double l2 = ab.x() * ab.x() + ab.y() * ab.y();
    double t = l2 > 0 ? std::clamp(QPointF::dotProduct(p - a, ab) / l2, 0.0, 1.0) : 0;
    QPointF q = a + ab * t; return std::hypot(p.x() - q.x(), p.y() - q.y());
}
bool AnnotController::hitSpec(const Spec& s, const QPointF& pt, double tol) {
    switch (s.type) {
    case Type::Highlight: case Type::Underline: case Type::StrikeOut: case Type::Squiggly:
        for (const QPolygonF& q : s.quads) if (q.boundingRect().adjusted(-tol / 2, -tol / 2, tol / 2, tol / 2).contains(pt)) return true;
        return false;
    case Type::Ink:
        for (const auto& st : s.strokes) {
            if (st.size() == 1 && std::hypot(st[0].x() - pt.x(), st[0].y() - pt.y()) < tol + s.width) return true;
            for (int i = 0; i + 1 < st.size(); ++i) if (segDist(pt, st[i], st[i + 1]) < tol + s.width / 2) return true;
        }
        return false;
    case Type::Line: case Type::PolyLine: case Type::Polygon: {
        for (int i = 0; i + 1 < s.points.size(); ++i) if (segDist(pt, s.points[i], s.points[i + 1]) < tol + s.width / 2) return true;
        if (s.type == Type::Polygon && s.points.size() > 2) {
            if (segDist(pt, s.points.last(), s.points.first()) < tol + s.width / 2) return true;
            if (s.fill.isValid() && QPolygonF(s.points).containsPoint(pt, Qt::OddEvenFill)) return true;
        }
        return false;
    }
    case Type::Square: {
        QRectF r = s.rect; double m = tol + s.width / 2;
        if (s.fill.isValid()) return r.adjusted(-m, -m, m, m).contains(pt);
        return r.adjusted(-m, -m, m, m).contains(pt) && !r.adjusted(m, m, -m, -m).contains(pt);
    }
    case Type::Circle: {
        QRectF r = s.rect; if (r.width() <= 0 || r.height() <= 0) return false;
        double a = r.width() / 2, b = r.height() / 2, dx = (pt.x() - r.center().x()) / a, dy = (pt.y() - r.center().y()) / b;
        double rr = std::hypot(dx, dy), m = (tol + s.width / 2) / std::max(1.0, std::min(a, b));
        return s.fill.isValid() ? rr <= 1 + m : std::abs(rr - 1) <= m;
    }
    default:
        return s.rect.adjusted(-tol, -tol, tol, tol).contains(pt);
    }
}

Ref AnnotController::hit(int page, const QPointF& pt, double tol, bool cacheOnly) {
    const QVector<Spec>* l = cacheOnly ? cached(page) : &specs(page);
    if (!l) return {};
    for (int pass = 0; pass < 2; ++pass)
        for (int i = int(l->size()) - 1; i >= 0; --i) {
            const Spec& s = (*l)[i];
            if ((s.type == Type::Link) != (pass == 1)) continue;
            if (hitSpec(s, pt, tol)) return {page, s.objNum};
        }
    return {};
}

QVector<Spec> AnnotController::selectedSpecs() {
    QVector<Spec> out;
    for (const Ref& r : m_sel) { Spec s; if (find(r, &s)) out << s; }
    return out;
}

void AnnotController::setSelection(const QVector<Ref>& r) {
    if (r == m_sel) return;
    m_sel = r;
    if (!m_sel.isEmpty()) if (auto* ts = m_page->data<TextSelection>("text-selection")) ts->clear();
    emit selectionChanged();
    m_view->update();
}
void AnnotController::selectAll(int page) {
    QVector<Ref> r;
    for (const Spec& s : specs(page)) r << refOf(s);
    setSelection(r);
}

QVector<Spec> AnnotController::create(int page, QVector<Spec> in, const QString& label) {
    for (Spec& s : in) { if (s.author.isEmpty()) s.author = author(); }
    QVector<Spec> out = add(*m_doc, page, in, label);
    ++m_serial;
    QVector<Ref> sel; for (const Spec& s : out) sel << refOf(s);
    m_sel.clear();
    setSelection(sel);
    return out;
}

void AnnotController::replace(const QVector<Spec>& in, const QString& label) {
    if (in.isEmpty()) return;
    QVector<Spec> out = update(*m_doc, in, label);
    ++m_serial;
    QVector<Ref> sel; for (const Spec& s : out) sel << refOf(s);
    m_sel = sel;
    emit selectionChanged();
}

void AnnotController::modifySelected(const std::function<void(Spec&)>& fn, const QString& label) {
    QVector<Spec> l = selectedSpecs();
    if (l.isEmpty()) return;
    for (Spec& s : l) { if (!s.locked) fn(s); }
    replace(l, label);
}

void AnnotController::deleteRefs(const QVector<Ref>& refs) {
    if (refs.isEmpty()) return;
    remove(*m_doc, refs, refs.size() == 1 ? tr("Delete annotation") : tr("Delete %1 annotations").arg(refs.size()));
    ++m_serial;
}
void AnnotController::deleteSelected() {
    QVector<Ref> r;
    for (const Spec& s : selectedSpecs()) if (!s.locked) r << refOf(s);
    deleteRefs(r);
}

void AnnotController::copySelected() {
    QVector<Spec> l = selectedSpecs();
    if (l.isEmpty()) return;
    auto* md = new QMimeData;
    md->setData(kClipboardMime, toClipboard(l));
    QStringList txt; for (const Spec& s : l) if (!s.contents.isEmpty()) txt << s.contents;
    if (!txt.isEmpty()) md->setText(txt.join('\n'));
    QApplication::clipboard()->setMimeData(md);
}
void AnnotController::cutSelected() { copySelected(); deleteSelected(); }
bool AnnotController::canPaste() const { const QMimeData* md = QApplication::clipboard()->mimeData(); return md && md->hasFormat(kClipboardMime); }

bool AnnotController::paste() {
    const QMimeData* md = QApplication::clipboard()->mimeData();
    if (!md || !md->hasFormat(kClipboardMime)) return false;
    QVector<Spec> l = fromClipboard(md->data(kClipboardMime));
    if (l.isEmpty()) return false;
    int pg = std::clamp(m_view->currentPage(), 0, m_doc->pageCount() - 1);
    // same page as the first selected annotation when there is one, otherwise the current page
    QVector<Ref> sel = selection();
    if (!sel.isEmpty()) pg = sel.first().page;
    QRectF all; for (const Spec& s : l) all = all.united(s.rect);
    QSizeF ps = m_doc->pageSize(pg);
    double dx = 0, dy = 0;
    if (!sel.isEmpty()) { dx = dy = 14; }                              // pasted over the original: offset a little
    QRectF moved = all.translated(dx, dy);
    if (moved.right() > ps.width() || moved.bottom() > ps.height() || moved.left() < 0 || moved.top() < 0) {
        dx += std::clamp(ps.width() - moved.right(), -1e9, 0.0) + std::max(0.0, -moved.left());
        dy += std::clamp(ps.height() - moved.bottom(), -1e9, 0.0) + std::max(0.0, -moved.top());
    }
    for (Spec& s : l) { s = s.translated(dx, dy); s.name.clear(); s.objNum = 0; s.author = author(); }
    create(pg, l, tr("Paste annotations"));
    return true;
}

void AnnotController::duplicateSelected() {
    const QVector<Spec> l = selectedSpecs();
    if (l.isEmpty()) return;
    QMap<int, QVector<Spec>> byPage;
    for (Spec s : l) {
        const QSizeF ps = m_doc->pageSize(s.page);
        double dx = 14, dy = 14;
        if (s.rect.right() + dx > ps.width()) dx = -14;
        if (s.rect.bottom() + dy > ps.height()) dy = -14;
        s = s.translated(dx, dy); s.name.clear(); s.objNum = 0; s.author = author();
        byPage[s.page] << s;
    }
    QVector<Ref> made;
    for (auto it = byPage.begin(); it != byPage.end(); ++it) for (const Spec& n : create(it.key(), it.value(), tr("Duplicate annotation"))) made << refOf(n);
    if (!made.isEmpty()) setSelection(made);
}

void AnnotController::reorderSelected(ZOrder op) {
    QVector<Ref> sel = m_sel;
    if (sel.isEmpty()) return;
    QSet<int> pages; for (const Ref& r : sel) pages << r.page;
    for (int p : pages) {
        QVector<Ref> on; for (const Ref& r : sel) if (r.page == p) on << r;
        reorder(*m_doc, on, op, tr("Change annotation order"));
    }
    ++m_serial;
}

bool AnnotController::alignSelected(Align op) {
    QVector<Spec> sel;
    int page = -1;
    for (const Spec& s : selectedSpecs()) {                       // movable annotations of the first selected page
        if (s.locked || isMarkup(s.type)) continue;
        if (page < 0) page = s.page;
        if (s.page == page) sel << s;
    }
    const bool distribute = op == Align::DistributeH || op == Align::DistributeV;
    if (sel.size() < (distribute ? 3 : 2)) return false;
    QRectF all;
    for (const Spec& s : sel) all = all.united(s.rect);
    QVector<Spec> out;
    if (!distribute) {
        for (const Spec& s : sel) {
            double dx = 0, dy = 0;
            switch (op) {
            case Align::Left: dx = all.left() - s.rect.left(); break;
            case Align::HCenter: dx = all.center().x() - s.rect.center().x(); break;
            case Align::Right: dx = all.right() - s.rect.right(); break;
            case Align::Top: dy = all.top() - s.rect.top(); break;
            case Align::VCenter: dy = all.center().y() - s.rect.center().y(); break;
            case Align::Bottom: dy = all.bottom() - s.rect.bottom(); break;
            default: break;
            }
            out << s.translated(dx, dy);
        }
        replace(out, tr("Align annotations"));
        return true;
    }
    // equal gaps between neighbours; the first and the last stay where they are
    const bool horiz = op == Align::DistributeH;
    std::sort(sel.begin(), sel.end(), [horiz](const Spec& a, const Spec& b) { return horiz ? a.rect.center().x() < b.rect.center().x() : a.rect.center().y() < b.rect.center().y(); });
    double total = 0;
    for (const Spec& s : sel) total += horiz ? s.rect.width() : s.rect.height();
    const double gap = ((horiz ? all.width() : all.height()) - total) / (sel.size() - 1);
    double pos = horiz ? all.left() : all.top();
    for (const Spec& s : sel) {
        const double cur = horiz ? s.rect.left() : s.rect.top();
        out << (horiz ? s.translated(pos - cur, 0) : s.translated(0, pos - cur));
        pos += (horiz ? s.rect.width() : s.rect.height()) + gap;
    }
    replace(out, tr("Distribute annotations"));
    return true;
}

void AnnotController::rotateSelected() {
    QVector<Spec> l = selectedSpecs(), out;
    for (Spec s : l) {
        if (!s.canRotate()) continue;
        QPointF c = s.rect.center();
        QTransform t; t.translate(c.x(), c.y()); t.rotate(90); t.translate(-c.x(), -c.y());
        out << s.transformed(t);
    }
    replace(out, tr("Rotate annotation"));
}

void AnnotController::nudgeSelected(double dx, double dy) {
    QVector<Spec> out;
    for (const Spec& s : selectedSpecs()) if (!s.locked && !isMarkup(s.type)) out << s.translated(dx, dy);
    replace(out, tr("Move annotation"));
}

void AnnotController::applyMarkup(Type t, const QColor& color, double opacity, const QString& contents, QVector<Spec>* created) {
    auto* ts = m_page->data<TextSelection>("text-selection");
    if (!ts || !ts->hasSelection()) return;
    const QList<SelectedPage> pages = ts->pages();
    ts->clear();
    for (const SelectedPage& sp : pages) {
        if (sp.rects.isEmpty()) continue;
        Spec s; s.type = t; s.quads = quadsFromRects(sp.rects); s.color = color; s.opacity = opacity; s.contents = contents;
        QRectF bb; for (auto& q : s.quads) bb = bb.united(q.boundingRect());
        s.rect = bb;
        QVector<Spec> r = create(sp.page, {s}, t == Type::Highlight ? tr("Highlight text") : t == Type::Underline ? tr("Underline text") : t == Type::StrikeOut ? tr("Strike out text") : tr("Squiggly underline"));
        if (created) *created += r;
    }
}
} // namespace folio::annot
