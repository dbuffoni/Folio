// Field authoring (FR-FRM-08/11/15/16/17/20): draw, select, move, resize, delete, properties panel, detected proposals.
#include "features/fill_ctl.h"
#include "ui/perf.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace folio::fillsign {
using fill::FieldType;
using fill::FormField;
using fill::Tool;

struct AuthorTool::Ui {
    QLabel* title; QLineEdit* name; QLineEdit* tip; QCheckBox *required, *readOnly, *multiline; QSpinBox* maxLen;
    QComboBox* kind; QPlainTextEdit* choices; QLineEdit* caption; QLabel* error; QPushButton* del;
    QListWidget* props; QPushButton *detectBtn, *createBtn;
    QWidget *rowChoices, *rowCaption, *rowKind, *rowMax, *rowMulti, *fieldBox;
    bool loading = false;
};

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

AuthorTool::AuthorTool(DocumentPage* p) : Overlay(p), m_page(p), m_view(p->view()) {
    buildPanel();
    connect(m_page->doc(), &PdfDoc::changed, this, [this] { QTimer::singleShot(0, this, [this] { refreshPanel(); }); });
}
AuthorTool::~AuthorTool() { delete m_ui; }

void AuthorTool::buildPanel() {
    m_ui = new Ui;
    m_panel = new QWidget;
    m_panel->setObjectName("fill-props-panel");
    auto* v = new QVBoxLayout(m_panel);
    m_ui->title = new QLabel(tr("Form fields"));
    QFont f = m_ui->title->font(); f.setBold(true); m_ui->title->setFont(f);
    v->addWidget(m_ui->title);
    // detection
    m_ui->detectBtn = new QPushButton(tr("Detect fields"));
    m_ui->detectBtn->setToolTip(tr("Suggest fields for this page from lines, boxes and underscores"));
    m_ui->props = new QListWidget;
    m_ui->props->setObjectName("fill-proposals");
    m_ui->props->setMaximumHeight(140);
    m_ui->createBtn = new QPushButton(tr("Create checked fields"));
    v->addWidget(m_ui->detectBtn);
    v->addWidget(m_ui->props);
    v->addWidget(m_ui->createBtn);
    // properties
    m_ui->fieldBox = new QWidget;
    auto* fl = new QFormLayout(m_ui->fieldBox);
    fl->setContentsMargins(0, 8, 0, 0);
    m_ui->name = new QLineEdit; m_ui->name->setObjectName("fill-prop-name");
    m_ui->tip = new QLineEdit; m_ui->tip->setObjectName("fill-prop-tip");
    m_ui->required = new QCheckBox(tr("Required"));
    m_ui->readOnly = new QCheckBox(tr("Read-only"));
    m_ui->multiline = new QCheckBox(tr("Several lines"));
    m_ui->maxLen = new QSpinBox; m_ui->maxLen->setRange(0, 9999); m_ui->maxLen->setSpecialValueText(tr("No limit"));
    m_ui->kind = new QComboBox; m_ui->kind->addItems({tr("Dropdown"), tr("List box")});
    m_ui->choices = new QPlainTextEdit; m_ui->choices->setMaximumHeight(90); m_ui->choices->setPlaceholderText(tr("One choice per line"));
    m_ui->caption = new QLineEdit;
    m_ui->error = new QLabel; m_ui->error->setWordWrap(true);
    QPalette pal = m_ui->error->palette(); pal.setColor(QPalette::WindowText, QApplication::palette().color(QPalette::Link)); m_ui->error->setPalette(pal);
    m_ui->del = new QPushButton(tr("Delete field"));
    fl->addRow(tr("Name"), m_ui->name);
    fl->addRow(tr("Tooltip"), m_ui->tip);
    fl->addRow(m_ui->required);
    fl->addRow(m_ui->readOnly);
    fl->addRow(m_ui->multiline);
    fl->addRow(tr("Max length"), m_ui->maxLen);
    fl->addRow(tr("Type"), m_ui->kind);
    fl->addRow(tr("Choices"), m_ui->choices);
    fl->addRow(tr("Caption"), m_ui->caption);
    fl->addRow(m_ui->error);
    fl->addRow(m_ui->del);
    m_ui->rowMax = m_ui->maxLen; m_ui->rowMulti = m_ui->multiline; m_ui->rowKind = m_ui->kind; m_ui->rowChoices = m_ui->choices; m_ui->rowCaption = m_ui->caption;
    v->addWidget(m_ui->fieldBox);
    v->addStretch(1);
    m_ui->fieldBox->hide();

    auto patchOf = [this](auto fn) {
        if (m_ui->loading || !m_sel) return;
        fill::FieldPatch p; fn(p);
        try { fill::updateField(*m_page->doc(), m_sel, p); } catch (const std::exception& e) { m_ui->error->setText(e.what()); }
        if (auto* c = controller(m_page)) c->form->refreshNow();
    };
    connect(m_ui->tip, &QLineEdit::editingFinished, this, [=] { patchOf([&](fill::FieldPatch& p) { p.tooltip = m_ui->tip->text(); }); });
    connect(m_ui->required, &QCheckBox::toggled, this, [=](bool b) { patchOf([&](fill::FieldPatch& p) { p.required = b; }); });
    connect(m_ui->readOnly, &QCheckBox::toggled, this, [=](bool b) { patchOf([&](fill::FieldPatch& p) { p.readOnly = b; }); });
    connect(m_ui->multiline, &QCheckBox::toggled, this, [=](bool b) { patchOf([&](fill::FieldPatch& p) { p.multiline = b; }); });
    connect(m_ui->maxLen, &QSpinBox::editingFinished, this, [=] { patchOf([&](fill::FieldPatch& p) { p.maxLen = m_ui->maxLen->value(); }); });
    connect(m_ui->kind, qOverload<int>(&QComboBox::activated), this, [=](int i) { patchOf([&](fill::FieldPatch& p) { p.asDropdown = (i == 0); }); });
    connect(m_ui->caption, &QLineEdit::editingFinished, this, [=] { patchOf([&](fill::FieldPatch& p) { p.caption = m_ui->caption->text(); }); });
    connect(m_ui->name, &QLineEdit::editingFinished, this, [this] {
        if (m_ui->loading || !m_sel) return;
        QString err;
        if (!applyName(m_ui->name->text(), &err)) m_ui->error->setText(err); else m_ui->error->clear();
    });
    connect(m_ui->del, &QPushButton::clicked, this, [this] { deleteSelected(); });
    connect(m_ui->detectBtn, &QPushButton::clicked, this, [this] { detect(); });
    connect(m_ui->createBtn, &QPushButton::clicked, this, [this] {
        QList<int> idx;
        for (int i = 0; i < m_ui->props->count(); ++i) if (m_ui->props->item(i)->checkState() == Qt::Checked) idx << m_ui->props->item(i)->data(Qt::UserRole).toInt();
        createProposals(idx);
    });
    auto commitChoices = [this] {
        if (m_ui->loading || !m_sel) return;
        QVector<fill::Option> opts;
        for (auto l : m_ui->choices->toPlainText().split('\n', Qt::SkipEmptyParts)) { l = l.trimmed(); if (!l.isEmpty()) opts.push_back({l, l}); }
        fill::FieldPatch p; p.options = opts;
        fill::updateField(*m_page->doc(), m_sel, p);
        if (auto* c = controller(m_page)) c->form->refreshNow();
    };
    m_ui->choices->installEventFilter(this);
    connect(m_ui->choices, &QPlainTextEdit::textChanged, this, [this] { m_ui->choices->setProperty("dirty", true); });
    connect(qApp, &QApplication::focusChanged, this, [this, commitChoices](QWidget* old, QWidget*) { if (old == m_ui->choices && m_ui->choices->property("dirty").toBool()) { m_ui->choices->setProperty("dirty", false); commitChoices(); } });
}

