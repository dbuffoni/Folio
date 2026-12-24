// Interactive AcroForm layer (FR-FRM-01/02/09): QML editors over the fields, Tab order, tooltips, banner, field list.
#include "features/fill_ctl.h"
#include "ui/perf.h"
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QPainter>
#include <QTimer>

namespace folio::fillsign {
using fill::FieldType;
using fill::FormField;

// ---------------------------------------------------------------- list model
void FieldsModel::setFields(const QVector<FormField>& f) {
    const int old = m_all.size();
    m_all = f;
    rebuild();
    if (old != m_all.size()) emit totalChanged();
}
void FieldsModel::setFilter(const QString& f) { if (f == m_filter) return; m_filter = f; rebuild(); emit filterChanged(); }
void FieldsModel::rebuild() {
    beginResetModel();
    m_rows.clear();
    const QString q = m_filter.trimmed();
    for (const auto& f : m_all) {
        if (f.type == FieldType::Unknown) continue;
        if (q.isEmpty() || f.name.contains(q, Qt::CaseInsensitive) || f.tooltip.contains(q, Qt::CaseInsensitive) ||
            fill::typeName(f.type).contains(q, Qt::CaseInsensitive))
            m_rows << f;
    }
    endResetModel();
}
QVariant FieldsModel::data(const QModelIndex& i, int role) const {
    if (!i.isValid() || i.row() >= m_rows.size()) return {};
    const auto& f = m_rows[i.row()];
    switch (role) {
    case IdRole: return f.id;
    case NameRole: return f.type == FieldType::Radio && !f.exportValue.isEmpty() ? QStringLiteral("%1 (%2)").arg(f.name, f.exportValue) : f.name;
    case TypeRole: return fill::typeName(f.type);
    case PageRole: return f.page + 1;
    case DetailRole: return f.tooltip;
    }
    return {};
}
QHash<int, QByteArray> FieldsModel::roleNames() const {
    return {{IdRole, "fieldId"}, {NameRole, "fieldName"}, {TypeRole, "fieldType"}, {PageRole, "fieldPage"}, {DetailRole, "fieldDetail"}};
}

// ---------------------------------------------------------------- overlay
FormOverlay::FormOverlay(DocumentPage* p) : Overlay(p), m_page(p), m_view(p->view()), m_model(new FieldsModel(this)) {
    m_pages.resize(p->doc()->pageCount());
    connect(p->doc(), &PdfDoc::changed, this, [this](const QList<int>& pages) { scheduleRefresh(pages); });
    for (auto sig : {&DocView::viewChanged, &DocView::scrolled, &DocView::layoutChanged})
        connect(m_view, sig, this, [this] { positionEditor(); });
    connect(m_view, &DocView::zoomChanged, this, [this] { positionEditor(); });
    connect(m_page, &DocumentPage::modeChanged, this, [this] { closeEditor(true); updateBanner(); m_view->update(); });
    QTimer::singleShot(0, this, [this] { scheduleRefresh({}); });
}
FormOverlay::~FormOverlay() = default;

// a Fill & Sign placement tool (type, mark, signature...) owns the pointer; the plain pointer of the mode does not
bool FormOverlay::toolBusy() const {
    Overlay* t = m_view->tool();
    return t && t->toolId() != QLatin1String("annotate");
}
bool FormOverlay::interactive() const {
    // View is read-only for forms: filling happens in Fill & Sign
    return !m_authoring && m_page->mode() == Mode::FillSign;
}
// Form boxes are tinted by the mode, never by a switch: Fill & Sign and Edit document solid, authoring dashed
bool FormOverlay::tinted() const {
    return m_authoring || m_page->mode() == Mode::FillSign || m_page->mode() == Mode::Edit;
}
void FormOverlay::setAuthoring(bool on) {
    closeEditor(true);
    m_authoring = on;
    updateBanner();
    emit authoringChanged();
    m_view->update();
}
void FormOverlay::setBannerVisible(bool v) { m_bannerDismissed = !v; updateBanner(); }

QVector<FormField> FormOverlay::allFields() const { return m_all; }
const QVector<FormField>& FormOverlay::pageFields(int page) const {
    static const QVector<FormField> none;
    return page >= 0 && page < m_pages.size() ? m_pages[page] : none;
}
int FormOverlay::fieldCount() const { return fill::fieldCount(m_all); }

void FormOverlay::scheduleRefresh(const QList<int>& pages) {
    if (pages.isEmpty() || m_pages.size() != m_page->doc()->pageCount()) m_dirtyAll = true;
    else for (int p : pages) if (!m_dirtyPages.contains(p)) m_dirtyPages << p;
    if (!m_stepScheduled) { m_stepScheduled = true; QTimer::singleShot(0, this, [this] { m_stepScheduled = false; rebuildStep(); }); }
}
void FormOverlay::publishFields() {
    m_all.clear();
    for (auto& pf : m_pages) m_all += pf;
    m_model->setFields(m_all);
    updateBanner();
    m_view->update();
    emit fieldsChanged();
}
void FormOverlay::rebuildStep() {
    PdfDoc* d = m_page->doc();
    QElapsedTimer t; t.start();
    if (m_dirtyAll) {
        m_pages.clear();
        m_pages.resize(d->pageCount());
        m_dirtyPages.clear();
        for (int i = 0; i < d->pageCount(); ++i) m_dirtyPages << i;
        m_dirtyAll = false;
        if (!d->info().hasForm) m_dirtyPages.clear();
    }
    while (!m_dirtyPages.isEmpty() && t.elapsed() < 6) {
        int p = m_dirtyPages.takeFirst();
        if (p < m_pages.size()) { try { m_pages[p] = fill::listPageFields(*d, p); } catch (...) { m_pages[p].clear(); } }
    }
    if (!m_dirtyPages.isEmpty() || m_dirtyAll) {
        m_stepScheduled = true;
        QTimer::singleShot(0, this, [this] { m_stepScheduled = false; rebuildStep(); });
        return;
    }
    publishFields();
}
void FormOverlay::refreshNow() {
    m_dirtyAll = false;
    m_stepScheduled = false;
    PdfDoc* d = m_page->doc();
    m_pages.clear();
    m_pages.resize(d->pageCount());
    m_dirtyPages.clear();
    if (d->info().hasForm) for (int p = 0; p < d->pageCount(); ++p) m_pages[p] = fill::listPageFields(*d, p);
    publishFields();
}

void FormOverlay::updateBanner() {
    m_xfa = m_page->doc()->info().hasXfa;
    const bool mode = m_page->mode() == Mode::FillSign;
    int fillable = 0;                         // a signature box alone is not a form worth announcing
    for (const auto& f : m_all) if (f.fillable()) ++fillable;
    m_bannerShown = mode && !m_authoring && !m_bannerDismissed && (m_xfa || fillable > 0);
    m_bannerText = m_xfa ? tr("This dynamic XFA form can't be edited.") : tr("This form has %n field(s).", "", fill::fieldCount(m_all));
    emit bannerChanged();
}

std::optional<FormField> FormOverlay::fieldAt(int page, const QPointF& pt) const {
    const auto& v = pageFields(page);
    for (int i = v.size() - 1; i >= 0; --i)
        if (v[i].rect.adjusted(-1, -1, 1, 1).contains(pt)) return v[i];
    return std::nullopt;
}

void FormOverlay::paintPage(QPainter& p, DocView&, int page) {
    const auto& v = pageFields(page);
    if (v.isEmpty()) return;
    const bool show = tinted();
    const QColor hi = accentColor();
    for (const auto& f : v) {
        if (show && (f.type != FieldType::Button)) {
            QColor fillc = hi; fillc.setAlpha(m_authoring ? 28 : 46);
            if (m_authoring || f.fillable()) {
                p.fillRect(f.rect, fillc);
                // a thin outline besides the fill keeps the box visible when the tint is faint (high contrast, dark pages)
                QPen pen(hi, 0); pen.setStyle(m_authoring ? Qt::DashLine : Qt::SolidLine); p.setPen(pen); p.setBrush(Qt::NoBrush); p.drawRect(f.rect);
            }
        }
        if (f.id == m_focusId && !hasEditor()) {
            QPen pen(hi, 2.0 / m_view->zoom());
            p.setPen(pen); p.setBrush(Qt::NoBrush);
            p.drawRect(f.rect.adjusted(-1, -1, 1, 1));
        }
    }
}

bool FormOverlay::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (!interactive() || !h.valid() || e->button() != Qt::LeftButton) return false;
    if (toolBusy()) return false;
    perf::LatencyMeter::instance().begin("mouse");
    auto f = fieldAt(h.page, h.pt);
    if (!f) { closeEditor(true); closeChoice(); return false; }
    if (!f->fillable()) return f->type == FieldType::Button || f->type == FieldType::Signature ? false : true;
    activate(*f);
    return true;
}
bool FormOverlay::mouseMove(DocView&, const PageHit& h, QMouseEvent* e) {
    if (!interactive() || !h.valid()) return false;
    auto f = fieldAt(h.page, h.pt);
    const qint64 id = f ? f->id : 0;
    if (id != m_hoverId) {
        m_hoverId = id;
        m_hoverTip = f && !f->tooltip.isEmpty() ? f->tooltip : QString();
        m_hoverPos = e->position();
        emit hoverChanged();
    }
    return false;
}
QCursor FormOverlay::cursorAt(DocView&, const PageHit& h) {
    if (!interactive() || !h.valid() || toolBusy()) return {};
    auto f = fieldAt(h.page, h.pt);
    if (!f || !f->fillable()) return {};
    if (f->type == FieldType::Text) return QCursor(Qt::IBeamCursor);
    return QCursor(Qt::PointingHandCursor);
}

