// Text search (FR-VIEW-04): per-page matching with snippets, and a runner that searches a private copy of the
// document in a worker thread, delivering hits page by page so the UI stays responsive on large files.
#pragma once
#include "core/pdfdoc.h"
#include "core/view_async.h"
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <atomic>
#include <memory>

namespace folio::view {
struct SearchOptions {
    QString needle;
    bool caseSensitive = false;
    bool wholeWord = false;
    bool operator==(const SearchOptions& o) const { return needle == o.needle && caseSensitive == o.caseSensitive && wholeWord == o.wholeWord; }
};
struct SearchHit {
    int page = -1;
    QRectF rect;                   // page space
    QString before, match, after;  // snippet pieces (single line of text)
    QString snippet() const { return before + match + after; }
};

/// All matches on one page (reading order). Ligatures and no-break spaces are normalised so "fi" finds "ﬁ".
QVector<SearchHit> searchPage(const PdfDoc& doc, int page, const SearchOptions& o);

class SearchRunner : public QObject {
    Q_OBJECT
public:
    explicit SearchRunner(PdfDoc* doc, QObject* parent = nullptr);
    ~SearchRunner() override;
    /// Cancels any running search and starts a new one. Pages are visited from `startPage` and wrap around.
    void start(const SearchOptions& o, int startPage = 0);
    void cancel();
    bool running() const { return m_running; }
    int searchId() const { return m_id; }
signals:
    void pageHits(int searchId, const QVector<folio::view::SearchHit>& hits);   // only pages that have matches
    void progress(int searchId, int pagesDone, int pagesTotal);
    void finished(int searchId, bool cancelled);
private slots:
    void onPage(int id, const QVector<folio::view::SearchHit>& hits);
    void onProgress(int id, int done, int total);
    void onFinished(int id, bool cancelled);
private:
    struct Job { std::atomic<bool> cancel{false}; QMutex run; };
    PdfDoc* m_doc;
    DocSource m_src;
    std::shared_ptr<Job> m_job;
    int m_id = 0;
    bool m_running = false;
};
}
Q_DECLARE_METATYPE(QVector<folio::view::SearchHit>)
