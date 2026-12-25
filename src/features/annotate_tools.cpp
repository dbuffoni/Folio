#include "features/annotate_tools.h"
#include "ui/perf.h"
#include "ui/textselect.h"
#include "ui/actionlist.h"
#include "ui/mainwindow.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <cmath>

namespace folio::annot {

Type markupType(Tool t) {
    switch (t) {
    case Tool::Underline: return Type::Underline;
    case Tool::StrikeOut: return Type::StrikeOut;
    case Tool::Squiggly: return Type::Squiggly;
    default: return Type::Highlight;
    }
}

static constexpr double kHandle = 4;          // handle half-size in px
static constexpr double kTolPx = 4;

AnnotTool::AnnotTool(AnnotController* c) : Overlay(c), m_c(c), m_view(c->view()) {
    // sticky highlighter: apply once the text selection is final (the mouse button went up)
    connect(m_view, &DocView::mouseReleased, this, [this] { if (m_active && isMarkupTool(m_kind)) QTimer::singleShot(0, this, &AnnotTool::applyPendingMarkup); });
    connect(m_c, &AnnotController::selectionChanged, this, [this] { m_view->update(); });
}

void AnnotTool::setActive(bool on) {
    m_active = on;
    m_state = State::Idle;
    if (!on) m_c->clearSelection();
    if (on) m_view->setTool(this);
    else if (m_view->tool() == this) m_view->setTool(nullptr);       // never wipe the tool another mode installed
    m_view->update();
}

Ref AnnotTool::pick(int page, const QPointF& pt, double tol, bool cacheOnly) {
    Ref r = m_c->hit(page, pt, tol, cacheOnly);
    if (!r.objNum || !m_placedOnly) return r;
    Spec s;
    if (m_c->find(r, &s) && (s.type == Type::Stamp || s.type == Type::FreeText)) return r;
    return {};
}

void AnnotTool::setKind(Tool t) {
    if (t != Tool::Select) m_c->clearSelection();
    m_state = State::Idle;
    m_pts.clear();
    m_kind = t;
    emit kindChanged(t);
    if (isMarkupTool(t)) QTimer::singleShot(0, this, &AnnotTool::applyPendingMarkup);
    m_view->update();
}
void AnnotTool::revertToSelect() { setKind(Tool::Select); }

void AnnotTool::applyPendingMarkup() {
    if (!m_active || !isMarkupTool(m_kind)) return;
    auto& st = StyleState::instance();
    Type t = markupType(m_kind);
    m_c->applyMarkup(t, t == Type::Highlight ? st.markupColor : (t == Type::Squiggly ? QColor(22, 128, 60) : QColor(211, 47, 47)), t == Type::Highlight ? st.markupOpacity : 1.0);
}

// ---------------------------------------------------------------- geometry helpers
// handles: 0 TL 1 T 2 TR 3 R 4 BR 5 B 6 BL 7 L
static QPointF handlePos(const QRectF& r, int h) {
    switch (h) {
    case 0: return r.topLeft(); case 1: return {r.center().x(), r.top()}; case 2: return r.topRight(); case 3: return {r.right(), r.center().y()};
    case 4: return r.bottomRight(); case 5: return {r.center().x(), r.bottom()}; case 6: return r.bottomLeft(); default: return {r.left(), r.center().y()};
    }
}
int AnnotTool::handleAt(const QRectF& r, const QPointF& pt, double tol) const {
    for (int h = 0; h < 8; ++h) { QPointF p = handlePos(r, h); if (std::abs(p.x() - pt.x()) <= tol && std::abs(p.y() - pt.y()) <= tol) return h; }
    return -1;
}
QRectF AnnotTool::resized(const QRectF& r, int h, const QPointF& d, bool keep) const {
    double l = r.left(), t = r.top(), rr = r.right(), b = r.bottom();
    if (h == 0 || h == 6 || h == 7) l += d.x();
    if (h == 2 || h == 3 || h == 4) rr += d.x();
    if (h == 0 || h == 1 || h == 2) t += d.y();
    if (h == 4 || h == 5 || h == 6) b += d.y();
    if (keep && r.width() > 0 && r.height() > 0 && (h == 0 || h == 2 || h == 4 || h == 6)) {
        double ar = r.width() / r.height(), w = std::abs(rr - l), hh = std::abs(b - t);
        if (w / ar > hh) hh = w / ar; else w = hh * ar;
        if (h == 0 || h == 6) l = rr - w; else rr = l + w;
        if (h == 0 || h == 2) t = b - hh; else b = t + hh;
    }
    QRectF n(QPointF(l, t), QPointF(rr, b));
    n = n.normalized();
    if (n.width() < 6) n.setWidth(6);
    if (n.height() < 6) n.setHeight(6);
    return n;
}
QPointF AnnotTool::clampToPage(int page, QPointF p) const {
    QSizeF s = m_c->doc()->pageSize(page);
    return {std::clamp(p.x(), 0.0, s.width()), std::clamp(p.y(), 0.0, s.height())};
}
QPointF AnnotTool::constrained(const QPointF& a, const QPointF& b, bool shift) const {
    if (!shift) return b;
    double dx = b.x() - a.x(), dy = b.y() - a.y();
    if (m_kind == Tool::Line || m_kind == Tool::Arrow || m_kind == Tool::PolyLine) {
        double ang = std::round(std::atan2(dy, dx) / (M_PI / 4)) * (M_PI / 4), len = std::hypot(dx, dy);
        return {a.x() + len * std::cos(ang), a.y() + len * std::sin(ang)};
    }
    double m = std::max(std::abs(dx), std::abs(dy));
    return {a.x() + (dx < 0 ? -m : m), a.y() + (dy < 0 ? -m : m)};
}

Spec AnnotTool::baseSpec(Type t) const {
    auto& st = StyleState::instance();
    Spec s; s.type = t; s.opacity = st.opacity; s.width = st.strokeWidth; s.color = st.strokeColor; s.fill = st.fill; s.dash = st.dash;
    return s;
}

// ---------------------------------------------------------------- painting
void AnnotTool::paintPage(QPainter& p, DocView& v, int page) {
    if (!m_active) return;
    const double sc = v.pageScale();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor hl = QGuiApplication::palette().color(QPalette::Highlight);
    // link rectangles
    if (const auto* l = m_c->cached(page)) {
        QPen lp(QColor(0, 102, 204, 160), 0.8 / sc, Qt::DotLine);
        p.setPen(lp); p.setBrush(Qt::NoBrush);
        for (const Spec& s : *l) if (s.type == Type::Link) p.drawRect(s.rect);
    }
    // selection
    const QVector<Ref> sel = m_c->selection();
    int nsel = 0;
    for (const Ref& r : sel) if (r.page == page) ++nsel;
    if (nsel) {
        QPen sp(hl, 1.2 / sc, Qt::DashLine);
        p.setBrush(Qt::NoBrush);
        const QVector<Spec>* l = m_c->cached(page);
        if (l) for (const Spec& s : *l) {
            if (!sel.contains(Ref{page, s.objNum})) continue;
            QRectF r = s.rect;
            bool moving = m_state == State::Moving, resizing = m_state == State::Resizing;
            if (moving && !isMarkup(s.type)) r.translate(m_delta);
            if (resizing && sel.size() == 1) r = resized(s.rect, m_handle, m_delta, m_shift);
            if (moving || resizing) { QColor f = hl; f.setAlpha(40); p.setBrush(f); }
            else p.setBrush(Qt::NoBrush);
            p.setPen(sp);
            p.drawRect(r.adjusted(-1, -1, 1, 1));
            if (nsel == 1 && s.canResize() && !moving && !resizing) {
                p.setPen(QPen(hl, 1.0 / sc)); p.setBrush(QGuiApplication::palette().color(QPalette::Base));
                for (int h = 0; h < 8; ++h) { QPointF c = handlePos(r.adjusted(-1, -1, 1, 1), h); p.drawRect(QRectF(c.x() - kHandle / sc, c.y() - kHandle / sc, 2 * kHandle / sc, 2 * kHandle / sc)); }
            }
        }
    }
    if (m_state == State::Rubber && m_page == page) {
        QColor f = hl; f.setAlpha(40); p.setBrush(f); p.setPen(QPen(hl, 1.0 / sc)); p.drawRect(m_rubber);
    }
    if (m_page == page && (m_state == State::Shape || m_state == State::Stroke || m_state == State::Poly)) {
        auto& st = StyleState::instance();
        QColor c = st.strokeColor; double w = st.strokeWidth;
        if (m_kind == Tool::Pen) { c = st.penColor; w = st.penWidth; }
        if (m_kind == Tool::Marker) { c = st.markerColor; c.setAlphaF(st.markerOpacity); w = st.markerWidth; }
        if (m_kind == Tool::Link) { c = QColor(0, 102, 204); w = 1; }
        QPen pen(c, w, st.dash == Dash::Dashed ? Qt::DashLine : st.dash == Dash::Dotted ? Qt::DotLine : Qt::SolidLine);
        pen.setCapStyle(Qt::RoundCap); pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen); p.setBrush(Qt::NoBrush);
        if (m_state == State::Stroke) { if (m_pts.size() > 1) p.drawPolyline(m_pts.constData(), int(m_pts.size())); }
        else if (m_state == State::Poly) { QVector<QPointF> q = m_pts; q << m_cur; p.drawPolyline(q.constData(), int(q.size())); }
        else {
            QRectF r = QRectF(m_start, m_cur).normalized();
            if (m_kind == Tool::Rect || m_kind == Tool::TextBox || m_kind == Tool::Link) { if (st.fill.isValid() && m_kind == Tool::Rect) p.setBrush(st.fill); p.drawRect(r); }
            else if (m_kind == Tool::Ellipse) { if (st.fill.isValid()) p.setBrush(st.fill); p.drawEllipse(r); }
            else p.drawLine(m_start, m_cur);
        }
    }
    p.restore();
}

