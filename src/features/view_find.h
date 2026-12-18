// Find bar and search controller (FR-VIEW-04): Ctrl+F, F3 / Shift+F3, Esc; highlights every hit, lists them in the
// sidebar and searches incrementally in a worker thread. The bar itself is qml/view/ViewFindBar.qml.
#pragma once
#include "core/view_search.h"
#include "ui/documentpage.h"
#include <QTimer>

namespace folio {
class SearchResults;

class FindController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool barVisible READ barVisible NOTIFY barVisibleChanged)
    Q_PROPERTY(QString query READ lastQuery WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool caseSensitive READ caseSensitive WRITE setCaseSensitive NOTIFY optionsChanged)
    Q_PROPERTY(bool wholeWord READ wholeWord WRITE setWholeWord NOTIFY optionsChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int hitCount READ hitCount NOTIFY statusChanged)
    Q_PROPERTY(int current READ currentIndex NOTIFY statusChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY statusChanged)
    Q_PROPERTY(QObject* results READ resultsObject CONSTANT)
public:
    explicit FindController(DocumentPage* page);
    ~FindController() override;
    void open(bool focus = true);            // show the bar (prefilled from the text selection)
    void close();
    bool barVisible() const { return m_visible; }
    void setQuery(const QString& text);      // programmatic typing; the search starts immediately
    void setCaseSensitive(bool on);
    void setWholeWord(bool on);
    bool caseSensitive() const { return m_opts.caseSensitive; }
    bool wholeWord() const { return m_opts.wholeWord; }
    QString status() const { return m_status; }
    Q_INVOKABLE void typed(const QString& text);     // the user is typing in the bar: debounced
    Q_INVOKABLE void submit(bool backwards);         // Enter / Shift+Enter in the bar
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void closeBar() { close(); }
    int hitCount() const;
    int currentIndex() const { return m_current; }       // global index, -1 = none
    bool searching() const;
    QString lastQuery() const { return m_opts.needle; }
    SearchResults* panel() const;
    QObject* resultsObject() const;
signals:
    void barVisibleChanged();
    void queryChanged();
    void optionsChanged();
    void statusChanged();
    void focusRequested();                   // QML: focus the input and select its text
private:
    void restart();
    void onPage(int id, const QVector<view::SearchHit>& hits);
    void onFinished(int id, bool cancelled);
    void updateStatus();
    void select(int global, bool scroll);
    void pushHighlights();
    DocumentPage* m_page;
    DocView* m_view;
    view::SearchRunner* m_runner;
    view::SearchOptions m_opts;
    QTimer m_debounce, m_highlightTimer, m_docTimer;
    QString m_status;
    QPair<int, int> m_cur{-1, -1};           // (page, index in page): stable while earlier pages stream in
    int m_current = -1;
    int m_startPage = 0;
    bool m_wantFirst = false;
    bool m_done = true;
    bool m_tabShown = false;
    bool m_visible = false;
    mutable bool m_wired = false;
};
} // namespace folio
