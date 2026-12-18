#include "features/view_find.h"
#include "features/view_sidebar.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/textselect.h"

namespace folio {
FindController::FindController(DocumentPage* page) : QObject(page), m_page(page), m_view(page->view()) {
    setObjectName("view-find");
    m_runner = new view::SearchRunner(page->doc(), this);
    m_debounce.setSingleShot(true); m_debounce.setInterval(150);
    m_highlightTimer.setSingleShot(true); m_highlightTimer.setInterval(40);
    m_docTimer.setSingleShot(true); m_docTimer.setInterval(500);
    connect(&m_debounce, &QTimer::timeout, this, &FindController::restart);
    connect(&m_highlightTimer, &QTimer::timeout, this, &FindController::pushHighlights);
    connect(&m_docTimer, &QTimer::timeout, this, [this] { if (barVisible() && !m_opts.needle.isEmpty()) restart(); });
    connect(page->doc(), &PdfDoc::changed, this, [this] { if (barVisible() && !m_opts.needle.isEmpty()) m_docTimer.start(); });
    connect(m_runner, &view::SearchRunner::pageHits, this, &FindController::onPage);
    connect(m_runner, &view::SearchRunner::finished, this, &FindController::onFinished);
    connect(m_runner, &view::SearchRunner::progress, this, [this](int, int, int) { updateStatus(); });
}

FindController::~FindController() = default;

SearchResults* FindController::panel() const {
    auto* p = qobject_cast<SearchResults*>(m_page->sidebarController("search"));
    if (p && !m_wired) {
        m_wired = true;
        auto* self = const_cast<FindController*>(this);
        connect(p, &SearchResults::hitActivated, self, [self](int g) { self->select(g, true); });
    }
    return p;
}
QObject* FindController::resultsObject() const { return panel(); }
int FindController::hitCount() const { auto* p = panel(); return p ? p->count() : 0; }
bool FindController::searching() const { return m_runner->running(); }

void FindController::open(bool focus) {
    perf::LatencyMeter::instance().begin("key");
    QString seed;
    if (auto* sel = m_page->data<TextSelection>("text-selection"); sel && sel->hasSelection()) seed = sel->text().section('\n', 0, 0).simplified().left(120);
    panel();                                         // wire the results list
    if (!m_visible) { m_visible = true; emit barVisibleChanged(); }
    if (!seed.isEmpty() && seed != m_opts.needle) { m_opts.needle = seed; emit queryChanged(); m_debounce.stop(); restart(); }
    else if (!m_opts.needle.isEmpty() && m_current < 0 && m_runner->searchId() == 0) restart();
    if (focus) emit focusRequested();
}

void FindController::close() {
    m_debounce.stop();
    m_runner->cancel();
    m_done = true;
    if (m_visible) { m_visible = false; emit barVisibleChanged(); }
    m_view->setSearchHighlights({}, {-1, -1});
    if (auto* p = panel()) { p->clear(); p->setStatus(tr("Press Ctrl+F to search.")); }
    m_current = -1; m_cur = {-1, -1};
    m_status.clear();
    emit statusChanged();
    m_view->forceActiveFocus();
}

void FindController::typed(const QString& text) {
    if (text == m_opts.needle) return;
    m_opts.needle = text;
    emit queryChanged();
    m_debounce.start();
}

void FindController::submit(bool backwards) {
    if (m_debounce.isActive()) {
        m_debounce.stop(); restart();
        return;
    }
    if (backwards) previous(); else next();
}

void FindController::setQuery(const QString& text) {
    if (!m_visible) open(false);
    if (text != m_opts.needle) { m_opts.needle = text; emit queryChanged(); }
    m_debounce.stop();
    restart();
}
void FindController::setCaseSensitive(bool on) { if (on == m_opts.caseSensitive) return; m_opts.caseSensitive = on; emit optionsChanged(); restart(); }
void FindController::setWholeWord(bool on) { if (on == m_opts.wholeWord) return; m_opts.wholeWord = on; emit optionsChanged(); restart(); }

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
    if (s != m_status) m_status = s;
    emit statusChanged();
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
    }
    void documentOpened(DocumentPage& p) override {
        auto* c = new FindController(&p);
        p.setData("view-find", c);
        p.addCanvasItem("find-bar", qmlUrl("view/ViewFindBar"), c);
    }
};
FOLIO_FEATURE(ViewFind)
} // namespace folio
