#include "features/view_sidebar.h"
#include "features/view_links.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QHash>
#include <QMutex>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QTimer>

namespace folio {
namespace {
constexpr int kThumbMaxSide = 320;      // rendered size (2x the 160 px cell)
}

// ------------------------------------------------------------------ thumbnail provider
/// What the image loader thread needs to render a page of one document. `doc` is cleared (under the mutex) when
/// the controller goes away, so a request that arrives late simply yields an empty image.
struct ThumbSource {
    QMutex mutex;
    PdfDoc* doc = nullptr;
    std::atomic<int> rendered{0};
};

namespace {
QMutex g_regMutex;
QHash<QString, std::shared_ptr<ThumbSource>>& registry() { static QHash<QString, std::shared_ptr<ThumbSource>> r; return r; }

/// image://thumb/<document key>/<version>/<row>
class ThumbProvider : public QQuickImageProvider {
public:
    ThumbProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString& id, QSize* size, const QSize&) override {
        const QStringList parts = id.split('/');
        QImage img;
        if (parts.size() >= 3) {
            std::shared_ptr<ThumbSource> src;
            { QMutexLocker l(&g_regMutex); src = registry().value(parts[0]); }
            const int row = parts[2].toInt();
            if (src) {
                QMutexLocker l(&src->mutex);
                if (src->doc && row >= 0 && row < src->doc->pageCount()) {
                    try { img = src->doc->thumbnail(row, kThumbMaxSide); } catch (const std::exception&) {}
                    if (!img.isNull()) ++src->rendered;
                }
            }
        }
        if (size) *size = img.size();
        return img;
    }
};
}

// ------------------------------------------------------------------ thumbnails
ThumbnailController::ThumbnailController(DocumentPage* page) : QAbstractListModel(page), m_page(page) {
    setObjectName("thumbnails");
    m_src = std::make_shared<ThumbSource>();
    m_src->doc = page->doc();
    static std::atomic<int> counter{0};
    m_key = QStringLiteral("d%1").arg(++counter);
    { QMutexLocker l(&g_regMutex); registry().insert(m_key, m_src); }
    m_n = page->doc()->pageCount();
    m_ver.fill(m_nextVer++, m_n);
    connect(page->view(), &DocView::currentPageChanged, this, &ThumbnailController::setCurrent);
    connect(page->doc(), &PdfDoc::changed, this, &ThumbnailController::docChanged);
    m_current = page->view()->currentPage();
}

ThumbnailController::~ThumbnailController() { detach(); }

void ThumbnailController::detach() {
    { QMutexLocker l(&g_regMutex); registry().remove(m_key); }
    QMutexLocker l(&m_src->mutex);       // waits for a render in flight; later requests see no document
    m_src->doc = nullptr;
}

int ThumbnailController::renderedCount() const { return m_src->rendered.load(); }

QHash<int, QByteArray> ThumbnailController::roleNames() const {
    return {{NumberRole, "number"}, {AspectRole, "aspect"}, {SourceRole, "source"}};
}

QVariant ThumbnailController::data(const QModelIndex& i, int role) const {
    if (!i.isValid() || i.row() >= m_n) return {};
    switch (role) {
    case NumberRole: return i.row() + 1;
    case Qt::ToolTipRole: return tr("Page %1").arg(i.row() + 1);
    case AspectRole: {                                  // height / width of the page as displayed
        const QSizeF s = m_page->doc()->pageSize(i.row());
        return s.width() > 0 ? s.height() / s.width() : 1.414;
    }
    case SourceRole: return QStringLiteral("image://thumb/%1/%2/%3").arg(m_key).arg(m_ver.value(i.row())).arg(i.row());
    }
    return {};
}

void ThumbnailController::setCurrent(int page) {
    if (page < 0 || page >= m_n || page == m_current) return;
    m_current = page;
    emit currentChanged();
}

void ThumbnailController::activate(int row) {
    if (row < 0 || row >= m_n) return;
    perf::LatencyMeter::instance().begin("mouse");
    m_page->view()->goToPage(row);
    m_page->view()->forceActiveFocus();
}

void ThumbnailController::step(int delta) {
    const int r = std::clamp(m_current + delta, 0, std::max(0, m_n - 1));
    if (r == m_current) return;
    perf::LatencyMeter::instance().begin("key");
    m_page->view()->goToPage(r);
}

void ThumbnailController::docChanged(const QList<int>& pages) {
    if (pages.isEmpty()) {
        beginResetModel();
        m_n = m_page->doc()->pageCount();
        m_ver.fill(m_nextVer++, m_n);
        endResetModel();
        emit countChanged();
        m_current = std::clamp(m_page->view()->currentPage(), 0, std::max(0, m_n - 1));
        emit currentChanged();
    } else {
        for (int p : pages) if (p >= 0 && p < m_n) { m_ver[p] = m_nextVer++; emit dataChanged(index(p), index(p)); }
    }
}

