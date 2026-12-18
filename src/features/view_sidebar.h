// Sidebar panels (FR-VIEW-02): page thumbnails, outline/bookmarks, search results. Each controller is a QObject
// (the list ones are also the model) that the QML panels in qml/view/ present; all logic stays here.
#pragma once
#include "core/view_search.h"
#include "ui/documentpage.h"
#include <QAbstractListModel>
#include <QMap>
#include <QVector>
#include <atomic>
#include <memory>

namespace folio {
struct ThumbSource;

/// Page thumbnails. The QML ListView only instantiates the visible rows; each row's asynchronous Image asks the
/// `image://thumb/` provider for its picture, so thumbnails are rendered lazily on the image loader thread and a
/// request for a row that scrolled away is cancelled by Qt before it starts. 
class ThumbnailController : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QObject* model READ self CONSTANT)
    Q_PROPERTY(int count READ pageCount NOTIFY countChanged)
    Q_PROPERTY(int current READ currentRow NOTIFY currentChanged)
    Q_PROPERTY(int rendered READ renderedCount NOTIFY renderedChanged)
public:
    enum Role { NumberRole = Qt::UserRole + 1, AspectRole, SourceRole };
    explicit ThumbnailController(DocumentPage* page);
    ~ThumbnailController() override;
    QObject* self() { return this; }
    int pageCount() const { return m_n; }
    int currentRow() const { return m_current; }
    int renderedCount() const;                              // thumbnails delivered so far (tests, profiler)
    void detach();                                          // stop serving pictures (before the document is deleted)
    Q_INVOKABLE void activate(int row);                     // a click / Enter: jump there and focus the page view
    Q_INVOKABLE void step(int delta);                       // keyboard in the list
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : m_n; }
    QVariant data(const QModelIndex& i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
signals:
    void countChanged();
    void currentChanged();
    void renderedChanged();
private:
    void docChanged(const QList<int>& pages);
    void setCurrent(int page);
    DocumentPage* m_page;
    std::shared_ptr<ThumbSource> m_src;
    QString m_key;
    QVector<quint32> m_ver;                                 // per-row picture version (changes when the page changes)
    int m_n = 0, m_current = 0;
    quint32 m_nextVer = 1;
};

/// Bookmarks as a flat, expandable list: rows are the currently visible nodes of the tree.
class OutlineController : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QObject* model READ self CONSTANT)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool empty READ empty NOTIFY loadedChanged)
public:
    enum Role { TitleRole = Qt::UserRole + 1, DepthRole, HasChildrenRole, ExpandedRole, PageRole, UriRole, TipRole };
    explicit OutlineController(DocumentPage* page);
    QObject* self() { return this; }
    bool loaded() const { return m_loaded; }
    bool empty() const { return m_loaded && m_nodes.isEmpty(); }
    Q_INVOKABLE void load();                                // builds the tree (deferred until idle / first show)
    Q_INVOKABLE void activate(int row);
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void expandAll();
    int itemCount() const { return int(m_nodes.size()); }   // all bookmarks, collapsed or not
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_visible.size()); }
    QVariant data(const QModelIndex& i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString titleAt(int row) const;                         // visible row
    int pageAt(int row) const;
signals:
    void loadedChanged();
private:
    struct Node { QString title, uri; int page = -1; int depth = 0; bool hasChildren = false; bool open = false; };
    void flatten(const QVector<OutlineItem>& items, int depth);
    void rebuildVisible();
    DocumentPage* m_page;
    QVector<Node> m_nodes;
    QVector<int> m_visible;                                 // indices into m_nodes
    bool m_loaded = false;
};

/// Search results grouped in page order. The find controller fills it; activating a row asks it to jump there.
class SearchResults : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QObject* model READ self CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int current READ current NOTIFY currentChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { PageRole = Qt::UserRole + 1, BeforeRole, MatchRole, AfterRole, TipRole };
    explicit SearchResults(QObject* parent = nullptr);
    QObject* self() { return this; }
    void clear();
    void addPage(int page, const QVector<view::SearchHit>& hits);   // keeps page order
    void setStatus(const QString& s);
    QString status() const { return m_status; }
    int count() const { return m_total; }
    int current() const { return m_current; }
    QPair<int, int> pageIndexOf(int global) const;                  // (page, index in page)
    int globalIndexOf(int page, int idx) const;
    const view::SearchHit& hit(int global) const;
    QMap<int, QVector<QRectF>> rects() const;
    void setCurrent(int global);
    Q_INVOKABLE void activate(int row) { emit hitActivated(row); }
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_flat.size()); }
    QVariant data(const QModelIndex& i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
signals:
    void hitActivated(int global);
    void statusChanged();
    void currentChanged();
    void countChanged();
private:
    QMap<int, QVector<view::SearchHit>> m_pages;
    QVector<view::SearchHit> m_flat;
    QString m_status;
    int m_total = 0, m_current = -1;
};
} // namespace folio
