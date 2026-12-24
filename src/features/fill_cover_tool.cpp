// Cover & type (FR-FRM-06/07/15): click on a flat form to type, add check / cross marks, detected areas as ghosts.
#include "features/fill_ctl.h"
#include "features/annotate_ctrl.h"
#include "ui/perf.h"
#include <QKeyEvent>
#include <QPainter>
#include <QTimer>

namespace folio::fillsign {
using fill::Area;
using fill::AreaKind;

CoverTool::CoverTool(DocumentPage* p) : Overlay(p), m_page(p), m_view(p->view()) {
    connect(p->doc(), &PdfDoc::changed, this, [this] { m_cache.clear(); });
    connect(m_view, &DocView::scrolled, this, [this] { positionEditor(); });
    connect(m_view, &DocView::zoomChanged, this, [this] { positionEditor(); });
    connect(m_view, &DocView::layoutChanged, this, [this] { positionEditor(); });
}
CoverTool::~CoverTool() = default;

void CoverTool::toolActivated() {
    m_sticky = false;
    scheduleAreas(m_view->currentPage());
    m_view->update();
}
// detection runs once per page and document state, right after the event that needed it (never inside a paint or mouse handler)
void CoverTool::scheduleAreas(int page) {
    if (m_pendingAreas.contains(page)) return;
    auto it = m_cache.find(page);
    if (it != m_cache.end() && it->gen == m_page->doc()->generation()) return;
    m_pendingAreas << page;
    QTimer::singleShot(0, this, [this, page] {
        m_pendingAreas.remove(page);
        if (m_view->tool() != this) return;
        ensureAreas(page);
        m_view->update();
    });
}

void CoverTool::ensureAreas(int page) {
    PdfDoc* d = m_page->doc();
    auto it = m_cache.find(page);
    if (it != m_cache.end() && it->gen == d->generation()) return;
    Cache c; c.gen = d->generation();
    try {
        c.lines = d->textLines(page);
        c.areas = fill::detectAreas(page, fill::pagePaths(*d, page), c.lines);
        if (fill::isPictureOnly(*d, page)) c.areas = fill::detectScan(*d, page, c.lines);   // scans: only the recognised labels to go on
    } catch (...) {}
    // areas that already hold a real form field are not offered again
    m_cache.insert(page, c);
}
const QVector<Area>& CoverTool::areas(int page) { ensureAreas(page); return m_cache[page].areas; }

void CoverTool::paintPage(QPainter& p, DocView& v, int page) {
    if (v.tool() != this) return;
    auto it = m_cache.find(page);
    QColor hi = accentColor();
    if (it == m_cache.end() || it->gen != m_page->doc()->generation()) scheduleAreas(page);
    if (it != m_cache.end()) {
        for (const auto& a : it->areas) {
            QColor f = hi; f.setAlpha(a.kind == AreaKind::Checkbox ? 70 : 40);
            p.fillRect(a.rect, f);
            QPen pen(hi, 0); pen.setStyle(Qt::DashLine); p.setPen(pen); p.drawRect(a.rect);
            if (a.kind == AreaKind::Comb && a.cells > 1) {
                double cw = a.rect.width() / a.cells;
                for (int i = 1; i < a.cells; ++i) p.drawLine(QPointF(a.rect.left() + i * cw, a.rect.top()), QPointF(a.rect.left() + i * cw, a.rect.bottom()));
            }
        }
    }
    if (m_hoverPage == page && !m_open && m_mode == Mode::Text) {
        QColor f = hi; f.setAlpha(36);
        p.fillRect(m_hoverBox.rect, f);
        QPen pen(hi, 0); p.setPen(pen); p.drawRect(m_hoverBox.rect);
    } else if (m_hoverPage == page && !m_open) {
        double s = 14;
        QRectF r(m_hover.x() - s / 2, m_hover.y() - s / 2, s, s);
        p.setPen(QPen(hi, 0)); p.drawRect(r);
    }
}

bool CoverTool::mouseMove(DocView&, const PageHit& h, QMouseEvent*) {
    if (m_view->tool() != this) return false;
    perf::LatencyMeter::instance().begin("mouse");
    if (m_open || !h.valid()) { return false; }
    m_hoverPage = h.page;
    m_hover = h.pt;
    // cached geometry only (detection never runs in a mouse handler): until it arrives, a default box
    auto it = m_cache.find(h.page);
    if (it != m_cache.end()) m_hoverBox = fill::boxAt(h.pt, it->areas, it->lines);
    else {
        m_hoverBox = fill::boxAt(h.pt, {}, {});
        QTimer::singleShot(0, this, [this, pg = h.page] { if (m_view->tool() == this) { ensureAreas(pg); m_view->update(); } });
    }
    m_view->update();
    return false;
}

bool CoverTool::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (m_view->tool() != this || !h.valid() || e->button() != Qt::LeftButton) return false;
    perf::LatencyMeter::instance().begin("mouse");
    m_sticky = e->modifiers() & Qt::ShiftModifier;            // Shift+click: keep the tool for several placements in a row
    if (m_open) {
        // click inside the open editor is handled by the editor itself; elsewhere commits (which may release the tool)
        commit();
        if (m_view->tool() != this) return true;
    }
    if (pickPlaced(h.page, h.pt)) return true;                // something placed earlier is under the click: select / edit it, no overlap
    if (m_mode == Mode::Text) { typeAt(h.page, h.pt); return true; }
    PdfDoc* d = m_page->doc();
    ensureAreas(h.page);
    // marks go into a checkbox-like area when one is under the click, else are centred on the click
    QPointF c = h.pt; double size = 14;
    for (const auto& a : m_cache[h.page].areas) if (a.kind == AreaKind::Checkbox && a.rect.adjusted(-2, -2, 2, 2).contains(h.pt)) { c = a.rect.center(); size = std::max(8.0, a.rect.height() * 0.9); }
    sign::Art art = sign::mark(m_mode == Mode::Check ? "check" : "cross", QColor(17, 17, 17), size);
    sign::Place pl; pl.page = h.page; pl.rect = QRectF(c.x() - size / 2, c.y() - size / 2, size, size);
    try { sign::placeStamp(*d, art, pl, m_mode == Mode::Check ? "Check" : "Cross", m_mode == Mode::Check ? "Check mark" : "Cross mark", tr("Add mark")); }
    catch (const std::exception& ex) { m_page->window()->error(tr("The mark could not be added."), ex.what()); return true; }
    placed();
    return true;
}