// ------------------------------------------------------------------ outline
OutlineController::OutlineController(DocumentPage* page) : QAbstractListModel(page), m_page(page) {
    setObjectName("outline");
    connect(page->doc(), &PdfDoc::changed, this, [this](const QList<int>& pages) {
        if (pages.isEmpty() && m_loaded) { m_loaded = false; QTimer::singleShot(0, this, &OutlineController::load); }
    });
    QTimer::singleShot(0, this, &OutlineController::load);   // after the document is on screen, never inside open
}

QHash<int, QByteArray> OutlineController::roleNames() const {
    return {{TitleRole, "title"}, {DepthRole, "depth"}, {HasChildrenRole, "hasChildren"}, {ExpandedRole, "expanded"},
            {PageRole, "page"}, {UriRole, "uri"}, {TipRole, "tip"}};
}

void OutlineController::load() {
    if (m_loaded) return;
    QVector<OutlineItem> items;
    try { items = m_page->doc()->outline(); } catch (const std::exception&) {}
    beginResetModel();
    m_nodes.clear();
    flatten(items, 0);
    rebuildVisible();
    m_loaded = true;
    endResetModel();
    emit loadedChanged();
}

void OutlineController::flatten(const QVector<OutlineItem>& items, int depth) {
    for (const OutlineItem& o : items) {
        Node n;
        n.title = o.title.isEmpty() ? tr("(untitled)") : o.title;
        n.page = o.page; n.uri = o.uri; n.depth = depth; n.hasChildren = !o.children.isEmpty(); n.open = o.open;
        m_nodes.append(n);
        flatten(o.children, depth + 1);
    }
}

void OutlineController::rebuildVisible() {
    m_visible.clear();
    int hideBelow = -1;                                 // depth of the closest closed ancestor, -1 = none
    for (int i = 0; i < m_nodes.size(); ++i) {
        const Node& n = m_nodes[i];
        if (hideBelow >= 0 && n.depth > hideBelow) continue;
        hideBelow = -1;
        m_visible.append(i);
        if (n.hasChildren && !n.open) hideBelow = n.depth;
    }
}

QVariant OutlineController::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_visible.size()) return {};
    const Node& n = m_nodes[m_visible[idx.row()]];
    switch (role) {
    case Qt::DisplayRole: case TitleRole: return n.title;
    case DepthRole: return n.depth;
    case HasChildrenRole: return n.hasChildren;
    case ExpandedRole: return n.open;
    case PageRole: return n.page;
    case UriRole: return n.uri;
    case Qt::ToolTipRole: case TipRole: return n.page >= 0 ? tr("Page %1").arg(n.page + 1) : n.uri;
    }
    return {};
}

QString OutlineController::titleAt(int row) const { return row >= 0 && row < m_visible.size() ? m_nodes[m_visible[row]].title : QString(); }
int OutlineController::pageAt(int row) const { return row >= 0 && row < m_visible.size() ? m_nodes[m_visible[row]].page : -1; }

void OutlineController::toggle(int row) {
    if (row < 0 || row >= m_visible.size()) return;
    const int ni = m_visible[row];
    Node& n = m_nodes[ni];
    if (!n.hasChildren) return;
    if (n.open) {                                       // collapse: drop the visible rows below it
        int last = row;
        while (last + 1 < m_visible.size() && m_nodes[m_visible[last + 1]].depth > n.depth) ++last;
        n.open = false;
        if (last > row) { beginRemoveRows({}, row + 1, last); m_visible.remove(row + 1, last - row); endRemoveRows(); }
    } else {                                            // expand: show the descendants whose ancestors are all open
        n.open = true;
        QVector<int> add;
        int hideBelow = -1;
        for (int j = ni + 1; j < m_nodes.size() && m_nodes[j].depth > n.depth; ++j) {
            const Node& c = m_nodes[j];
            if (hideBelow >= 0 && c.depth > hideBelow) continue;
            hideBelow = -1;
            add.append(j);
            if (c.hasChildren && !c.open) hideBelow = c.depth;
        }
        if (!add.isEmpty()) {
            beginInsertRows({}, row + 1, row + int(add.size()));
            for (int k = 0; k < add.size(); ++k) m_visible.insert(row + 1 + k, add[k]);
            endInsertRows();
        }
    }
    emit dataChanged(index(row), index(row), {ExpandedRole});
}

void OutlineController::expandAll() {
    beginResetModel();
    for (Node& n : m_nodes) if (n.hasChildren) n.open = true;
    rebuildVisible();
    endResetModel();
}