// ---------------------------------------------------------------- mouse
bool AnnotTool::mousePress(DocView& v, const PageHit& h, QMouseEvent* e) {
    if (!m_active || e->button() != Qt::LeftButton || !h.valid()) return false;
    perf::LatencyMeter::instance().begin("annot");
    m_page = h.page; m_shift = e->modifiers() & Qt::ShiftModifier;
    m_startVp = e->position(); m_delta = {}; m_start = m_cur = h.pt;
    const double tol = kTolPx / v.pageScale();
    switch (m_kind) {
    case Tool::Select: {
        const QVector<Ref> sel = m_c->selection();
        if (sel.size() == 1 && sel.first().page == h.page) {
            Spec s;
            if (m_c->find(sel.first(), &s) && s.canResize()) {
                int hd = handleAt(s.rect.adjusted(-1, -1, 1, 1), h.pt, kHandle / v.pageScale() + 1);
                if (hd >= 0) { m_handle = hd; m_orig = {s}; m_state = State::Resizing; return true; }
            }
        }
        Ref r = pick(h.page, h.pt, tol);
        if (r.objNum) {
            QVector<Ref> ns = sel;
            if (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) { if (ns.contains(r)) ns.removeAll(r); else ns << r; }
            else if (!ns.contains(r)) ns = {r};
            m_c->setSelection(ns);
            m_orig = m_c->selectedSpecs();
            bool movable = false;
            for (const Spec& s : m_orig) if (!isMarkup(s.type) && !s.locked) movable = true;
            m_state = movable && !ns.isEmpty() && ns.contains(r) ? State::Moving : State::Idle;
            m_view->forceActiveFocus();
            return true;
        }
        if (e->modifiers() & Qt::ControlModifier) { m_state = State::Rubber; m_rubber = QRectF(h.pt, h.pt); return true; }
        m_c->clearSelection();
        return false;                                                      // empty space: text selection takes over
    }
    case Tool::Highlight: case Tool::Underline: case Tool::StrikeOut: case Tool::Squiggly:
        return false;
    case Tool::Note: {
        Spec s = baseSpec(Type::Text);
        s.color = StyleState::instance().markupColor; s.icon = StyleState::instance().noteIcon;
        s.rect = QRectF(h.pt, QSizeF(20, 20));
        QSizeF ps = m_c->doc()->pageSize(h.page);
        s.rect.moveRight(std::min(s.rect.right(), ps.width())); s.rect.moveBottom(std::min(s.rect.bottom(), ps.height()));
        s.opacity = 1;
        auto r = m_c->create(h.page, {s}, tr("Add note"));
        revertToSelect();
        if (!r.isEmpty()) emit m_c->noteEditRequested(refOf(r.first()));
        return true;
    }
    case Tool::Pen: case Tool::Marker:
        m_state = State::Stroke; m_pts = {h.pt}; return true;
    case Tool::Eraser:
        m_state = State::Erase; eraseAt(h.page, h.pt, tol); return true;
    case Tool::PolyLine:
        if (m_state != State::Poly) { m_state = State::Poly; m_pts.clear(); }
        m_pts << constrained(m_pts.isEmpty() ? h.pt : m_pts.last(), h.pt, m_shift);
        m_cur = m_pts.last();
        return true;
    default:
        m_state = State::Shape; return true;
    }
}