void CoverTool::placed() {
    if (m_sticky) return;
    if (auto* c = controller(m_page)) c->stopTools();
}

bool CoverTool::pickPlaced(int page, const QPointF& pt) {
    auto* ac = annot::AnnotController::of(m_page);
    if (!ac) return false;
    const annot::Ref r = ac->hit(page, pt, 4.0 / m_view->pageScale());
    annot::Spec s;
    if (!r.objNum || !ac->find(r, &s) || (s.type != annot::Type::Stamp && s.type != annot::Type::FreeText)) return false;
    // back to the pointer with the item selected; free text opens for editing, so a filled area is never typed over
    if (auto* c = controller(m_page)) c->stopTools();
    ac->setSelection({r});
    m_view->forceActiveFocus();
    if (s.type == annot::Type::FreeText && m_mode == Mode::Text) emit ac->editTextRequested(s, false);
    return true;
}

void CoverTool::typeAt(int page, const QPointF& pt) {
    commit();
    ensureAreas(page);
    const auto& c = m_cache[page];
    m_box = fill::boxAt(pt, c.areas, c.lines);
    m_editPage = page;
    m_text.clear();
    m_placeholder.clear(); m_suggestion.clear();
    // auto-fill suggestions from the default profile, computed once now
    if (auto prof = defaultProfile()) {
        QString label;
        if (m_box.areaIndex >= 0 && m_box.areaIndex < c.areas.size()) label = c.areas[m_box.areaIndex].label;
        if (!label.isEmpty()) {
            auto m = profile::match({{"x", label, "text", {}}}, *prof);
            if (!m.isEmpty() && !m[0].profileKey.isEmpty() && !m[0].value.isEmpty()) { m_suggestion = m[0].value; m_placeholder = m_suggestion + QString::fromUtf8("  \u21E5"); }
        }
    }
    m_open = true;
    positionEditor();
    emit editorChanged();
    emit editorOpened();
    m_view->update();
}

void CoverTool::positionEditor() {
    if (!m_open) return;
    m_rect = m_view->toViewport(m_editPage, m_box.rect);
    m_font = std::max(8, int(m_box.fontSize * m_view->zoom()));
    emit editorGeometryChanged();
}

void CoverTool::acceptSuggestion() {
    if (!m_open || m_suggestion.isEmpty()) return;
    m_text = m_suggestion;
    emit editorChanged();
}

void CoverTool::commit() {
    if (!m_open) return;
    const QString text = m_text;
    m_open = false; m_text.clear();
    emit editorChanged();
    if (!text.trimmed().isEmpty()) {
        fill::CoverStyle st; st.fontSize = fill::fitFontSize(text, m_box.rect.width(), m_box.fontSize);
        try { fill::addCoverText(*m_page->doc(), m_editPage, m_box.rect, text, st); }
        catch (const std::exception& ex) { m_page->window()->error(tr("The text could not be added."), ex.what()); }
        m_view->forceActiveFocus();
        placed();
        m_view->update();
        return;
    }
    m_view->forceActiveFocus();
    m_view->update();
}
void CoverTool::cancel() {
    if (!m_open) return;
    m_open = false; m_text.clear();
    emit editorChanged();
    m_view->forceActiveFocus();
}

bool CoverTool::keyPress(DocView&, QKeyEvent* e) {
    if (m_view->tool() != this) return false;
    if (e->key() == Qt::Key_Escape) {
        if (m_open) cancel();
        else if (auto* c = controller(m_page)) c->stopTools();
        return true;
    }
    return false;
}
QCursor CoverTool::cursorAt(DocView& v, const PageHit&) {
    if (v.tool() != this) return {};
    return QCursor(m_mode == Mode::Text ? Qt::IBeamCursor : Qt::CrossCursor);
}

} // namespace folio::fillsign