void OutlineController::activate(int row) {
    if (row < 0 || row >= m_visible.size()) return;
    const Node& n = m_nodes[m_visible[row]];
    perf::LatencyMeter::instance().begin("mouse");
    if (n.page >= 0) { m_page->view()->goToPage(n.page); m_page->view()->forceActiveFocus(); }
    else if (!n.uri.isEmpty()) {
        const QString uri = n.uri;
        QPointer<DocumentPage> pg = m_page;
        QTimer::singleShot(0, this, [pg, uri] { if (pg) links::confirmAndOpen(pg->window(), uri); });   // never inside the click
    }
}

// ------------------------------------------------------------------ search results
SearchResults::SearchResults(QObject* parent) : QAbstractListModel(parent) {
    setObjectName("search-results");
    m_status = tr("Press Ctrl+F to search.");
}

QHash<int, QByteArray> SearchResults::roleNames() const {
    return {{PageRole, "page"}, {BeforeRole, "before"}, {MatchRole, "match"}, {AfterRole, "after"}, {TipRole, "tip"}};
}

QVariant SearchResults::data(const QModelIndex& i, int role) const {
    if (!i.isValid() || i.row() >= m_flat.size()) return {};
    const auto& h = m_flat[i.row()];
    switch (role) {
    case PageRole: return h.page + 1;
    case BeforeRole: return h.before;
    case MatchRole: return h.match;
    case AfterRole: return h.after;
    case Qt::ToolTipRole: case TipRole: return tr("Page %1").arg(h.page + 1);
    }
    return {};
}

void SearchResults::clear() {
    beginResetModel();
    m_pages.clear(); m_flat.clear(); m_total = 0; m_current = -1;
    endResetModel();
    emit countChanged();
    emit currentChanged();
}

void SearchResults::setStatus(const QString& s) { if (s != m_status) { m_status = s; emit statusChanged(); } }

void SearchResults::addPage(int page, const QVector<view::SearchHit>& hits) {
    if (hits.isEmpty() || m_pages.contains(page)) return;
    m_pages.insert(page, hits);
    int first = 0;                                      // global index of this page's first hit = hits on earlier pages
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd() && it.key() < page; ++it) first += int(it->size());
    beginInsertRows({}, first, first + int(hits.size()) - 1);
    m_flat.insert(first, hits.size(), view::SearchHit());
    for (int i = 0; i < hits.size(); ++i) m_flat[first + i] = hits[i];
    m_total += int(hits.size());
    endInsertRows();
    emit countChanged();
}

QPair<int, int> SearchResults::pageIndexOf(int global) const {
    if (global < 0 || global >= m_flat.size()) return {-1, -1};
    int base = 0;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) { if (global < base + it->size()) return {it.key(), global - base}; base += int(it->size()); }
    return {-1, -1};
}
int SearchResults::globalIndexOf(int page, int idx) const {
    int base = 0;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) { if (it.key() == page) return base + idx; base += int(it->size()); }
    return -1;
}
const view::SearchHit& SearchResults::hit(int global) const { static const view::SearchHit none; return global >= 0 && global < m_flat.size() ? m_flat[global] : none; }
QMap<int, QVector<QRectF>> SearchResults::rects() const {
    QMap<int, QVector<QRectF>> out;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) { QVector<QRectF> r; for (const auto& h : *it) r << h.rect; out.insert(it.key(), r); }
    return out;
}
void SearchResults::setCurrent(int global) { if (global != m_current) { m_current = global; emit currentChanged(); } }

// ------------------------------------------------------------------ feature
class ViewSidebar : public Feature {
public:
    const char* id() const override { return "view-sidebar"; }
    void install(MainWindow& w) override { w.engine()->addImageProvider(QStringLiteral("thumb"), new ThumbProvider); }
    void documentOpened(DocumentPage& p) override {
        auto* thumbs = new ThumbnailController(&p);
        p.addSidebarTab("thumbs", QObject::tr("Page thumbnails"), "files", qmlUrl("view/ViewThumbPanel"), thumbs);
        auto* outline = new OutlineController(&p);
        p.addSidebarTab("outline", QObject::tr("Outline"), "list-tree", qmlUrl("view/ViewOutlinePanel"), outline);
        auto* results = new SearchResults(&p);
        p.addSidebarTab("search", QObject::tr("Search results"), "search", qmlUrl("view/ViewSearchPanel"), results);
        p.showSidebarTab("thumbs");
    }
    void documentClosing(DocumentPage& p) override {
        if (auto* t = qobject_cast<ThumbnailController*>(p.sidebarController("thumbs"))) t->detach();
    }
};
FOLIO_FEATURE(ViewSidebar)
} // namespace folio