bool AnnotTool::mouseMove(DocView& v, const PageHit& h, QMouseEvent* e) {
    if (!m_active) return false;
    if (m_state == State::Idle) {
        // PolyLine rubber band is Poly state; nothing else needs hover handling
        return false;
    }
    perf::LatencyMeter::instance().begin("annot");
    m_shift = e->modifiers() & Qt::ShiftModifier;
    const double sc = v.pageScale();
    QPointF d = (e->position() - m_startVp) / sc;
    switch (m_state) {
    case State::Moving: case State::Resizing: m_delta = d; return true;
    case State::Erase: if (h.valid()) eraseAt(h.page, h.pt, kTolPx / sc); return true;
    case State::Rubber: if (h.page == m_page) m_rubber = QRectF(m_start, h.pt).normalized(); return true;
    case State::Shape: {
        QPointF p = h.page == m_page ? h.pt : clampToPage(m_page, m_start + d);
        if (h.page == m_page) p = clampToPage(m_page, p);
        m_cur = constrained(m_start, p, m_shift && (m_kind == Tool::Rect || m_kind == Tool::Ellipse || m_kind == Tool::Line || m_kind == Tool::Arrow));
        return true;
    }
    case State::Stroke: {
        QPointF p = h.page == m_page ? clampToPage(m_page, h.pt) : clampToPage(m_page, m_start + d);
        if (m_pts.isEmpty() || std::hypot(p.x() - m_pts.last().x(), p.y() - m_pts.last().y()) >= 0.4) m_pts << p;
        return true;
    }
    case State::Poly: {
        QPointF p = h.page == m_page ? h.pt : m_cur;
        m_cur = constrained(m_pts.isEmpty() ? p : m_pts.last(), clampToPage(m_page, p), m_shift);
        return true;
    }
    default: return false;
    }
}

