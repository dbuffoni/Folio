#include "features/view_find.h"
#include "features/view_sidebar.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/textselect.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QShortcut>
#include <QToolButton>

namespace folio {
namespace {
QToolButton* mkButton(const QString& icon, const QString& tip, bool checkable = false) {
    auto* b = new QToolButton;
    b->setIcon(icons::get(icon));
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setCheckable(checkable);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}
}

FindController::FindController(DocumentPage* page) : QObject(page), m_page(page), m_view(page->view()) {
    setObjectName("view-find");
    m_runner = new view::SearchRunner(page->doc(), this);
    m_bar = new QFrame(m_view);
    m_bar->setObjectName("find-bar");
    m_bar->setFrameShape(QFrame::StyledPanel);
    m_bar->setAutoFillBackground(true);
    m_bar->hide();
    auto* l = new QHBoxLayout(m_bar);
    l->setContentsMargins(6, 4, 6, 4); l->setSpacing(2);
    m_input = new QLineEdit;
    m_input->setObjectName("find-input");
    m_input->setPlaceholderText(tr("Find in document"));
    m_input->setClearButtonEnabled(true);
    m_input->setMinimumWidth(190);
    m_input->setAccessibleName(tr("Find in document"));
    m_case = mkButton("case-sensitive", tr("Match case"), true); m_case->setObjectName("find-case");
    m_word = mkButton("whole-word", tr("Whole words"), true); m_word->setObjectName("find-word");
    m_prev = mkButton("chevron-up", tr("Previous match (Shift+F3)")); m_prev->setObjectName("find-prev");
    m_next = mkButton("chevron-down", tr("Next match (F3)")); m_next->setObjectName("find-next");
    m_close = mkButton("x", tr("Close (Esc)")); m_close->setObjectName("find-close");
    m_status = new QLabel; m_status->setObjectName("find-status"); m_status->setMinimumWidth(90);
    for (QWidget* w : std::initializer_list<QWidget*>{m_input, m_case, m_word, m_status, m_prev, m_next, m_close}) l->addWidget(w);
    auto* esc = new QShortcut(QKeySequence(Qt::Key_Escape), m_view, [this] { if (barVisible()) close(); }, Qt::WidgetShortcut);
    Q_UNUSED(esc)
    m_input->installEventFilter(this);
    m_view->installEventFilter(this);

    m_debounce.setSingleShot(true); m_debounce.setInterval(150);
    m_highlightTimer.setSingleShot(true); m_highlightTimer.setInterval(40);
    m_docTimer.setSingleShot(true); m_docTimer.setInterval(500);
    connect(&m_debounce, &QTimer::timeout, this, &FindController::restart);
    connect(&m_highlightTimer, &QTimer::timeout, this, &FindController::pushHighlights);
    connect(&m_docTimer, &QTimer::timeout, this, [this] { if (barVisible() && !m_opts.needle.isEmpty()) restart(); });
    connect(page->doc(), &PdfDoc::changed, this, [this] { if (barVisible() && !m_opts.needle.isEmpty()) m_docTimer.start(); });
    connect(m_input, &QLineEdit::textChanged, this, [this](const QString& t) { m_opts.needle = t; m_debounce.start(); });
    connect(m_input, &QLineEdit::returnPressed, this, [this] { if (m_debounce.isActive()) { m_debounce.stop(); restart(); } else next(); });
    connect(m_case, &QToolButton::toggled, this, [this](bool on) { m_opts.caseSensitive = on; restart(); });
    connect(m_word, &QToolButton::toggled, this, [this](bool on) { m_opts.wholeWord = on; restart(); });
    connect(m_next, &QToolButton::clicked, this, &FindController::next);
    connect(m_prev, &QToolButton::clicked, this, &FindController::previous);
    connect(m_close, &QToolButton::clicked, this, &FindController::close);
    connect(m_runner, &view::SearchRunner::pageHits, this, &FindController::onPage);
    connect(m_runner, &view::SearchRunner::finished, this, &FindController::onFinished);
    connect(m_runner, &view::SearchRunner::progress, this, [this](int, int, int) { updateStatus(); });
}

FindController::~FindController() = default;

SearchResultsPanel* FindController::panel() const {
    auto* p = qobject_cast<SearchResultsPanel*>(m_page->sidebarTab("search"));
    if (p && !m_wired) {
        m_wired = true;
        auto* self = const_cast<FindController*>(this);
        connect(p, &SearchResultsPanel::hitActivated, self, [self](int g) { self->select(g, true); });
    }
    return p;
}
bool FindController::barVisible() const { return m_bar->isVisibleTo(m_view); }
int FindController::hitCount() const { auto* p = panel(); return p ? p->count() : 0; }
bool FindController::searching() const { return m_runner->running(); }

void FindController::reposition() {
    m_bar->adjustSize();
    const int w = std::min(m_bar->sizeHint().width(), m_view->width() - 24);
    m_bar->setGeometry(std::max(8, m_view->viewport()->width() - w - 14), 8, w, m_bar->sizeHint().height());
    m_bar->raise();
}

bool FindController::eventFilter(QObject* o, QEvent* e) {
    if (o == m_view && (e->type() == QEvent::Resize || e->type() == QEvent::Show) && m_bar->isVisible()) reposition();
    if (o == m_input && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_Escape) { close(); return true; }
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ShiftModifier)) { m_debounce.stop(); previous(); return true; }
        if (k->key() == Qt::Key_F3) { if (k->modifiers() & Qt::ShiftModifier) previous(); else next(); return true; }
        if (k->key() == Qt::Key_Down) { next(); return true; }
        if (k->key() == Qt::Key_Up) { previous(); return true; }
    }
    return QObject::eventFilter(o, e);
}

