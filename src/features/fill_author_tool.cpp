// Field authoring (FR-FRM-08/11/15/16/17/20): draw, select, move, resize, delete, properties for the inspector, detected proposals.
#include "features/fill_ctl.h"
#include "features/annotate_ctrl.h"
#include "core/smartfill.h"
#include "features/sign_cert.h"
#include "features/fill_pipeline.h"
#include "ui/settings.h"
#include "ui/perf.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QEventLoop>
#include <QKeyEvent>
#include <QThread>
#include <atomic>
#include <memory>
#include <QPainter>
#include <QRegularExpression>
#include <QTimer>

namespace folio::fillsign {
using fill::FieldType;
using fill::FormField;
using fill::Tool;

namespace {
QString nearestLabel(PdfDoc& d, int page, const QRectF& r) {
    QString best; double bestScore = 1e9;
    for (const auto& l : d.textLines(page)) {
        QString t = l.text().trimmed();
        t.remove(QRegularExpression("[:_\\s]+$"));
        if (t.isEmpty()) continue;
        double lm = l.box.center().y(), rm = r.center().y();
        double score = 1e9;
        if (std::abs(lm - rm) <= std::max(8.0, r.height() * 0.6) && l.box.right() <= r.left() + 4) score = r.left() - l.box.right();
        else if (l.box.bottom() <= r.top() + 2 && r.top() - l.box.bottom() < 16 && l.box.left() < r.right() && l.box.right() > r.left() - 4) score = 40 + r.top() - l.box.bottom();
        if (score < 220 && score < bestScore) { bestScore = score; best = t; }
    }
    return best;
}
} // namespace

AuthorTool::AuthorTool(DocumentPage* p, AreaCache* cache) : Overlay(p), m_page(p), m_view(p->view()), m_areas(cache) {
    connect(m_areas, &AreaCache::warmed, this, [this] { if (m_view->tool() == this && m_op == Op::Snap) m_view->update(); });
    connect(m_page->doc(), &PdfDoc::changed, this, [this] { QTimer::singleShot(0, this, [this] { refreshPanel(); }); });
}
AuthorTool::~AuthorTool() = default;

QString AuthorTool::rename(const QString& name) {
    if (!m_sel) return {};
    QString err;
    if (!applyName(name, &err)) { setError(err); return err; }
    setError({});
    return {};
}

bool AuthorTool::applyName(const QString& name, QString* err) {
    bool ok = fill::renameField(*m_page->doc(), m_sel, name, err);
    if (ok) if (auto* c = controller(m_page)) c->form->refreshNow();
    return ok;
}

void AuthorTool::patch(const QString& key, const QVariant& v) {
    if (!m_sel) return;
    fill::FieldPatch p;
    if (key == "tooltip") p.tooltip = v.toString();
    else if (key == "required") p.required = v.toBool();
    else if (key == "readOnly") p.readOnly = v.toBool();
    else if (key == "multiline") p.multiline = v.toBool();
    else if (key == "maxLen") p.maxLen = v.toInt();
    else if (key == "kind") p.asDropdown = (v.toInt() == 0);
    else if (key == "caption") p.caption = v.toString();
    else if (key == "choices") {
        QVector<fill::Option> opts;
        for (auto l : v.toString().split('\n', Qt::SkipEmptyParts)) { l = l.trimmed(); if (!l.isEmpty()) opts.push_back({l, l}); }
        p.options = opts;
    } else return;
    try { fill::updateField(*m_page->doc(), m_sel, p); setError({}); }
    catch (const std::exception& e) { setError(QString::fromUtf8(e.what())); }
    if (auto* c = controller(m_page)) c->form->refreshNow();
}

void AuthorTool::select(qint64 id) {
    m_sel = id;
    m_selPage = -1;
    if (id) if (auto f = fill::findField(*m_page->doc(), id)) m_selPage = f->page;
    setError({});
    refreshPanel();
    m_view->update();
}

void AuthorTool::refreshPanel() {
    std::optional<FormField> f = m_sel ? fill::findField(*m_page->doc(), m_sel) : std::nullopt;
    QVariantMap m;
    if (!f) m_sel = 0;
    else {
        const bool text = f->type == FieldType::Text, choice = f->type == FieldType::Combo || f->type == FieldType::List;
        QStringList l; for (auto& o : f->options) l << (o.label.isEmpty() ? o.value : o.label);
        m = {{"title", tr("Field: %1").arg(fill::typeName(f->type))}, {"name", f->name}, {"tooltip", f->tooltip},
             {"required", f->required}, {"readOnly", f->readOnly}, {"multiline", f->multiline}, {"maxLen", f->maxLen},
             {"isText", text}, {"isChoice", choice}, {"isButton", f->type == FieldType::Button},
             {"kind", f->type == FieldType::Combo ? 0 : 1}, {"choices", l.join('\n')}, {"caption", QString()},
             {"deleteText", f->type == FieldType::Radio ? tr("Delete option") : tr("Delete field")}};
    }
    m_selMap = m;
    emit selectionChanged();
}

void AuthorTool::deleteSelected() {
    if (!m_sel) return;
    qint64 id = m_sel;
    m_sel = 0;
    try { fill::deleteWidget(*m_page->doc(), id); } catch (const std::exception& e) { m_page->window()->error(tr("The field could not be deleted."), e.what()); }
    if (auto* c = controller(m_page)) c->form->refreshNow();
    refreshPanel();
}

qint64 AuthorTool::createAt(int page, const QRectF& rect, Tool t) {
    PdfDoc* d = m_page->doc();
    fill::FieldSpec s; s.tool = t; s.page = page; s.rect = rect;
    QSet<QString> taken = fill::takenNames(*d);
    QString lab = nearestLabel(*d, page, rect);
    if (t == Tool::Radio) {
        // a new radio next to a selected radio joins its group
        auto cur = m_sel ? fill::findField(*d, m_sel) : std::nullopt;
        s.name = (cur && cur->type == FieldType::Radio) ? cur->name : fill::autoName(t, "", taken);
    } else s.name = fill::autoName(t, lab, taken);
    if (t == Tool::Dropdown || t == Tool::Listbox) s.options = {{"Option 1", "Option 1"}, {"Option 2", "Option 2"}};
    if (t == Tool::Button) s.caption = tr("Button");
    qint64 id = 0;
    try { id = fill::createField(*d, s); }
    catch (const std::exception& e) { m_page->window()->error(tr("The field could not be created."), e.what()); return 0; }
    if (auto* c = controller(m_page)) c->form->refreshNow();
    select(id);
    return id;
}

int AuthorTool::pageCount() const { return m_page->doc()->pageCount(); }

void AuthorTool::detect() {
    PdfDoc* d = m_page->doc();
    QList<int> pages{m_view->currentPage()};
    if (m_allPages) { pages.clear(); for (int i = 0; i < d->pageCount(); ++i) pages << i; }
    m_props.clear();
    auto* c = controller(m_page);
    ProgressTask* task = nullptr;
    if (pages.size() > 1) { task = m_page->window()->beginProgress(tr("Detect fields"), tr("Page 1 of %1").arg(pages.size()), true); task->setValue(0); }
    for (int k = 0; k < pages.size(); ++k) {
        const int page = pages[k];
        if (task) {
            QCoreApplication::processEvents();                       // keeps the window alive and lets Cancel through
            if (task->cancelled()) break;
            task->setText(tr("Page %1 of %2").arg(k + 1).arg(pages.size())); task->setValue(double(k) / pages.size());
        }
        QVector<fill::Area> found;
        try { found = fill::detectPage(*d, page); } catch (...) {}
        for (const auto& a : found) {
            bool covered = false;
            if (c) for (const auto& f : c->form->pageFields(page)) if (f.rect.intersects(a.rect)) { covered = true; break; }
            if (!covered) m_props << a;
        }
    }
    if (task) m_page->window()->endProgress(task);
    m_propChecked.clear();
    for (const auto& a : m_props) m_propChecked << !a.label.isEmpty();     // unlabeled proposals are less certain
    m_detected = true;
    bool picture = false;
    for (int page : pages) if (fill::isPictureOnly(*d, page)) { picture = true; break; }
    const auto why = fill::aiReasonForAreas(picture, m_props);            // scan, little found, or only pieces: the AI is worth offering
    m_suggestAi = why != fill::AiReason::None;
    m_aiReason = fillsign::aiReasonText(AiStep::DetectFields, why);
    if (c) { if (m_suggestAi) c->ai->fail(AiStep::DetectFields, m_aiReason, m_view->currentPage()); else c->ai->clear(AiStep::DetectFields); }
    emit proposalsChanged();
    m_view->update();
    // The local proposals are on screen first. A poor result is only OFFERED (notice + button, never opened by itself, cards 333/336/342).
}
bool AuthorTool::aiReady() const { return smartfill::loadConfig().configured(); }

void AuthorTool::findWithAi() {
    if (m_busy) return;
    MainWindow& w = *m_page->window();
    PdfDoc* d = m_page->doc();
    QList<int> pages{m_view->currentPage()};
    if (m_allPages) { pages.clear(); for (int i = 0; i < d->pageCount(); ++i) pages << i; }
    AiPlan plan; plan.steps = {AiStep::DetectFields}; plan.pages = int(pages.size()); plan.image = true; plan.reason = m_suggestAi ? m_aiReason : QString();
    smartfill::AiConfig cfg;
    if (!aiAuthorize(w, plan, &cfg)) return;           // the one permission dialog and the host approval: nothing is sent before them
    auto* c = controller(m_page);
    m_busy = true; emit busyChanged();
    const AiLocateResult r = aiLocate(w, *d, pages, cfg, [c](int page, const QRectF& rect) {
        if (c) for (const auto& ef : c->form->pageFields(page)) if (ef.rect.intersects(rect)) return true;
        return false;
    });
    m_busy = false; emit busyChanged();
    if (r.cancelled) return;
    if (!r.error.isEmpty()) {
        setError(r.error);
        w.error(r.done > 0 ? tr("The AI answered for %n page(s) and then stopped.", "", r.done) : tr("The AI could not find the fields."), r.error);
        if (r.done == 0) return;
    } else setError({});
    if (r.areas.isEmpty() && m_detected) { m_suggestAi = false; emit proposalsChanged(); return; }   // nothing new from the model: the local proposals stay
    m_props = r.areas;
    m_propChecked.clear();
    for (int i = 0; i < m_props.size(); ++i) m_propChecked << true;
    m_detected = true; m_suggestAi = false;
    if (c) c->ai->clear(AiStep::DetectFields);
    emit proposalsChanged();
    m_view->update();
}
QVariantList AuthorTool::proposalList() const {
    QVariantList out;
    for (int i = 0; i < m_props.size(); ++i) {
        const auto& a = m_props[i];
        QString kind = a.kind == fill::AreaKind::Checkbox ? tr("Check box") : a.kind == fill::AreaKind::Comb ? tr("Comb (%1 cells)").arg(a.cells) : tr("Text");
        out << QVariantMap{{"label", a.label.isEmpty() ? tr("(no label)") : a.label}, {"kind", kind}, {"checked", bool(m_propChecked.value(i))}, {"page", a.page + 1}};
    }
    return out;
}
void AuthorTool::setProposalChecked(int i, bool on) { if (i >= 0 && i < m_propChecked.size()) { m_propChecked[i] = on; emit proposalsChanged(); } }
void AuthorTool::setProposalLabel(int i, const QString& text) {
    if (i < 0 || i >= m_props.size()) return;
    m_props[i].label = text.simplified();
}
AuthorTool::Sized AuthorTool::sizedProposal(int i) const { return sizedFor(m_props[i], m_props); }
AuthorTool::Sized AuthorTool::sizedFor(const fill::Area& a, const QVector<fill::Area>& siblings) const {
    Sized z{a.rect, a.fontSize};
    if (fieldSize() == 0) return z;
    if ((a.kind == fill::AreaKind::Text || a.kind == fill::AreaKind::Comb) && a.lineY > 0) {   // type size up, the box rises over the free space above its line
        const double target = fieldSize() == 1 ? 10.0 : 12.0;
        const double h = std::clamp(target * 1.4, a.rect.height(), std::max(a.rect.height(), a.room));
        z.rect = QRectF(a.rect.left(), a.rect.bottom() - h, a.rect.width(), h);
        z.fontSize = std::max(a.fontSize, std::min(target, std::floor(h * 0.95 * 2) / 2));
    } else if (a.kind == fill::AreaKind::Checkbox) {                                           // a check box grows around its centre, never onto a neighbour
        const double side = std::max(a.rect.width(), fieldSize() == 1 ? 11.0 : 14.0);
        QRectF r(0, 0, side, side); r.moveCenter(a.rect.center());
        bool free = true;
        for (const auto& o : siblings) if (o.id != a.id && o.page == a.page && o.rect.intersects(r)) { free = false; break; }
        if (free) if (auto* c = controller(m_page)) for (const auto& f : c->form->pageFields(a.page)) if (f.rect.intersects(r)) { free = false; break; }
        if (free) z.rect = r;
    }
    return z;
}
QString AuthorTool::sizeDescription() const {
    switch (fieldSize()) {
    case 0: return tr("Compact: the size found on the page.");
    case 1: return tr("Normal: 10 pt text, check boxes about 11 pt.");
    default: return tr("Large: 12 pt text, check boxes about 14 pt.");
    }
}
int AuthorTool::fieldSize() const { return std::clamp(settings::store().value("fill/fieldSize", 1).toInt(), 0, 2); }
void AuthorTool::setFieldSize(int s) {
    s = std::clamp(s, 0, 2);
    if (s == fieldSize()) return;
    settings::store().setValue("fill/fieldSize", s);
    emit fieldSizeChanged();
    emit proposalsChanged();                                                // the dotted boxes on the page follow the choice at once
    m_view->update();
}
void AuthorTool::createChecked() {
    QList<int> idx;
    for (int i = 0; i < m_propChecked.size(); ++i) if (m_propChecked[i]) idx << i;
    createProposals(idx);
}
void AuthorTool::clearProposals() { m_props.clear(); m_propChecked.clear(); m_detected = false; emit proposalsChanged(); }

void AuthorTool::createProposals(const QList<int>& idx) {
    PdfDoc* d = m_page->doc();
    QSet<QString> taken = fill::takenNames(*d);
    QVector<fill::FieldSpec> specs;
    for (int i : idx) {
        if (i < 0 || i >= m_props.size()) continue;
        const Sized z = sizedProposal(i);
        specs << fieldSpec(m_props[i], z.rect, z.fontSize, taken);          // the one area -> field conversion (card 342)
    }
    if (specs.isEmpty()) return;
    try { fill::createFields(*d, specs, tr("Create %n field(s)", "", int(specs.size()))); }
    catch (const std::exception& e) { m_page->window()->error(tr("The fields could not be created."), e.what()); return; }
    clearProposals();
    if (auto* c = controller(m_page)) c->form->refreshNow();
    m_view->update();
}

// ---------------------------------------------------------------- Cover and type (339)
// Cached geometry only: the detector never runs inside a mouse handler (same rule as the Fill & Sign tool).
void AuthorTool::warmSnap(int page) { m_areas->warm(page); }

AuthorTool::SnapResult AuthorTool::snapAt(int page, const QPointF& pt) {
    SnapResult r;
    PdfDoc* d = m_page->doc();
    auto* c = controller(m_page);
    QVector<fill::Area> text; QVector<TextLine> lines;
    if (const AreaCache::Entry* it = m_areas->cached(page)) {            // cached geometry only: the detector never runs in a mouse handler
        lines = it->lines;
        for (const auto& a : it->areas) if (a.kind == fill::AreaKind::Text || a.kind == fill::AreaKind::Comb) text << a;
    }
    const fill::BoxChoice b = fill::boxAt(pt, text, lines);
    r.rect = b.rect; r.fontSize = b.fontSize; r.snapped = b.areaIndex >= 0;
    if (r.snapped && b.areaIndex < text.size()) r.label = text[b.areaIndex].label;
    else r.label = nearestLabel(*d, page, b.rect);
    // taken: a form field under the click, or one that covers at least half of the box
    if (c) {
        if (auto f = c->form->fieldAt(page, pt)) { r.taken = true; r.existing = f->id; return r; }
        const double area = std::max(1.0, b.rect.width() * b.rect.height());
        for (const auto& f : c->form->pageFields(page)) {
            const QRectF i = f.rect.intersected(b.rect);
            if (!i.isEmpty() && i.width() * i.height() >= 0.5 * area) { r.taken = true; r.existing = f.id; return r; }
        }
    }
    try {
        for (const auto& ct : fill::coverTexts(*d, page)) {
            const QRectF i = ct.rect.intersected(b.rect);
            if (ct.rect.contains(pt) || (!i.isEmpty() && i.width() * i.height() >= 0.5 * b.rect.width() * b.rect.height())) { r.taken = true; return r; }
        }
    } catch (...) {}
    return r;
}

bool AuthorTool::snapClick(int page, const QPointF& pt, bool keepTool) {
    PdfDoc* d = m_page->doc();
    auto* ctl = controller(m_page);
    // One tool, two entry points (card 340): Edit form (the field is selected, handles) and Fill & Sign (the field is typed in at once)
    const bool fillMode = m_page->mode() == Mode::FillSign;
    auto release = [&] {
        m_snapBox = {}; m_snapTaken = true;
        if (fillMode) { if (ctl) ctl->stopTools(); }
        else { m_op = Op::Select; emit toolChanged(); if (auto* a = m_page->window()->action("author.select")) a->setChecked(true); }
        m_view->update();
    };
    // a stamp or placed text under the click is selected, never covered
    if (auto* ac = annot::AnnotController::of(m_page)) {
        const annot::Ref r = ac->hit(page, pt, 4.0 / m_view->pageScale());
        annot::Spec sp;
        if (r.objNum && ac->find(r, &sp) && (sp.type == annot::Type::Stamp || sp.type == annot::Type::FreeText)) {
            release();
            ac->setSelection({r});
            return true;
        }
    }
    const SnapResult r = snapAt(page, pt);
    if (r.taken) {                                            // a taken spot is never filled twice: the existing item is selected or opened
        release();
        if (r.existing) { if (fillMode && ctl) ctl->form->focusField(r.existing); else select(r.existing); }
        return true;
    }
    fill::Area a; a.page = page; a.rect = r.rect; a.label = r.label; a.kind = fill::AreaKind::Text; a.fontSize = r.fontSize;
    QSet<QString> taken = fill::takenNames(*d);
    const fill::FieldSpec s = fieldSpec(a, r.rect, r.fontSize, taken);    // the same area -> field conversion as Detect and Auto-fill
    qint64 id = 0;
    try { const auto ids = fill::createFields(*d, {s}, tr("Add text field")); if (!ids.isEmpty()) id = ids.first(); }
    catch (const std::exception& e) { m_page->window()->error(tr("The field could not be created."), e.what()); return true; }
    if (ctl) ctl->form->refreshNow();
    if (fillMode) {
        m_snapBox = {}; m_snapTaken = true;
        if (!keepTool && ctl) ctl->stopTools();               // the tool is released after one placement; Shift+click keeps it
        if (ctl) ctl->form->focusField(id);                   // the caret is already in the new field: no extra click, no change of mode
        m_view->update();
        return true;
    }
    select(id);
    m_snapBox = {}; m_snapTaken = true;
    if (!keepTool) { m_op = Op::Select; emit toolChanged(); if (auto* a2 = m_page->window()->action("author.select")) a2->setChecked(true); }
    m_view->update();
    return true;
}

// ---------------------------------------------------------------- mouse
namespace {
QRectF handleRect(const QRectF& r, int i) {
    const double s = 8;
    QPointF c[8] = {r.topLeft(), {r.center().x(), r.top()}, r.topRight(), {r.right(), r.center().y()}, r.bottomRight(), {r.center().x(), r.bottom()}, r.bottomLeft(), {r.left(), r.center().y()}};
    return QRectF(c[i].x() - s / 2, c[i].y() - s / 2, s, s);
}
}
int AuthorTool::handleAt(const QRectF& r, const QPointF& vp) const {
    for (int i = 0; i < 8; ++i) if (handleRect(r, i).adjusted(-2, -2, 2, 2).contains(vp)) return i;
    return -1;
}

void AuthorTool::paintPage(QPainter& p, DocView& v, int page) {
    if (v.tool() != this) return;
    QColor hi = accentColor();
    double z = v.zoom();
    for (int i = 0; i < m_props.size(); ++i) {
        const auto& a = m_props[i];
        if (a.page != page) continue;
        const QRectF r = sizedProposal(i).rect;
        QColor f = hi; f.setAlpha(m_propChecked.value(i) ? 36 : 14); p.fillRect(r, f);
        QPen pen(hi, 0); pen.setStyle(Qt::DotLine); p.setPen(pen); p.drawRect(r);
    }
    if (m_op == Op::Snap) {
        if (!m_areas->cached(page)) warmSnap(page);
        if (m_snapPage == page && !m_snapTaken && !m_snapBox.rect.isEmpty()) {
            QColor f = hi; f.setAlpha(36); p.fillRect(m_snapBox.rect, f);
            p.setPen(QPen(hi, 0)); p.setBrush(Qt::NoBrush); p.drawRect(m_snapBox.rect);
        }
    }
    if (m_drag && m_dragPage == page) {
        QPen pen(hi, 0); p.setPen(pen); p.setBrush(Qt::NoBrush);
        if (m_op == Op::Draw) { p.drawRect(QRectF(m_start, m_cur).normalized()); }
    }
    if (m_sel && m_selPage == page) {
        QRectF r = m_drag ? m_liveRect : QRectF();
        if (!m_drag) if (auto f = fill::findField(*m_page->doc(), m_sel)) r = f->rect;
        p.setPen(QPen(hi, 2.0 / z)); p.setBrush(Qt::NoBrush); p.drawRect(r);
        p.setBrush(QColor(Qt::white)); p.setPen(QPen(hi, 1.0 / z));
        for (int i = 0; i < 8; ++i) {
            QPointF c = handleRect(QRectF(r.topLeft() * z, r.size() * z), i).center() / z;
            p.drawRect(QRectF(c.x() - 3.5 / z, c.y() - 3.5 / z, 7 / z, 7 / z));
        }
    }
}

bool AuthorTool::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (m_view->tool() != this || !h.valid() || e->button() != Qt::LeftButton) return false;
    perf::LatencyMeter::instance().begin("mouse");
    auto* c = controller(m_page);
    // proposals are clickable ghosts
    for (int i = 0; i < m_props.size(); ++i)
        if (m_props[i].page == h.page && sizedProposal(i).rect.contains(h.pt)) { createProposals({i}); return true; }
    if (m_op == Op::Snap) return snapClick(h.page, h.pt, e->modifiers() & Qt::ShiftModifier);     // Shift+click keeps the tool
    if (m_op == Op::Draw) {
        m_drag = true; m_dragPage = h.page; m_start = m_cur = h.pt;
        return true;
    }
    // select mode: handle of the selection first
    if (m_sel && m_selPage == h.page) {
        if (auto f = fill::findField(*m_page->doc(), m_sel)) {
            QRectF vr = m_view->toViewport(h.page, f->rect);
            int hd = handleAt(vr, e->position());
            if (hd >= 0) { m_drag = true; m_resize = true; m_handle = hd; m_dragPage = h.page; m_start = h.pt; m_startRect = m_liveRect = f->rect; return true; }
        }
    }
    auto f = c ? c->form->fieldAt(h.page, h.pt) : std::nullopt;
    if (f) {
        select(f->id);
        m_drag = true; m_resize = false; m_dragPage = h.page; m_start = h.pt; m_startRect = m_liveRect = f->rect;
        return true;
    }
    select(0);
    return true;
}
bool AuthorTool::mouseMove(DocView&, const PageHit& h, QMouseEvent*) {
    if (m_view->tool() == this && m_op == Op::Snap && !m_drag) {
        perf::LatencyMeter::instance().begin("mouse");
        if (!h.valid()) { if (!m_snapBox.rect.isNull()) { m_snapBox = {}; m_snapTaken = true; m_view->update(); } return false; }
        m_snapPage = h.page;
        warmSnap(h.page);
        const SnapResult r = snapAt(h.page, h.pt);
        m_snapBox.rect = r.rect; m_snapBox.fontSize = r.fontSize; m_snapTaken = r.taken;
        m_view->update();
        return false;
    }
    if (m_view->tool() != this || !m_drag) return false;
    perf::LatencyMeter::instance().begin("mouse");
    QSizeF ps = m_page->doc()->pageSize(m_dragPage);
    QPointF pt = h.page == m_dragPage ? h.pt : m_cur;
    pt.setX(std::clamp(pt.x(), 0.0, ps.width())); pt.setY(std::clamp(pt.y(), 0.0, ps.height()));
    m_cur = pt;
    if (m_op == Op::Select) {
        QPointF d = pt - m_start;
        QRectF r = m_startRect;
        if (!m_resize) r.translate(d);
        else {
            // handle indices: 0 TL 1 T 2 TR 3 R 4 BR 5 B 6 BL 7 L
            if (m_handle == 0 || m_handle == 6 || m_handle == 7) r.setLeft(r.left() + d.x());
            if (m_handle == 2 || m_handle == 3 || m_handle == 4) r.setRight(r.right() + d.x());
            if (m_handle == 0 || m_handle == 1 || m_handle == 2) r.setTop(r.top() + d.y());
            if (m_handle == 4 || m_handle == 5 || m_handle == 6) r.setBottom(r.bottom() + d.y());
            r = r.normalized();
            if (r.width() < 6) r.setWidth(6);
            if (r.height() < 6) r.setHeight(6);
        }
        r.moveLeft(std::clamp(r.left(), 0.0, ps.width() - r.width()));
        r.moveTop(std::clamp(r.top(), 0.0, ps.height() - r.height()));
        m_liveRect = r;
    }
    return true;
}
bool AuthorTool::mouseRelease(DocView&, const PageHit& h, QMouseEvent*) {
    if (m_view->tool() != this || !m_drag) return false;
    m_drag = false;
    int page = m_dragPage;
    if (m_op == Op::Draw) {
        QPointF end = h.valid() && h.page == page ? h.pt : m_cur;
        QSizeF ps = m_page->doc()->pageSize(page);
        QRectF r = fill::rectFor(m_tool, m_start, end, ps);
        createAt(page, r, m_tool);
        m_op = Op::Select; emit toolChanged();     // one field per tool pick, like the web version
        if (auto* a = m_page->window()->action("author.select")) a->setChecked(true);
    } else if (m_sel && m_liveRect != m_startRect) {
        try { fill::moveWidget(*m_page->doc(), m_sel, m_liveRect); } catch (const std::exception& e) { m_page->window()->error(tr("The field could not be moved."), e.what()); }
        if (auto* c = controller(m_page)) c->form->refreshNow();
        refreshPanel();
    }
    m_resize = false;
    m_view->update();
    return true;
}
bool AuthorTool::keyPress(DocView&, QKeyEvent* e) {
    if (m_view->tool() != this) return false;
    perf::LatencyMeter::instance().begin("key");
    if (e->key() == Qt::Key_Escape && m_page->mode() == Mode::FillSign) { if (auto* c = controller(m_page)) c->stopTools(); return true; }
    if (e->key() == Qt::Key_Escape) { if (m_sel) select(0); else if (m_op != Op::Select) { m_op = Op::Select; emit toolChanged(); if (auto* a = m_page->window()->action("author.select")) a->setChecked(true); } return true; }
    if (!m_sel) return false;
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) { deleteSelected(); return true; }
    int dx = 0, dy = 0;
    switch (e->key()) { case Qt::Key_Left: dx = -1; break; case Qt::Key_Right: dx = 1; break; case Qt::Key_Up: dy = -1; break; case Qt::Key_Down: dy = 1; break; default: return false; }
    auto f = fill::findField(*m_page->doc(), m_sel);
    if (!f) return true;
    double step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    QSizeF ps = m_page->doc()->pageSize(f->page);
    QRectF r = f->rect.translated(dx * step, dy * step);
    r.moveLeft(std::clamp(r.left(), 0.0, ps.width() - r.width()));
    r.moveTop(std::clamp(r.top(), 0.0, ps.height() - r.height()));
    if (r != f->rect) { fill::moveWidget(*m_page->doc(), m_sel, r); if (auto* c = controller(m_page)) c->form->refreshNow(); }
    return true;
}
QCursor AuthorTool::cursorAt(DocView& v, const PageHit& h) {
    if (v.tool() != this) return {};
    if (m_op == Op::Draw || m_op == Op::Snap) return QCursor(Qt::CrossCursor);
    if (auto* c = controller(m_page)) if (h.valid() && c->form->fieldAt(h.page, h.pt)) return QCursor(Qt::SizeAllCursor);
    return {};
}

} // namespace folio::fillsign