bool AnnotTool::mouseRelease(DocView& v, const PageHit& h, QMouseEvent* e) {
    if (!m_active) return false;
    const State st = m_state;
    const double sc = v.pageScale();
    const QPointF d = (e->position() - m_startVp) / sc;
    switch (st) {
    case State::Moving:
        m_state = State::Idle;
        if (std::hypot(d.x(), d.y()) * sc >= 3) {
            QVector<Spec> out;
            for (const Spec& s : m_orig) if (!isMarkup(s.type) && !s.locked) out << s.translated(d.x(), d.y());
            m_delta = {};
            // one edit per page group (the selection may span pages)
            QVector<Ref> newSel;
            QSet<int> pages; for (const Spec& s : out) pages << s.page;
            m_c->replace(out, tr("Move annotation"));
            m_orig.clear();
        }
        m_delta = {};
        return true;
    case State::Resizing: {
        m_state = State::Idle;
        if (!m_orig.isEmpty() && std::hypot(d.x(), d.y()) * sc >= 2) {
            const Spec& s = m_orig.first();
            QRectF nr = resized(s.rect.adjusted(-1, -1, 1, 1), m_handle, d, m_shift).adjusted(1, 1, -1, -1);
            double sx = nr.width() / s.rect.width(), sy = nr.height() / s.rect.height();
            QTransform t(sx, 0, 0, sy, nr.x() - s.rect.x() * sx, nr.y() - s.rect.y() * sy);
            m_c->replace({s.transformed(t)}, tr("Resize annotation"));
        }
        m_delta = {}; m_orig.clear();
        return true;
    }
    case State::Rubber: {
        m_state = State::Idle;
        QVector<Ref> sel = (e->modifiers() & Qt::ShiftModifier) ? m_c->selection() : QVector<Ref>();
        for (const Spec& s : m_c->specs(m_page)) if (m_rubber.intersects(s.rect) && !sel.contains(refOf(s))) sel << refOf(s);
        m_c->setSelection(sel);
        return true;
    }
    case State::Shape: {
        m_shift = e->modifiers() & Qt::ShiftModifier;
        if (h.valid() && h.page == m_page && (m_kind == Tool::Rect || m_kind == Tool::Ellipse || m_kind == Tool::Line || m_kind == Tool::Arrow))
            m_cur = constrained(m_start, clampToPage(m_page, h.pt), m_shift);
        finishShape(m_shift); return true;
    }
    case State::Stroke: finishStroke(); return true;
    case State::Erase: m_state = State::Idle; return true;
    case State::Poly: return true;                     // vertices are added on press
    default: return false;
    }
}