void FindController::open(bool focus) {
    perf::LatencyMeter::instance().begin("key");
    QString seed;
    if (auto* sel = m_page->data<TextSelection>("text-selection"); sel && sel->hasSelection()) seed = sel->text().section('\n', 0, 0).simplified().left(120);
    m_bar->show();
    reposition();
    if (!seed.isEmpty() && seed != m_input->text()) m_input->setText(seed);   // triggers a search
    if (focus) { m_input->setFocus(); m_input->selectAll(); }
    else if (!m_input->text().isEmpty()) restart();
    if (!m_input->text().isEmpty() && m_current < 0 && m_runner->searchId() == 0) restart();
}

void FindController::close() {
    m_debounce.stop();
    m_runner->cancel();
    m_done = true;
    m_bar->hide();
    m_view->setSearchHighlights({}, {-1, -1});
    if (auto* p = panel()) { p->clear(); p->setStatus(tr("Press Ctrl+F to search.")); }
    m_current = -1; m_cur = {-1, -1};
    m_view->setFocus();
}

void FindController::setQuery(const QString& text) {
    if (!barVisible()) open(false);
    QSignalBlocker b(m_input);
    m_input->setText(text);
    m_opts.needle = text;
    m_debounce.stop();
    restart();
}
void FindController::setCaseSensitive(bool on) { m_case->setChecked(on); }
void FindController::setWholeWord(bool on) { m_word->setChecked(on); }

void FindController::restart() {
    m_runner->cancel();
    auto* p = panel();
    if (p) p->clear();
    m_current = -1; m_cur = {-1, -1};
    m_tabShown = false;
    m_view->setSearchHighlights({}, {-1, -1});
    if (m_opts.needle.isEmpty()) { m_done = true; if (p) p->setStatus(tr("Type to search.")); updateStatus(); return; }
    m_done = false; m_wantFirst = true;
    m_startPage = m_view->currentPage();
    m_runner->start(m_opts, m_startPage);
    updateStatus();
}

void FindController::onPage(int, const QVector<view::SearchHit>& hits) {
    auto* p = panel();
    if (!p || hits.isEmpty()) return;
    p->addPage(hits[0].page, hits);
    if (m_wantFirst) {                              // the first page to report is the first one at/after the current page
        m_wantFirst = false;
        m_cur = {hits[0].page, 0};
        m_current = p->globalIndexOf(m_cur.first, 0);
        select(m_current, true);
        if (!m_tabShown && m_page->sidebarVisible()) { m_page->showSidebarTab("search"); m_tabShown = true; }
    } else if (m_cur.first >= 0) {
        m_current = p->globalIndexOf(m_cur.first, m_cur.second);   // earlier pages shift the global index
        p->setCurrent(m_current);
    }
    m_highlightTimer.start();
    updateStatus();
}