QString FormOverlay::suggestionFor(const FormField& f) const {
    // Computed once per editor open from the cached default profile: no DB access while typing.
    auto prof = defaultProfile();
    if (!prof) return {};
    QString label = !f.tooltip.isEmpty() ? f.tooltip : f.name.section('.', -1);
    auto m = profile::match({{"x", label, f.multiline ? "multiline" : "text", {}}}, *prof);
    if (!m.isEmpty() && !m[0].profileKey.isEmpty() && !m[0].value.isEmpty()) return m[0].value;
    return {};
}

int FormOverlay::editorAlign() const {
    return int(m_editing.quadding == 1 ? Qt::AlignHCenter : m_editing.quadding == 2 ? Qt::AlignRight : Qt::AlignLeft);
}

void FormOverlay::activate(const FormField& f0, bool click) {
    closeEditor(true);
    closeChoice();
    auto cur = fill::findField(*m_page->doc(), f0.id);
    FormField f = cur ? *cur : f0;
    m_focusId = f.id;
    m_view->ensureVisible(f.page, f.rect, 60);
    m_view->update();
    if (!f.fillable()) return;
    bool text = false;
    switch (f.type) {
    case FieldType::Checkbox: if (!click) break; commitValue(f, f.checked ? "Off" : "On"); break;
    case FieldType::Radio: if (click && !f.checked) commitValue(f, f.exportValue); break;
    case FieldType::Combo: if (f.editable) text = true; else openChoice(f); break;
    case FieldType::List: openChoice(f); break;
    case FieldType::Text: text = true; break;
    default: break;
    }
    if (!text) return;
    m_editing = f;
    m_editOriginal = f.value;
    m_text = f.value;
    m_suggestion = suggestionFor(f);
    m_kind = f.multiline && f.type == FieldType::Text ? "multi" : "text";
    positionEditor();
    emit editorChanged();
    emit editorOpened();
}