bool AnnotTool::mouseDoubleClick(DocView& v, const PageHit& h, QMouseEvent* e) {
    Q_UNUSED(e)
    if (!m_active || !h.valid()) return false;
    if (m_state == State::Poly) { finishPoly(); return true; }
    if (m_kind == Tool::Select) {
        Ref r = pick(h.page, h.pt, kTolPx / v.pageScale());
        Spec s;
        if (r.objNum && m_c->find(r, &s)) {
            if (s.type == Type::FreeText) { emit m_c->editTextRequested(s, false); return true; }
            if (s.type == Type::Text || isMarkup(s.type) || s.type == Type::Square || s.type == Type::Circle || s.type == Type::Line) { emit m_c->noteEditRequested(r); return true; }
        }
    }
    return false;
}

void AnnotTool::eraseAt(int page, const QPointF& pt, double tol) {
    const Ref r = m_c->hit(page, pt, tol);
    Spec s;
    if (r.objNum && m_c->find(r, &s) && s.type == Type::Ink && !s.locked) m_c->deleteRefs({r});
}

void AnnotTool::finishShape(bool shift) {
    Q_UNUSED(shift)
    m_state = State::Idle;
    QRectF r = QRectF(m_start, m_cur).normalized();
    const double dist = std::hypot(m_cur.x() - m_start.x(), m_cur.y() - m_start.y());
    auto& st = StyleState::instance();
    QSizeF ps = m_c->doc()->pageSize(m_page);
    switch (m_kind) {
    case Tool::Rect: case Tool::Ellipse: {
        if (dist < 3) { r = QRectF(m_start, QSizeF(100, 60)); if (r.right() > ps.width()) r.moveRight(ps.width()); if (r.bottom() > ps.height()) r.moveBottom(ps.height()); }
        Spec s = baseSpec(m_kind == Tool::Rect ? Type::Square : Type::Circle); s.rect = r;
        m_c->create(m_page, {s}, m_kind == Tool::Rect ? tr("Add rectangle") : tr("Add ellipse"));
        revertToSelect(); break;
    }
    case Tool::Line: case Tool::Arrow: {
        if (dist < 3) break;
        Spec s = baseSpec(Type::Line); s.fill = QColor(); s.points = {m_start, m_cur};
        s.rect = QRectF(m_start, m_cur).normalized();
        if (m_kind == Tool::Arrow) { s.lineEnd = 5; }
        m_c->create(m_page, {s}, m_kind == Tool::Arrow ? tr("Add arrow") : tr("Add line"));
        revertToSelect(); break;
    }
    case Tool::TextBox: {
        if (dist < 6) { r = QRectF(m_start, QSizeF(220, st.fontSize * 2.6)); if (r.right() > ps.width()) r.moveRight(ps.width()); if (r.bottom() > ps.height()) r.moveBottom(ps.height()); }
        if (r.height() < st.fontSize * 1.8) r.setHeight(st.fontSize * 1.8);
        Spec s; s.type = Type::FreeText; s.page = m_page; s.rect = r; s.color = st.textColor; s.fill = st.textFill; s.font = st.font; s.fontSize = st.fontSize;
        s.bold = st.bold; s.italic = st.italic; s.align = st.align; s.border = st.border; s.width = 1; s.opacity = 1;
        revertToSelect();
        emit m_c->editTextRequested(s, true);
        break;
    }
    case Tool::Link:
        revertToSelect();
        if (dist >= 4) showLinkDialog(m_page, r);
        break;
    default: break;
    }
}

