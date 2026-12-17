// Interactive AcroForm layer (FR-FRM-01/02/09): native editors over the fields, Tab order, tooltips, banner.
#include "features/fill_ctl.h"
#include "ui/perf.h"
#include <QApplication>
#include <QCheckBox>
#include <QCompleter>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QStringListModel>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>

namespace folio::fillsign {
using fill::FieldType;
using fill::FormField;

FormOverlay::FormOverlay(DocumentPage* p) : Overlay(p), m_page(p), m_view(p->view()) {
    m_pages.resize(p->doc()->pageCount());
    connect(p->doc(), &PdfDoc::changed, this, [this](const QList<int>& pages) { scheduleRefresh(pages); });
    connect(m_view, &DocView::viewChanged, this, [this] { positionEditor(); });
    connect(m_page, &DocumentPage::modeChanged, this, [this] { closeEditor(true); updateBanner(); m_view->viewport()->update(); });
    m_view->installEventFilter(this);
    m_view->viewport()->installEventFilter(this);
    // banner
    m_banner = new QFrame(m_view->viewport());
    m_banner->setFrameShape(QFrame::StyledPanel);
    m_banner->setAutoFillBackground(true);
    m_banner->setObjectName("fill-banner");
    auto* lay = new QHBoxLayout(m_banner);
    lay->setContentsMargins(8, 2, 4, 2);
    m_bannerText = new QLabel;
    m_bannerText->setObjectName("fill-banner-text");
    m_bannerHi = new QCheckBox(tr("Highlight fields"));
    m_bannerHi->setChecked(true);
    m_bannerHi->setToolTip(tr("Tint the form fields so they are easy to find"));
    auto* close = new QToolButton;
    close->setAutoRaise(true);
    close->setText(QString::fromUtf8("\u00D7"));
    close->setToolTip(tr("Dismiss")); close->setAccessibleName(tr("Dismiss"));
    lay->addWidget(m_bannerText, 1);
    lay->addWidget(m_bannerHi);
    lay->addWidget(close);
    connect(m_bannerHi, &QCheckBox::toggled, this, [this](bool on) { setHighlight(on); });
    connect(close, &QToolButton::clicked, this, [this] { m_bannerDismissed = true; updateBanner(); });
    m_banner->hide();
    QTimer::singleShot(0, this, [this] { scheduleRefresh({}); });
}
FormOverlay::~FormOverlay() = default;

bool FormOverlay::interactive() const {
    return !m_authoring && (m_page->mode() == Mode::View || m_page->mode() == Mode::FillSign);
}
void FormOverlay::setHighlight(bool on) {
    if (m_highlight == on) return;
    m_highlight = on;
    if (m_bannerHi && m_bannerHi->isChecked() != on) m_bannerHi->setChecked(on);
    m_view->viewport()->update();
}
void FormOverlay::setAuthoring(bool on) {
    closeEditor(true);
    m_authoring = on;
    updateBanner();
    m_view->viewport()->update();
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
    m_all.clear();
    for (auto& pf : m_pages) m_all += pf;
    updateBanner();
    m_view->viewport()->update();
    emit fieldsChanged();
}
void FormOverlay::refreshNow() {
    m_dirtyAll = true;
    m_stepScheduled = false;
    PdfDoc* d = m_page->doc();
    m_pages.clear();
    m_pages.resize(d->pageCount());
    m_all.clear();
    m_dirtyPages.clear();
    m_dirtyAll = false;
    if (d->info().hasForm) for (int p = 0; p < d->pageCount(); ++p) { m_pages[p] = fill::listPageFields(*d, p); m_all += m_pages[p]; }
    updateBanner();
    m_view->viewport()->update();
    emit fieldsChanged();
}

void FormOverlay::updateBanner() {
    bool xfa = m_page->doc()->info().hasXfa;
    bool mode = m_page->mode() == Mode::View || m_page->mode() == Mode::FillSign;
    bool show = mode && !m_authoring && !m_bannerDismissed && (xfa || !m_all.isEmpty());
    if (xfa) { m_bannerText->setText(tr("This dynamic XFA form can't be edited.")); m_bannerHi->hide(); }
    else { m_bannerText->setText(tr("This form has %n field(s).", "", fill::fieldCount(m_all))); m_bannerHi->show(); }
    m_banner->setVisible(show);
    if (show) {
        m_banner->setGeometry(0, 0, m_view->viewport()->width(), m_banner->sizeHint().height());
        m_banner->raise();
    }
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
    const bool show = m_highlight || m_authoring;
    QColor hi = QApplication::palette().color(QPalette::Highlight);
    for (const auto& f : v) {
        if (show && (f.type != FieldType::Button)) {
            QColor fillc = hi; fillc.setAlpha(m_authoring ? 28 : 46);
            if (m_authoring || f.fillable()) p.fillRect(f.rect, fillc);
            if (m_authoring) { QPen pen(hi, 0); pen.setStyle(Qt::DashLine); p.setPen(pen); p.drawRect(f.rect); }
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
    if (m_view->tool()) return false;
    perf::LatencyMeter::instance().begin("mouse");
    auto f = fieldAt(h.page, h.pt);
    if (!f) { closeEditor(true); return false; }
    if (!f->fillable()) return f->type == FieldType::Button || f->type == FieldType::Signature ? false : true;
    activate(*f);
    return true;
}
bool FormOverlay::mouseMove(DocView&, const PageHit& h, QMouseEvent* e) {
    if (!interactive() || !h.valid()) return false;
    auto f = fieldAt(h.page, h.pt);
    int id = f ? int(f->id) : 0;
    if (id != m_hoverId) {
        m_hoverId = id;
        if (f && !f->tooltip.isEmpty()) QToolTip::showText(e->globalPosition().toPoint(), f->tooltip, m_view->viewport());
        else QToolTip::hideText();
    }
    return false;
}
QCursor FormOverlay::cursorAt(DocView&, const PageHit& h) {
    if (!interactive() || !h.valid() || m_view->tool()) return {};
    auto f = fieldAt(h.page, h.pt);
    if (!f || !f->fillable()) return {};
    if (f->type == FieldType::Text) return QCursor(Qt::IBeamCursor);
    return QCursor(Qt::PointingHandCursor);
}

QStringList FormOverlay::suggestionsFor(const FormField& f) const {
    // Computed once per editor open from the cached default profile: no DB access while typing.
    auto prof = defaultProfile();
    if (!prof) return {};
    QString label = !f.tooltip.isEmpty() ? f.tooltip : f.name.section('.', -1);
    auto m = profile::match({{"x", label, f.multiline ? "multiline" : "text", {}}}, *prof);
    QStringList out;
    if (!m.isEmpty() && !m[0].profileKey.isEmpty() && !m[0].value.isEmpty()) out << m[0].value;
    return out;
}

void FormOverlay::activate(const FormField& f0, bool click) {
    closeEditor(true);
    auto cur = fill::findField(*m_page->doc(), f0.id);
    FormField f = cur ? *cur : f0;
    m_focusId = f.id;
    m_view->ensureVisible(f.page, f.rect, 60);
    m_view->viewport()->update();
    if (!f.fillable()) return;
    switch (f.type) {
    case FieldType::Checkbox: if (!click) break; commitValue(f, f.checked ? "Off" : "On"); break;
    case FieldType::Radio: if (click && !f.checked) commitValue(f, f.exportValue); break;
    case FieldType::Combo:
        if (f.editable) goto editText;
        openChoice(f); break;
    case FieldType::List: openChoice(f); break;
    case FieldType::Text: {
    editText:
        m_editing = f;
        m_editOriginal = f.value;
        QWidget* vp = m_view->viewport();
        if (f.multiline && f.type == FieldType::Text) {
            m_multi = new QPlainTextEdit(vp);
            m_multi->setPlainText(f.value);
            m_multi->installEventFilter(this);
            m_multi->setTabChangesFocus(false);
            m_multi->show();
            m_multi->setFocus();
            m_multi->selectAll();
        } else {
            m_line = new QLineEdit(vp);
            m_line->setText(f.value);
            if (f.maxLen > 0) m_line->setMaxLength(f.maxLen);
            if (f.password) m_line->setEchoMode(QLineEdit::Password);
            m_line->setToolTip(f.tooltip);
            auto sug = suggestionsFor(f);
            if (!sug.isEmpty()) {
                auto* c = new QCompleter(sug, m_line);
                c->setCaseSensitivity(Qt::CaseInsensitive);
                c->setCompletionMode(QCompleter::PopupCompletion);
                m_line->setCompleter(c);
            }
            m_line->installEventFilter(this);
            m_line->show();
            m_line->setFocus();
            m_line->selectAll();
        }
        positionEditor();
        break;
    }
    default: break;
    }
}

void FormOverlay::positionEditor() {
    QWidget* w = m_line ? static_cast<QWidget*>(m_line.data()) : static_cast<QWidget*>(m_multi.data());
    if (!w) return;
    QRectF r = m_view->toViewport(m_editing.page, m_editing.rect);
    double z = m_view->zoom();
    QFont f = w->font();
    f.setPixelSize(std::max(8, int(std::min(r.height() * 0.62, 12.0 * z))));
    if (m_multi) f.setPixelSize(std::max(8, int(11 * z)));
    w->setFont(f);
    QRect g = r.toRect().adjusted(-1, -1, 1, 1);
    w->setGeometry(g);
    if (m_line) m_line->setAlignment(m_editing.quadding == 1 ? Qt::AlignHCenter : m_editing.quadding == 2 ? Qt::AlignRight : Qt::AlignLeft);
}

void FormOverlay::commitValue(const FormField& f, const QString& value) {
    try {
        fill::setValue(*m_page->doc(), f, value);
    } catch (const std::exception& ex) {
        m_page->window()->error(tr("The field could not be changed."), QString::fromUtf8(ex.what()));
    }
    // refresh this page's fields right away so the next click sees the new state
    try { m_pages[f.page] = fill::listPageFields(*m_page->doc(), f.page); m_all.clear(); for (auto& pf : m_pages) m_all += pf; } catch (...) {}
    m_view->viewport()->update();
}

void FormOverlay::closeEditor(bool commit) {
    if (m_closing || (!m_line && !m_multi)) return;
    m_closing = true;
    QString text = m_line ? m_line->text() : m_multi->toPlainText();
    QWidget* w = m_line ? static_cast<QWidget*>(m_line.data()) : static_cast<QWidget*>(m_multi.data());
    w->removeEventFilter(this);
    w->hide();
    w->deleteLater();
    m_line = nullptr; m_multi = nullptr;
    FormField f = m_editing;
    m_closing = false;
    if (commit && text != m_editOriginal) commitValue(f, text);
    m_view->setFocus();
}

void FormOverlay::openChoice(const FormField& f) {
    if (f.options.isEmpty()) return;
    // Non-blocking popup: choosing an entry commits it (no nested event loop on the GUI thread).
    auto* menu = new QMenu(m_view->viewport());
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName("fill-choice-menu");
    for (const auto& o : f.options) {
        QAction* a = menu->addAction(o.label.isEmpty() ? o.value : o.label);
        a->setCheckable(true);
        a->setChecked(f.values.contains(o.value) || f.value == o.value);
        connect(a, &QAction::triggered, this, [this, f, v = o.value] {
            if (f.type == FieldType::List && f.multiSelect) {
                QStringList vals = f.values;
                if (vals.contains(v)) vals.removeAll(v); else vals << v;
                commitValue(f, vals.join('\t'));
            } else commitValue(f, v);
        });
    }
    QRectF r = m_view->toViewport(f.page, f.rect);
    menu->popup(m_view->viewport()->mapToGlobal(QPoint(int(r.left()), int(r.bottom()))));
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
    if (!interactive() || m_all.isEmpty() || m_view->tool()) return false;
    perf::LatencyMeter::instance().begin("key");
    if (e->key() == Qt::Key_Tab || e->key() == Qt::Key_Backtab) { focusStop(e->key() == Qt::Key_Tab && !(e->modifiers() & Qt::ShiftModifier) ? 1 : -1); return true; }
    if (m_focusId && (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) {
        for (const auto& f : m_all) if (f.id == m_focusId && (f.type == FieldType::Checkbox || f.type == FieldType::Radio)) { activate(f); return true; }
    }
    return false;
}

bool FormOverlay::eventFilter(QObject* o, QEvent* ev) {
    if (o == m_view->viewport() && ev->type() == QEvent::Resize) { updateBanner(); return false; }
    if (o == m_view && ev->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(ev);
        if ((k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) && interactive() && !m_all.isEmpty() && !m_view->tool()) {
            keyPress(*m_view, k);
            return true;
        }
        return false;
    }
    if ((o == m_line.data() || o == m_multi.data()) && o) {
        if (ev->type() == QEvent::KeyPress) {
            auto* k = static_cast<QKeyEvent*>(ev);
            perf::LatencyMeter::instance().begin("key");
            const bool multi = o == m_multi.data();
            if (k->key() == Qt::Key_Escape) { closeEditor(false); return true; }
            if (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) {
                bool back = k->key() == Qt::Key_Backtab || (k->modifiers() & Qt::ShiftModifier);
                qint64 id = m_editing.id;
                closeEditor(true);
                m_focusId = id;
                focusStop(back ? -1 : 1);
                return true;
            }
            if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (!multi || (k->modifiers() & Qt::ControlModifier))) { closeEditor(true); return true; }
        } else if (ev->type() == QEvent::FocusOut && !m_closing) {
            auto* fe = static_cast<QFocusEvent*>(ev);
            if (fe->reason() != Qt::PopupFocusReason) QTimer::singleShot(0, this, [this] { if (hasEditor() && !(m_line && m_line->hasFocus()) && !(m_multi && m_multi->hasFocus())) closeEditor(true); });
        }
    }
    return false;
}

} // namespace folio::fillsign