bool AuthorTool::applyName(const QString& name, QString* err) {
    bool ok = fill::renameField(*m_page->doc(), m_sel, name, err);
    if (ok) if (auto* c = controller(m_page)) c->form->refreshNow();
    return ok;
}

void AuthorTool::select(qint64 id) {
    m_sel = id;
    m_selPage = -1;
    if (id) if (auto f = fill::findField(*m_page->doc(), id)) m_selPage = f->page;
    refreshPanel();
    emit selectionChanged();
    m_view->viewport()->update();
}

void AuthorTool::refreshPanel() {
    m_ui->loading = true;
    std::optional<FormField> f = m_sel ? fill::findField(*m_page->doc(), m_sel) : std::nullopt;
    if (!f) { m_sel = 0; m_ui->fieldBox->hide(); m_ui->title->setText(tr("Form fields")); }
    else {
        m_ui->fieldBox->show();
        m_ui->title->setText(tr("Field: %1").arg(fill::typeName(f->type)));
        m_ui->name->setText(f->name); m_ui->tip->setText(f->tooltip);
        m_ui->required->setChecked(f->required); m_ui->readOnly->setChecked(f->readOnly);
        bool text = f->type == FieldType::Text, choice = f->type == FieldType::Combo || f->type == FieldType::List;
        m_ui->multiline->setVisible(text); m_ui->multiline->setChecked(f->multiline);
        m_ui->maxLen->setVisible(text); m_ui->maxLen->setValue(f->maxLen);
        m_ui->kind->setVisible(choice); m_ui->kind->setCurrentIndex(f->type == FieldType::Combo ? 0 : 1);
        m_ui->choices->setVisible(choice);
        QStringList l; for (auto& o : f->options) l << (o.label.isEmpty() ? o.value : o.label);
        m_ui->choices->setPlainText(l.join('\n')); m_ui->choices->setProperty("dirty", false);
        m_ui->caption->setVisible(f->type == FieldType::Button);
        // form-layout labels of hidden rows: hide the label too
        auto* fl = qobject_cast<QFormLayout*>(m_ui->fieldBox->layout());
        for (QWidget* w : {static_cast<QWidget*>(m_ui->maxLen), static_cast<QWidget*>(m_ui->kind), static_cast<QWidget*>(m_ui->choices), static_cast<QWidget*>(m_ui->caption)})
            if (auto* lab = fl->labelForField(w)) lab->setVisible(w->isVisibleTo(m_ui->fieldBox));
        m_ui->del->setText(f->type == FieldType::Radio ? tr("Delete option") : tr("Delete field"));
    }
    m_ui->loading = false;
}

