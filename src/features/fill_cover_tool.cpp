// Cover & type (FR-FRM-06/07/15): click on a flat form to type, add check / cross marks, detected areas as ghosts.
#include "features/fill_ctl.h"
#include "ui/perf.h"
#include <QApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QTimer>

namespace folio::fillsign {
using fill::Area;
using fill::AreaKind;

CoverTool::CoverTool(DocumentPage* p) : Overlay(p), m_page(p), m_view(p->view()) {
    connect(p->doc(), &PdfDoc::changed, this, [this] { m_cache.clear(); });
}
CoverTool::~CoverTool() = default;

void CoverTool::setShowAreas(bool on) {
    m_showAreas = on;
    if (on) ensureAreas(m_view->currentPage());
    m_view->viewport()->update();
}

void CoverTool::ensureAreas(int page) {
    PdfDoc* d = m_page->doc();
    auto it = m_cache.find(page);
    if (it != m_cache.end() && it->gen == d->generation()) return;
    Cache c; c.gen = d->generation();
    try {
        c.lines = d->textLines(page);
        c.areas = fill::detectAreas(page, fill::pagePaths(*d, page), c.lines);
    } catch (...) {}
    // areas that already hold a real form field are not offered again
    m_cache.insert(page, c);
}
const QVector<Area>& CoverTool::areas(int page) { ensureAreas(page); return m_cache[page].areas; }

void CoverTool::paintPage(QPainter& p, DocView& v, int page) {
    if (v.tool() != this) return;
    auto it = m_cache.find(page);
    QColor hi = QApplication::palette().color(QPalette::Highlight);
    if (m_showAreas && it != m_cache.end()) {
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
    if (m_hoverPage == page && !m_edit && m_mode == Mode::Text) {
        QColor f = hi; f.setAlpha(36);
        p.fillRect(m_hoverBox.rect, f);
        QPen pen(hi, 0); p.setPen(pen); p.drawRect(m_hoverBox.rect);
    } else if (m_hoverPage == page && !m_edit) {
        double s = 14;
        QRectF r(m_hover.x() - s / 2, m_hover.y() - s / 2, s, s);
        p.setPen(QPen(hi, 0)); p.drawRect(r);
    }
}

bool CoverTool::mouseMove(DocView&, const PageHit& h, QMouseEvent*) {
    if (m_view->tool() != this) return false;
    perf::LatencyMeter::instance().begin("mouse");
    if (m_edit || !h.valid()) { return false; }
    m_hoverPage = h.page;
    m_hover = h.pt;
    // cached geometry only (detection never runs in a mouse handler): until it arrives, a default box
    auto it = m_cache.find(h.page);
    if (it != m_cache.end()) m_hoverBox = fill::boxAt(h.pt, it->areas, it->lines);
    else {
        m_hoverBox = fill::boxAt(h.pt, {}, {});
        QTimer::singleShot(0, this, [this, pg = h.page] { if (m_view->tool() == this) { ensureAreas(pg); m_view->viewport()->update(); } });
    }
    m_view->viewport()->update();
    return false;
}

bool CoverTool::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (m_view->tool() != this || !h.valid() || e->button() != Qt::LeftButton) return false;
    perf::LatencyMeter::instance().begin("mouse");
    if (m_edit) {
        // click inside the open editor is handled by the editor itself; elsewhere commits
        commit();
    }
    if (m_mode == Mode::Text) { typeAt(h.page, h.pt); return true; }
    PdfDoc* d = m_page->doc();
    ensureAreas(h.page);
    // marks go into a checkbox-like area when one is under the click, else are centred on the click
    QPointF c = h.pt; double size = 14;
    for (const auto& a : m_cache[h.page].areas) if (a.kind == AreaKind::Checkbox && a.rect.adjusted(-2, -2, 2, 2).contains(h.pt)) { c = a.rect.center(); size = std::max(8.0, a.rect.height() * 0.9); }
    sign::Art art = sign::mark(m_mode == Mode::Check ? "check" : "cross", QColor(17, 17, 17), size);
    sign::Place pl; pl.page = h.page; pl.rect = QRectF(c.x() - size / 2, c.y() - size / 2, size, size);
    try { sign::placeStamp(*d, art, pl, m_mode == Mode::Check ? "Check" : "Cross", m_mode == Mode::Check ? "Check mark" : "Cross mark", tr("Add mark")); }
    catch (const std::exception& ex) { m_page->window()->error(tr("The mark could not be added."), ex.what()); }
    return true;
}

void CoverTool::typeAt(int page, const QPointF& pt) {
    commit();
    ensureAreas(page);
    const auto& c = m_cache[page];
    m_box = fill::boxAt(pt, c.areas, c.lines);
    m_editPage = page;
    m_edit = new QLineEdit(m_view->viewport());
    m_edit->setObjectName("fill-cover-edit");
    m_edit->installEventFilter(this);
    QRectF r = m_view->toViewport(page, m_box.rect);
    QFont f = m_edit->font();
    f.setPixelSize(std::max(8, int(m_box.fontSize * m_view->zoom())));
    m_edit->setFont(f);
    m_edit->setGeometry(r.toRect());
    // auto-fill suggestions from the default profile, computed once now
    if (auto prof = defaultProfile()) {
        QString label;
        if (m_box.areaIndex >= 0 && m_box.areaIndex < c.areas.size()) label = c.areas[m_box.areaIndex].label;
        if (!label.isEmpty()) {
            auto m = profile::match({{"x", label, "text", {}}}, *prof);
            if (!m.isEmpty() && !m[0].profileKey.isEmpty() && !m[0].value.isEmpty()) m_edit->setPlaceholderText(m[0].value + QString::fromUtf8("  \u21E5"));
            m_edit->setProperty("suggestion", m[0].profileKey.isEmpty() ? QString() : m[0].value);
        }
    }
    m_edit->show();
    m_edit->setFocus();
    m_view->viewport()->update();
}

void CoverTool::commit() {
    if (!m_edit) return;
    QString text = m_edit->text();
    QLineEdit* e = m_edit; m_edit = nullptr;
    e->removeEventFilter(this);
    e->hide(); e->deleteLater();
    if (!text.trimmed().isEmpty()) {
        fill::CoverStyle st; st.fontSize = fill::fitFontSize(text, m_box.rect.width(), m_box.fontSize);
        // text standing on a printed line sits on it: bottom-align inside the area
        try { fill::addCoverText(*m_page->doc(), m_editPage, m_box.rect, text, st); }
        catch (const std::exception& ex) { m_page->window()->error(tr("The text could not be added."), ex.what()); }
    }
    m_view->setFocus();
    m_view->viewport()->update();
}
void CoverTool::cancel() {
    if (!m_edit) return;
    QLineEdit* e = m_edit; m_edit = nullptr;
    e->removeEventFilter(this);
    e->hide(); e->deleteLater();
    m_view->setFocus();
}

bool CoverTool::keyPress(DocView&, QKeyEvent* e) {
    if (m_view->tool() != this) return false;
    if (e->key() == Qt::Key_Escape) { if (m_edit) cancel(); else m_page->window()->action("fill.cover.stop") ? m_page->window()->action("fill.cover.stop")->trigger() : void(); return true; }
    return false;
}
bool CoverTool::eventFilter(QObject* o, QEvent* ev) {
    if (o != m_edit.data() || !o) return false;
    if (ev->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(ev);
        perf::LatencyMeter::instance().begin("key");
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) { commit(); return true; }
        if (k->key() == Qt::Key_Escape) { cancel(); return true; }
        if (k->key() == Qt::Key_Tab) {
            QString s = m_edit->property("suggestion").toString();
            if (!s.isEmpty() && m_edit->text().isEmpty()) { m_edit->setText(s); return true; }
        }
    } else if (ev->type() == QEvent::FocusOut) {
        QTimer::singleShot(0, this, [this] { if (m_edit && !m_edit->hasFocus()) commit(); });
    }
    return false;
}
QCursor CoverTool::cursorAt(DocView& v, const PageHit&) {
    if (v.tool() != this) return {};
    return QCursor(m_mode == Mode::Text ? Qt::IBeamCursor : Qt::CrossCursor);
}

} // namespace folio::fillsign