void AnnotTool::finishPoly() {
    m_state = State::Idle;
    if (m_pts.size() >= 2) {
        Spec s = baseSpec(Type::PolyLine); s.fill = QColor(); s.points = m_pts;
        s.rect = QPolygonF(m_pts).boundingRect();
        m_c->create(m_page, {s}, tr("Add polyline"));
        revertToSelect();
    }
    m_pts.clear();
}

void AnnotTool::finishStroke() {
    m_state = State::Idle;
    auto& st = StyleState::instance();
    QVector<QPointF> pts = m_pts;
    m_pts.clear();
    if (pts.size() == 1) pts << pts.first() + QPointF(0.2, 0.2);
    if (pts.size() < 2) return;
    Spec s; s.type = Type::Ink; s.strokes = {smoothStroke(pts)};
    s.color = m_kind == Tool::Marker ? st.markerColor : st.penColor;
    s.width = m_kind == Tool::Marker ? st.markerWidth : st.penWidth;
    s.opacity = m_kind == Tool::Marker ? st.markerOpacity : 1.0;
    s.rect = QPolygonF(s.strokes[0]).boundingRect();
    m_c->create(m_page, {s}, m_kind == Tool::Marker ? tr("Highlighter stroke") : tr("Pen stroke"));
    m_c->clearSelection();
}

void AnnotTool::showLinkDialog(int page, const QRectF& r) {
    MainWindow* w = m_c->page()->window();
    const QVariantMap res = w->execDialog(QStringLiteral("annotate/AnnotLinkDialog"),
        {{"pageCount", m_c->doc()->pageCount()}, {"targetPage", std::min(m_c->doc()->pageCount(), page + 1)}});
    if (!res.value("accepted").toBool()) return;
    Spec s; s.type = Type::Link; s.rect = r;
    if (res.value("kind").toString() == QLatin1String("page")) s.destPage = std::max(1, res.value("page").toInt()) - 1;
    else {
        s.uri = res.value("uri").toString().trimmed();
        if (s.uri.isEmpty()) return;
        if (!s.uri.contains(':')) s.uri.prepend("https://");
    }
    m_c->create(page, {s}, tr("Add link"));
}

// ---------------------------------------------------------------- keys, menu, cursor
bool AnnotTool::keyPress(DocView&, QKeyEvent* e) {
    if (!m_active) return false;
    perf::LatencyMeter::instance().begin("annot");
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    if (e->key() == Qt::Key_Escape) {
        if (m_state != State::Idle) { m_state = State::Idle; m_pts.clear(); m_delta = {}; return true; }
        if (m_kind != Tool::Select) { revertToSelect(); return true; }
        if (!m_c->selection().isEmpty()) { m_c->clearSelection(); return true; }
        return false;
    }
    if (m_state == State::Poly && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) { finishPoly(); return true; }
    if (m_kind != Tool::Select || m_c->selection().isEmpty()) return false;
    switch (e->key()) {
    case Qt::Key_Delete: case Qt::Key_Backspace: m_c->deleteSelected(); return true;
    case Qt::Key_Left: m_c->nudgeSelected(shift ? -10 : -1, 0); return true;
    case Qt::Key_Right: m_c->nudgeSelected(shift ? 10 : 1, 0); return true;
    case Qt::Key_Up: m_c->nudgeSelected(0, shift ? -10 : -1); return true;
    case Qt::Key_Down: m_c->nudgeSelected(0, shift ? 10 : 1); return true;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_F2: {
        auto l = m_c->selectedSpecs();
        if (l.size() == 1) { if (l[0].type == Type::FreeText) emit m_c->editTextRequested(l[0], false); else emit m_c->noteEditRequested(refOf(l[0])); return true; }
        return false;
    }
    default: return false;
    }
}