void FormOverlay::positionEditor() {
    if (m_kind.isEmpty() && !m_choiceOpen) return;
    const FormField& f = m_kind.isEmpty() ? m_choice : m_editing;
    QRectF r = m_view->toViewport(f.page, f.rect).adjusted(-1, -1, 1, 1);
    const double z = m_view->zoom();
    m_editFont = m_kind == "multi" ? std::max(8.0, 11 * z) : std::max(8.0, std::min(r.height() * 0.62, 12.0 * z));
    m_editRect = r;
    emit editorGeometryChanged();
}

void FormOverlay::commitValue(const FormField& f, const QString& value) {
    try {
        fill::setValue(*m_page->doc(), f, value);
    } catch (const std::exception& ex) {
        m_page->window()->error(tr("The field could not be changed."), QString::fromUtf8(ex.what()));
    }
    // refresh this page's fields right away so the next click sees the new state
    try { m_pages[f.page] = fill::listPageFields(*m_page->doc(), f.page); m_all.clear(); for (auto& pf : m_pages) m_all += pf; m_model->setFields(m_all); } catch (...) {}
    m_view->update();
}

void FormOverlay::closeEditor(bool commit) {
    if (m_closing || m_kind.isEmpty()) return;
    m_closing = true;
    const QString text = m_text;
    const FormField f = m_editing;
    m_kind.clear();
    emit editorChanged();
    m_closing = false;
    if (commit && text != m_editOriginal) commitValue(f, text);
    m_view->forceActiveFocus();
}