void FindController::onFinished(int, bool) { m_done = true; pushHighlights(); updateStatus(); }

void FindController::pushHighlights() {
    auto* p = panel();
    if (!p) return;
    m_view->setSearchHighlights(p->rects(), m_cur);
}

void FindController::updateStatus() {
    auto* p = panel();
    const int n = p ? p->count() : 0;
    QString s;
    if (m_opts.needle.isEmpty()) s.clear();
    else if (n == 0) s = m_done ? tr("No results") : tr("Searching…");
    else s = (m_current >= 0 ? tr("%1 of %2").arg(m_current + 1).arg(n) : QString::number(n)) + (m_done ? QString() : QStringLiteral("+"));
    m_status->setText(s);
    if (p) {
        if (n == 0) p->setStatus(m_opts.needle.isEmpty() ? tr("Type to search.") : (m_done ? tr("No results for “%1”.").arg(m_opts.needle) : tr("Searching…")));
        else p->setStatus(tr("%n result(s)", nullptr, n) + (m_done ? QString() : tr(", searching…")));
    }
}

void FindController::select(int global, bool scroll) {
    auto* p = panel();
    if (!p || global < 0 || global >= p->count()) return;
    m_current = global;
    m_cur = p->pageIndexOf(global);
    const auto& h = p->hit(global);
    p->setCurrent(global);
    if (scroll) {
        const auto vis = m_view->visiblePages();
        if (!vis.contains(h.page) || m_view->layout() != DocView::Layout::Continuous) m_view->goToPage(h.page, QPointF(h.rect.left(), std::max(0.0, h.rect.top() - 60)));
        m_view->ensureVisible(h.page, h.rect, 80);
    }
    pushHighlights();
    updateStatus();
}

void FindController::next() {
    perf::LatencyMeter::instance().begin("key");
    if (!barVisible()) { open(true); return; }
    auto* p = panel();
    if (!p || p->count() == 0) { if (!m_opts.needle.isEmpty() && m_done) restart(); return; }
    int g = m_current < 0 ? 0 : (m_current + 1) % p->count();
    select(g, true);
}

void FindController::previous() {
    perf::LatencyMeter::instance().begin("key");
    if (!barVisible()) { open(true); return; }
    auto* p = panel();
    if (!p || p->count() == 0) return;
    int g = m_current < 0 ? p->count() - 1 : (m_current - 1 + p->count()) % p->count();
    select(g, true);
}

class ViewFind : public Feature {
public:
    const char* id() const override { return "view-find"; }
    void install(MainWindow& w) override {
        auto ctl = [&w]() -> FindController* { auto* p = w.current(); return p ? p->data<FindController>("view-find") : nullptr; };
        auto* find = w.addCommand("edit.find", QObject::tr("&Find…"), "search", QKeySequence::Find, w.menu("edit"));
        auto* fn = w.addCommand("edit.findnext", QObject::tr("Find &next"), "chevron-down", QKeySequence(Qt::Key_F3), w.menu("edit"));
        auto* fp = w.addCommand("edit.findprev", QObject::tr("Find pre&vious"), "chevron-up", QKeySequence(Qt::SHIFT | Qt::Key_F3), w.menu("edit"));
        QObject::connect(find, &QAction::triggered, &w, [ctl] { if (auto* c = ctl()) c->open(true); });
        QObject::connect(fn, &QAction::triggered, &w, [ctl] { if (auto* c = ctl()) c->next(); });
        QObject::connect(fp, &QAction::triggered, &w, [ctl] { if (auto* c = ctl()) c->previous(); });
        w.toolbar(Mode::View)->addAction(find);
    }
    void documentOpened(DocumentPage& p) override { p.setData("view-find", new FindController(&p)); }
};
FOLIO_FEATURE(ViewFind)
} // namespace folio
