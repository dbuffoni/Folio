// Sidebar panels (FR-VIEW-02): page thumbnails, outline/bookmarks, search results.
#pragma once
#include "core/view_search.h"
#include "ui/documentpage.h"
#include <QAbstractListModel>
#include <QListView>
#include <QListWidget>
#include <QMap>
#include <QStackedWidget>
#include <QThreadPool>
#include <QTreeWidget>
#include <atomic>
#include <memory>

class QLabel;

namespace folio {
class ThumbModel;

/// Lazily rendered page thumbnails: only rows that are painted are requested, on a small private thread pool.
class ThumbnailPanel : public QListView {
    Q_OBJECT
public:
    explicit ThumbnailPanel(DocumentPage* page);
    ~ThumbnailPanel() override;
    int pageCount() const;
    int currentRow() const;
    int renderedCount() const { return m_rendered; }      // thumbnails delivered so far (tests, profiler)
    int cachedCount() const { return m_cache.size(); }
    bool hasThumb(int row) const { return m_cache.contains(row); }
    QRect rowRect(int row) const { return visualRect(model()->index(row, 0)); }
    const QPixmap* pixmapFor(int row);                    // requests a render on a miss
protected:
    void scrollContentsBy(int dx, int dy) override;
    void resizeEvent(QResizeEvent*) override;
private slots:
    void onThumb(quint64 gen, int row, const QImage& img);
private:
    friend class ThumbDelegate;
    void updateWanted();
    void docChanged(const QList<int>& pages);
    void syncCurrent(int page);
    DocumentPage* m_page;
    ThumbModel* m_model;
    QHash<int, QPixmap> m_cache;
    QSet<int> m_pending;
    QThreadPool m_pool;
    std::shared_ptr<std::atomic<quint64>> m_epoch;
    std::shared_ptr<std::atomic<int>> m_lo, m_hi;         // rows still worth rendering
    quint64 m_gen = 1;
    int m_rendered = 0;
    bool m_syncing = false;
};

class OutlinePanel : public QStackedWidget {
    Q_OBJECT
public:
    explicit OutlinePanel(DocumentPage* page);
    QTreeWidget* tree() const { return m_tree; }
    bool loaded() const { return m_loaded; }
    void load();                                          // builds the tree (deferred until idle / first show)
    int itemCount() const;
private:
    void build(const QVector<OutlineItem>& items, QTreeWidgetItem* parent);
    void activate(QTreeWidgetItem* it);
    DocumentPage* m_page;
    QTreeWidget* m_tree;
    QLabel* m_empty;
    bool m_loaded = false;
};

/// Search results grouped in page order. The find controller fills it; clicking a row asks it to jump there.
class SearchResultsPanel : public QWidget {
    Q_OBJECT
public:
    explicit SearchResultsPanel(QWidget* parent = nullptr);
    void clear();
    void addPage(int page, const QVector<view::SearchHit>& hits);   // keeps page order
    void setStatus(const QString& s);
    int count() const { return m_total; }
    QPair<int, int> pageIndexOf(int global) const;                  // (page, index in page)
    int globalIndexOf(int page, int idx) const;
    const view::SearchHit& hit(int global) const;
    QMap<int, QVector<QRectF>> rects() const;
    void setCurrent(int global);
    QListWidget* list() const { return m_list; }
signals:
    void hitActivated(int global);
private:
    QMap<int, QVector<view::SearchHit>> m_pages;
    QListWidget* m_list;
    QLabel* m_status;
    int m_total = 0;
    QVector<view::SearchHit> m_flat;
    bool m_setting = false;
};
} // namespace folio