void FormOverlay::tabFromEditor(bool backwards) {
    if (m_kind.isEmpty()) return;
    const qint64 id = m_editing.id;
    closeEditor(true);
    m_focusId = id;
    focusStop(backwards ? -1 : 1);
}

void FormOverlay::acceptSuggestion() {
    if (m_kind.isEmpty() || m_suggestion.isEmpty()) return;
    m_text = m_suggestion;
    emit editorChanged();
}

void FormOverlay::openChoice(const FormField& f) {
    if (f.options.isEmpty()) return;
    m_choice = f;
    m_choiceOpen = true;
    positionEditor();
    emit choiceChanged();
}
QVariantList FormOverlay::choiceOptions() const {
    QVariantList out;
    if (!m_choiceOpen) return out;
    for (const auto& o : m_choice.options)
        out << QVariantMap{{"label", o.label.isEmpty() ? o.value : o.label}, {"value", o.value},
                           {"selected", m_choice.values.contains(o.value) || m_choice.value == o.value}};
    return out;
}
void FormOverlay::chooseOption(int i) {
    if (!m_choiceOpen || i < 0 || i >= m_choice.options.size()) return;
    const FormField f = m_choice;
    const QString v = f.options[i].value;
    if (f.type == FieldType::List && f.multiSelect) {
        QStringList vals = f.values;
        if (vals.contains(v)) vals.removeAll(v); else vals << v;
        closeChoice();
        commitValue(f, vals.join('\t'));
    } else { closeChoice(); commitValue(f, v); }
}
void FormOverlay::closeChoice() {
    if (!m_choiceOpen) return;
    m_choiceOpen = false;
    emit choiceChanged();
    m_view->forceActiveFocus();
}

void FormOverlay::focusField(qint64 id) {
    for (const auto& f : m_all) if (f.id == id) { activate(f, false); return; }
}

void FormOverlay::focusStop(int dir) {
    auto stops = fill::tabOrder(m_all);
    if (stops.isEmpty()) return;
    int cur = -1;
    for (int i = 0; i < stops.size(); ++i) {
        const auto& s = stops[i];
        if (s.id == m_focusId) { cur = i; break; }
        if (s.type == FieldType::Radio) for (const auto& g : m_all) if (g.id == m_focusId && g.name == s.name) cur = i;
        if (cur >= 0) break;
    }
    int n = fill::nextStop(int(stops.size()), cur, dir);
    activate(stops[n], false);
}

bool FormOverlay::keyPress(DocView&, QKeyEvent* e) {
    if (!interactive() || m_all.isEmpty() || toolBusy()) return false;
    perf::LatencyMeter::instance().begin("key");
    if (e->key() == Qt::Key_Escape && m_choiceOpen) { closeChoice(); return true; }
    if (e->key() == Qt::Key_Tab || e->key() == Qt::Key_Backtab) { focusStop(e->key() == Qt::Key_Tab && !(e->modifiers() & Qt::ShiftModifier) ? 1 : -1); return true; }
    if (m_focusId && (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) {
        for (const auto& f : m_all) if (f.id == m_focusId && (f.type == FieldType::Checkbox || f.type == FieldType::Radio)) { activate(f); return true; }
    }
    return false;
}

} // namespace folio::fillsign