void AuthorTool::deleteSelected() {
    if (!m_sel) return;
    qint64 id = m_sel;
    m_sel = 0;
    try { fill::deleteWidget(*m_page->doc(), id); } catch (const std::exception& e) { m_page->window()->error(tr("The field could not be deleted."), e.what()); }
    if (auto* c = controller(m_page)) c->form->refreshNow();
    refreshPanel();
    emit selectionChanged();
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

void AuthorTool::detect() {
    PdfDoc* d = m_page->doc();
    int page = m_view->currentPage();
    m_props.clear();
    m_ui->props->clear();
    QVector<fill::Area> found;
    try { found = fill::detectPage(*d, page); } catch (...) {}
    auto* c = controller(m_page);
    for (const auto& a : found) {
        bool covered = false;
        if (c) for (const auto& f : c->form->pageFields(page)) if (f.rect.intersects(a.rect)) { covered = true; break; }
        if (!covered) m_props << a;
    }
    for (int i = 0; i < m_props.size(); ++i) {
        const auto& a = m_props[i];
        QString kind = a.kind == fill::AreaKind::Checkbox ? tr("Check box") : a.kind == fill::AreaKind::Comb ? tr("Comb (%1 cells)").arg(a.cells) : tr("Text");
        auto* it = new QListWidgetItem(QString("%1 \u2013 %2").arg(a.label.isEmpty() ? tr("(no label)") : a.label, kind), m_ui->props);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(a.label.isEmpty() ? Qt::Unchecked : Qt::Checked);   // unlabeled proposals are less certain
        it->setData(Qt::UserRole, i);
    }
    if (m_props.isEmpty()) m_ui->props->addItem(tr("Nothing that looks like a field was found."));
    m_view->viewport()->update();
}
void AuthorTool::clearProposals() { m_props.clear(); if (m_ui) m_ui->props->clear(); }

void AuthorTool::createProposals(const QList<int>& idx) {
    PdfDoc* d = m_page->doc();
    QSet<QString> taken = fill::takenNames(*d);
    QVector<fill::FieldSpec> specs;
    for (int i : idx) {
        if (i < 0 || i >= m_props.size()) continue;
        const auto& a = m_props[i];
        fill::FieldSpec s; s.page = a.page; s.rect = a.rect;
        s.tool = a.kind == fill::AreaKind::Checkbox ? Tool::Checkbox : Tool::Text;
        if (a.kind == fill::AreaKind::Comb) { s.comb = true; s.maxLen = a.cells; }
        s.name = fill::autoName(s.tool, a.label, taken);
        taken.insert(s.name);
        if (!a.label.isEmpty()) s.tooltip = a.label;
        specs << s;
    }
    if (specs.isEmpty()) return;
    try { fill::createFields(*d, specs, tr("Create %n field(s)", "", int(specs.size()))); }
    catch (const std::exception& e) { m_page->window()->error(tr("The fields could not be created."), e.what()); return; }
    QList<int> sorted = idx; std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    for (int i : sorted) if (i >= 0 && i < m_props.size()) m_props.removeAt(i);
    clearProposals();
    if (auto* c = controller(m_page)) c->form->refreshNow();
    m_view->viewport()->update();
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
    QColor hi = QApplication::palette().color(QPalette::Highlight);
    double z = v.zoom();
    for (int i = 0; i < m_props.size(); ++i) {
        const auto& a = m_props[i];
        if (a.page != page) continue;
        QColor f = hi; f.setAlpha(36); p.fillRect(a.rect, f);
        QPen pen(hi, 0); pen.setStyle(Qt::DotLine); p.setPen(pen); p.drawRect(a.rect);
    }
    if (m_drag && m_dragPage == page) {
        QPen pen(hi, 0); p.setPen(pen); p.setBrush(Qt::NoBrush);
        if (m_op == Op::Draw) { p.drawRect(QRectF(m_start, m_cur).normalized()); }
    }
    if (m_sel && m_selPage == page) {
        QRectF r = m_drag ? m_liveRect : QRectF();
        if (!m_drag) if (auto f = fill::findField(*m_page->doc(), m_sel)) r = f->rect;
        p.setPen(QPen(hi, 2.0 / z)); p.setBrush(Qt::NoBrush); p.drawRect(r);
        p.setBrush(QApplication::palette().color(QPalette::Base)); p.setPen(QPen(hi, 1.0 / z));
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
        if (m_props[i].page == h.page && m_props[i].rect.contains(h.pt)) { createProposals({i}); return true; }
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
        m_op = Op::Select;     // one field per tool pick, like the web version
        if (auto* a = m_page->window()->action("author.select")) a->setChecked(true);
    } else if (m_sel && m_liveRect != m_startRect) {
        try { fill::moveWidget(*m_page->doc(), m_sel, m_liveRect); } catch (const std::exception& e) { m_page->window()->error(tr("The field could not be moved."), e.what()); }
        if (auto* c = controller(m_page)) c->form->refreshNow();
        refreshPanel();
    }
    m_resize = false;
    m_view->viewport()->update();
    return true;
}
bool AuthorTool::keyPress(DocView&, QKeyEvent* e) {
    if (m_view->tool() != this) return false;
    perf::LatencyMeter::instance().begin("key");
    if (e->key() == Qt::Key_Escape) { if (m_sel) select(0); else if (m_op == Op::Draw) m_op = Op::Select; return true; }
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
    if (m_op == Op::Draw) return QCursor(Qt::CrossCursor);
    if (auto* c = controller(m_page)) if (h.valid() && c->form->fieldAt(h.page, h.pt)) return QCursor(Qt::SizeAllCursor);
    return {};
}

} // namespace folio::fillsign