bool AnnotTool::contextMenu(DocView& v, const PageHit& h, const QPointF& viewportPos) {
    if (!m_active || m_kind != Tool::Select || !h.valid()) return false;
    Ref r = pick(h.page, h.pt, kTolPx / v.pageScale());
    if (!r.objNum) return false;
    if (!m_c->isSelected(r)) m_c->setSelection({r});
    auto* m = new ActionList;
    auto add = [&](const QString& text, const QString& icon, std::function<void()> fn) { auto* a = m->addAction(text, icon, std::move(fn)); return a; };
    add(tr("Cut"), "scissors", [this] { m_c->cutSelected(); });
    add(tr("Copy"), "copy", [this] { m_c->copySelected(); });
    add(tr("Paste"), "copy-plus", [this] { m_c->paste(); })->setEnabled(m_c->canPaste());
    add(tr("Delete"), "trash-2", [this] { m_c->deleteSelected(); });
    if (m_c->selectedSpecs().size() == 1) {
        const Spec s = m_c->selectedSpecs().first();
        if (s.type == Type::FreeText) add(tr("Edit text"), "type", [this, s] { emit m_c->editTextRequested(s, false); });
        else if (s.type != Type::Link) add(tr("Edit comment"), "message-square", [this, r] { emit m_c->noteEditRequested(r); });
    }
    m->addSeparator();
    add(tr("Bring to front"), "bring-to-front", [this] { m_c->reorderSelected(ZOrder::ToFront); });
    add(tr("Bring forward"), "chevrons-up", [this] { m_c->reorderSelected(ZOrder::Forward); });
    add(tr("Send backward"), "chevrons-down", [this] { m_c->reorderSelected(ZOrder::Backward); });
    add(tr("Send to back"), "send-to-back", [this] { m_c->reorderSelected(ZOrder::ToBack); });
    if (m_c->selectedSpecs().size() > 1) {
        ActionList* al = m->addMenu(tr("Align"), "align-left");
        const std::pair<QString, Align> ops[] = {{tr("Left"), Align::Left}, {tr("Centre horizontally"), Align::HCenter}, {tr("Right"), Align::Right}, {tr("Top"), Align::Top},
                                                  {tr("Centre vertically"), Align::VCenter}, {tr("Bottom"), Align::Bottom}, {tr("Distribute horizontally"), Align::DistributeH}, {tr("Distribute vertically"), Align::DistributeV}};
        for (const auto& o : ops) al->addAction(o.first, QString(), [this, op = o.second] { m_c->alignSelected(op); });
    }
    bool canRot = false; for (const Spec& s : m_c->selectedSpecs()) canRot = canRot || s.canRotate();
    add(tr("Rotate 90°"), "rotate-cw", [this] { m_c->rotateSelected(); })->setEnabled(canRot);
    v.showContextMenu(m, viewportPos);
    return true;
}

QCursor AnnotTool::cursorAt(DocView& v, const PageHit& h) {
    if (!m_active) return {};
    switch (m_kind) {
    case Tool::Select: {
        if (!h.valid()) return {};
        const QVector<Ref> sel = m_c->selection();
        const double sc = v.pageScale();
        if (sel.size() == 1 && sel.first().page == h.page) {
            if (const auto* l = m_c->cached(h.page)) for (const Spec& s : *l) if (s.objNum == sel.first().objNum && s.canResize()) {
                int hd = handleAt(s.rect.adjusted(-1, -1, 1, 1), h.pt, kHandle / sc + 1);
                if (hd == 0 || hd == 4) return QCursor(Qt::SizeFDiagCursor);
                if (hd == 2 || hd == 6) return QCursor(Qt::SizeBDiagCursor);
                if (hd == 1 || hd == 5) return QCursor(Qt::SizeVerCursor);
                if (hd == 3 || hd == 7) return QCursor(Qt::SizeHorCursor);
            }
        }
        Ref r = pick(h.page, h.pt, kTolPx / sc, true);
        if (r.objNum) return QCursor(Qt::PointingHandCursor);
        return {};
    }
    case Tool::Highlight: case Tool::Underline: case Tool::StrikeOut: case Tool::Squiggly: return QCursor(Qt::IBeamCursor);
    default: return QCursor(Qt::CrossCursor);
    }
}
} // namespace folio::annot
