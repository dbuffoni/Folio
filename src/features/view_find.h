// Find bar and search controller (FR-VIEW-04): Ctrl+F, F3 / Shift+F3, Esc; highlights every hit, lists them in the
// sidebar and searches incrementally in a worker thread.
#pragma once
#include "core/view_search.h"
#include "ui/documentpage.h"
#include <QFrame>
#include <QTimer>

class QLabel;
class QLineEdit;
class QToolButton;

namespace folio {
class SearchResultsPanel;

class FindController : public QObject {
    Q_OBJECT
public:
    explicit FindController(DocumentPage* page);
    ~FindController() override;
    void open(bool focus = true);            // show the bar (prefilled from the text selection)
    void close();
    bool barVisible() const;
    void setQuery(const QString& text);      // programmatic typing; the search starts immediately
    void setCaseSensitive(bool on);
    void setWholeWord(bool on);
    void next();
    void previous();
    int hitCount() const;
    int currentIndex() const { return m_current; }       // global index, -1 = none
    bool searching() const;
    QString lastQuery() const { return m_opts.needle; }
    QLineEdit* input() const { return m_input; }
    QFrame* bar() const { return m_bar; }
    SearchResultsPanel* panel() const;
protected:
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    void restart();
    void onPage(int id, const QVector<view::SearchHit>& hits);
    void onFinished(int id, bool cancelled);
    void updateStatus();
    void select(int global, bool scroll);
    void reposition();
    void pushHighlights();
    DocumentPage* m_page;
    DocView* m_view;
    view::SearchRunner* m_runner;
    view::SearchOptions m_opts;
    QFrame* m_bar;
    QLineEdit* m_input;
    QToolButton *m_case, *m_word, *m_prev, *m_next, *m_close;
    QLabel* m_status;
    QTimer m_debounce, m_highlightTimer, m_docTimer;
    QPair<int, int> m_cur{-1, -1};           // (page, index in page): stable while earlier pages stream in
    int m_current = -1;
    int m_startPage = 0;
    bool m_wantFirst = false;
    bool m_done = true;
    bool m_tabShown = false;
    mutable bool m_wired = false;
};
} // namespace folio
