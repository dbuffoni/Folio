#include "features/view_sidebar.h"
#include "features/view_links.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

namespace folio {
namespace {
constexpr int kThumbW = 120, kThumbH = 160, kCellW = 148, kCellH = 202;
}

// ------------------------------------------------------------------ thumbnails
class ThumbModel : public QAbstractListModel {
public:
    ThumbModel(DocumentPage* p, ThumbnailPanel* panel) : QAbstractListModel(panel), m_page(p), m_panel(panel) { m_n = p->doc()->pageCount(); }
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : m_n; }
    QVariant data(const QModelIndex& i, int role) const override {
        if (!i.isValid()) return {};
        if (role == Qt::DisplayRole) return i.row() + 1;
        if (role == Qt::ToolTipRole) return QObject::tr("Page %1").arg(i.row() + 1);
        return {};
    }
    void reset() { beginResetModel(); m_n = m_page->doc()->pageCount(); endResetModel(); }
    void touch(int row) { if (row >= 0 && row < m_n) emit dataChanged(index(row), index(row)); }
    int n() const { return m_n; }
private:
    DocumentPage* m_page; ThumbnailPanel* m_panel; int m_n;
};

class ThumbDelegate : public QStyledItemDelegate {
public:
    ThumbDelegate(ThumbnailPanel* p) : QStyledItemDelegate(p), m_p(p) {}
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {kCellW, kCellH}; }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        const bool sel = opt.state & QStyle::State_Selected;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (sel) {
            QColor hl = opt.palette.color(QPalette::Highlight), soft = hl; soft.setAlpha(45);
            p->setBrush(soft); p->setPen(QPen(hl, 2));
            p->drawRoundedRect(QRectF(opt.rect).adjusted(5, 3, -5, -3), 8, 8);
        } else if (opt.state & QStyle::State_MouseOver) {
            QColor h = opt.palette.color(QPalette::WindowText); h.setAlpha(14);
            p->setBrush(h); p->setPen(Qt::NoPen);
            p->drawRoundedRect(QRectF(opt.rect).adjusted(5, 3, -5, -3), 8, 8);
        }
        p->setBrush(Qt::NoBrush);
        QRect box(opt.rect.center().x() - kThumbW / 2, opt.rect.top() + 8, kThumbW, kThumbH);
        const QPixmap* pm = m_p->pixmapFor(idx.row());
        if (pm && !pm->isNull()) {
            QSizeF s = pm->size().scaled(kThumbW, kThumbH, Qt::KeepAspectRatio);
            QRect r(QPoint(box.center().x() - int(s.width()) / 2, box.bottom() - int(s.height())), s.toSize());
            p->setPen(QPen(opt.palette.color(QPalette::Mid), 1));
            p->drawPixmap(r, *pm);
            p->drawRect(r.adjusted(0, 0, -1, -1));
        } else {
            QSizeF ps = m_p->m_page->doc()->pageSize(idx.row());
            QSizeF s = ps.scaled(kThumbW, kThumbH, Qt::KeepAspectRatio);
            QRect r(QPoint(box.center().x() - int(s.width()) / 2, box.bottom() - int(s.height())), s.toSize());
            p->fillRect(r, opt.palette.color(QPalette::Base));
            p->setPen(opt.palette.color(QPalette::Mid)); p->drawRect(r.adjusted(0, 0, -1, -1));
        }
        p->setPen(sel ? opt.palette.color(QPalette::Highlight) : opt.palette.color(QPalette::PlaceholderText));
        QFont nf = opt.font; nf.setBold(sel); p->setFont(nf);
        p->drawText(QRect(opt.rect.left(), box.bottom() + 4, opt.rect.width(), 22), Qt::AlignCenter, QString::number(idx.row() + 1));
        p->restore();
    }
private:
    ThumbnailPanel* m_p;
};

namespace {
class ThumbJob : public QRunnable {
public:
    ThumbJob(QPointer<ThumbnailPanel> panel, PdfDoc* d, quint64 gen, std::shared_ptr<std::atomic<quint64>> epoch, std::shared_ptr<std::atomic<int>> lo, std::shared_ptr<std::atomic<int>> hi, int row)
        : m_panel(panel), m_d(d), m_gen(gen), m_epoch(epoch), m_lo(lo), m_hi(hi), m_row(row) { setAutoDelete(true); }
    void run() override {
        QImage img;
        const bool wanted = m_epoch->load() == m_gen && m_row >= m_lo->load() && m_row <= m_hi->load();
        if (wanted) { try { img = m_d->thumbnail(m_row, 2 * kThumbH); } catch (const std::exception&) {} }
        QPointer<ThumbnailPanel> p = m_panel;
        if (p) QMetaObject::invokeMethod(p.data(), "onThumb", Qt::QueuedConnection, Q_ARG(quint64, m_gen), Q_ARG(int, m_row), Q_ARG(QImage, img));
    }
private:
    QPointer<ThumbnailPanel> m_panel; PdfDoc* m_d; quint64 m_gen; std::shared_ptr<std::atomic<quint64>> m_epoch; std::shared_ptr<std::atomic<int>> m_lo, m_hi; int m_row;
};
}

ThumbnailPanel::ThumbnailPanel(DocumentPage* page) : QListView(page), m_page(page) {
    setObjectName("thumbnails");
    qRegisterMetaType<quint64>("quint64");
    m_epoch = std::make_shared<std::atomic<quint64>>(m_gen);
    m_lo = std::make_shared<std::atomic<int>>(0); m_hi = std::make_shared<std::atomic<int>>(-1);
    m_pool.setMaxThreadCount(2);
    m_model = new ThumbModel(page, this);
    setModel(m_model);
    setItemDelegate(new ThumbDelegate(this));
    setUniformItemSizes(true);
    setViewMode(QListView::ListMode);
    setMovement(QListView::Static);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    setAccessibleName(tr("Page thumbnails"));
    verticalScrollBar()->setSingleStep(40);
    auto go = [this](const QModelIndex& i) {
        if (m_syncing || !i.isValid()) return;
        perf::LatencyMeter::instance().begin("mouse");
        m_page->view()->goToPage(i.row());
    };
    connect(this, &QListView::clicked, this, [this, go](const QModelIndex& i) { go(i); m_page->view()->setFocus(); });
    connect(this, &QListView::activated, this, [this, go](const QModelIndex& i) { go(i); m_page->view()->setFocus(); });
    connect(selectionModel(), &QItemSelectionModel::currentChanged, this, [go](const QModelIndex& c, const QModelIndex&) { go(c); });
    connect(page->view(), &DocView::currentPageChanged, this, &ThumbnailPanel::syncCurrent);
    connect(page->doc(), &PdfDoc::changed, this, &ThumbnailPanel::docChanged);
    syncCurrent(page->view()->currentPage());
}

ThumbnailPanel::~ThumbnailPanel() { m_epoch->store(0); m_pool.clear(); m_pool.waitForDone(); }

int ThumbnailPanel::pageCount() const { return m_model->n(); }
int ThumbnailPanel::currentRow() const { return currentIndex().row(); }

void ThumbnailPanel::syncCurrent(int page) {
    if (page < 0 || page >= m_model->n()) return;
    m_syncing = true;
    setCurrentIndex(m_model->index(page));
    scrollTo(m_model->index(page), QAbstractItemView::EnsureVisible);
    m_syncing = false;
}

void ThumbnailPanel::docChanged(const QList<int>& pages) {
    ++m_gen; m_epoch->store(m_gen);
    m_pending.clear();
    if (pages.isEmpty()) { m_cache.clear(); m_model->reset(); syncCurrent(m_page->view()->currentPage()); }
    else for (int p : pages) { m_cache.remove(p); m_model->touch(p); }
    viewport()->update();
}

void ThumbnailPanel::updateWanted() {
    const QRect vp = viewport()->rect();
    int lo = 0, hi = -1;
    const int n = m_model->n();
    if (n > 0 && isVisible()) {
        const QModelIndex first = indexAt(QPoint(4, 4));
        const int perScreen = std::max(1, vp.height() / kCellH + 2);
        lo = first.isValid() ? first.row() : 0;
        hi = std::min(n - 1, lo + perScreen);
        lo = std::max(0, lo - 1);
    }
    m_lo->store(lo); m_hi->store(hi);
}

const QPixmap* ThumbnailPanel::pixmapFor(int row) {
    updateWanted();
    auto it = m_cache.constFind(row);
    if (it != m_cache.constEnd()) return &*it;
    if (!m_pending.contains(row)) {
        m_pending.insert(row);
        m_pool.start(new ThumbJob(this, m_page->doc(), m_gen, m_epoch, m_lo, m_hi, row), 10000 - std::abs(row - m_page->view()->currentPage()));
    }
    return nullptr;
}

void ThumbnailPanel::onThumb(quint64 gen, int row, const QImage& img) {
    if (gen != m_gen) return;
    m_pending.remove(row);
    if (img.isNull()) return;                      // not wanted any more: requested again if it becomes visible
    if (m_cache.size() > 600) m_cache.clear();
    m_cache.insert(row, QPixmap::fromImage(img));
    ++m_rendered;
    update(m_model->index(row));
}

void ThumbnailPanel::scrollContentsBy(int dx, int dy) { QListView::scrollContentsBy(dx, dy); updateWanted(); }
void ThumbnailPanel::resizeEvent(QResizeEvent* e) { QListView::resizeEvent(e); updateWanted(); }

// ------------------------------------------------------------------ outline
OutlinePanel::OutlinePanel(DocumentPage* page) : m_page(page) {
    setObjectName("outline");
    m_tree = new QTreeWidget;
    m_tree->setHeaderHidden(true);
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setUniformRowHeights(true);
    m_tree->setAccessibleName(tr("Bookmarks"));
    m_empty = new QLabel(tr("This document has no bookmarks."));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    addWidget(m_tree); addWidget(m_empty);
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it) { activate(it); });
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* it) { activate(it); });
    connect(page->doc(), &PdfDoc::changed, this, [this](const QList<int>& pages) { if (pages.isEmpty() && m_loaded) { m_loaded = false; QTimer::singleShot(0, this, &OutlinePanel::load); } });
    QTimer::singleShot(0, this, &OutlinePanel::load);   // after the document is on screen, never inside open
}

void OutlinePanel::load() {
    if (m_loaded) return;
    m_loaded = true;
    m_tree->clear();
    QVector<OutlineItem> items;
    try { items = m_page->doc()->outline(); } catch (const std::exception&) {}
    build(items, nullptr);
    setCurrentWidget(m_tree->topLevelItemCount() ? static_cast<QWidget*>(m_tree) : m_empty);
}

void OutlinePanel::build(const QVector<OutlineItem>& items, QTreeWidgetItem* parent) {
    for (const OutlineItem& o : items) {
        auto* it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
        it->setText(0, o.title.isEmpty() ? tr("(untitled)") : o.title);
        it->setData(0, Qt::UserRole, o.page);
        it->setData(0, Qt::UserRole + 1, o.uri);
        if (o.page >= 0) it->setToolTip(0, tr("Page %1").arg(o.page + 1)); else if (!o.uri.isEmpty()) it->setToolTip(0, o.uri);
        build(o.children, it);
        it->setExpanded(o.open);
    }
}

int OutlinePanel::itemCount() const {
    int n = 0;
    QTreeWidgetItemIterator it(m_tree);
    while (*it) { ++n; ++it; }
    return n;
}

void OutlinePanel::activate(QTreeWidgetItem* it) {
    if (!it) return;
    const int page = it->data(0, Qt::UserRole).toInt();
    const QString uri = it->data(0, Qt::UserRole + 1).toString();
    perf::LatencyMeter::instance().begin("mouse");
    if (page >= 0) { m_page->view()->goToPage(page); m_page->view()->setFocus(); }
    else if (!uri.isEmpty()) links::confirmAndOpen(m_page->view(), uri);
}

// ------------------------------------------------------------------ search results
namespace {
class SnippetDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    // fixed two-line rows: laying out rich text for every item would make a big result list stall the GUI thread
    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex&) const override {
        return {60, opt.fontMetrics.lineSpacing() * 2 + 6};
    }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& i) const override {
        QStyleOptionViewItem o = opt; initStyleOption(&o, i);
        o.text.clear();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
        QTextDocument d; setup(d, opt, i);
        p->save(); p->setClipRect(opt.rect); p->translate(opt.rect.left() + 4, opt.rect.top() + 3);
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.palette.setColor(QPalette::Text, opt.palette.color(QPalette::Text));
        d.documentLayout()->draw(p, ctx);
        p->restore();
    }
private:
    static void setup(QTextDocument& d, const QStyleOptionViewItem& opt, const QModelIndex& i) {
        d.setDefaultFont(opt.font);
        d.setDocumentMargin(0);
        d.setTextWidth(std::max(60, opt.rect.width() - 8));
        d.setHtml(i.data(Qt::UserRole + 5).toString());
    }
};
}

SearchResultsPanel::SearchResultsPanel(QWidget* parent) : QWidget(parent) {
    setObjectName("search-results");
    auto* l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0);
    m_status = new QLabel(tr("Press Ctrl+F to search."));
    m_status->setMargin(6); m_status->setWordWrap(true);
    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setItemDelegate(new SnippetDelegate(m_list));
    m_list->setUniformItemSizes(false);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setWordWrap(true);
    m_list->setAccessibleName(tr("Search results"));
    l->addWidget(m_status); l->addWidget(m_list, 1);
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) { if (!m_setting) emit hitActivated(it->data(Qt::UserRole).toInt()); });
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { if (!m_setting) emit hitActivated(it->data(Qt::UserRole).toInt()); });
}

void SearchResultsPanel::clear() { m_pages.clear(); m_flat.clear(); m_list->clear(); m_total = 0; }
void SearchResultsPanel::setStatus(const QString& s) { m_status->setText(s); }

void SearchResultsPanel::addPage(int page, const QVector<view::SearchHit>& hits) {
    if (hits.isEmpty() || m_pages.contains(page)) return;
    m_pages.insert(page, hits);
    // global index of the first hit of this page = hits on earlier pages
    int first = 0;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd() && it.key() < page; ++it) first += int(it->size());
    m_flat.insert(first, hits.size(), view::SearchHit());
    for (int i = 0; i < hits.size(); ++i) m_flat[first + i] = hits[i];
    QSignalBlocker b(m_list);
    for (int i = 0; i < hits.size(); ++i) {
        const auto& h = hits[i];
        auto* it = new QListWidgetItem;
        it->setData(Qt::UserRole + 5, QStringLiteral("<span style='color:gray'>%1</span>&nbsp; %2<b>%3</b>%4").arg(tr("p. %1").arg(page + 1), h.before.toHtmlEscaped().replace(' ', "&nbsp;"), h.match.toHtmlEscaped(), h.after.toHtmlEscaped()));
        it->setToolTip(tr("Page %1").arg(page + 1));
        m_list->insertItem(first + i, it);
    }
    m_total += int(hits.size());
    // renumber the global indices of the items that follow
    for (int r = first; r < m_list->count(); ++r) m_list->item(r)->setData(Qt::UserRole, r);
}

QPair<int, int> SearchResultsPanel::pageIndexOf(int global) const {
    if (global < 0 || global >= m_flat.size()) return {-1, -1};
    int base = 0;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) { if (global < base + it->size()) return {it.key(), global - base}; base += int(it->size()); }
    return {-1, -1};
}
int SearchResultsPanel::globalIndexOf(int page, int idx) const {
    int base = 0;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) { if (it.key() == page) return base + idx; base += int(it->size()); }
    return -1;
}
const view::SearchHit& SearchResultsPanel::hit(int global) const { static const view::SearchHit none; return global >= 0 && global < m_flat.size() ? m_flat[global] : none; }
QMap<int, QVector<QRectF>> SearchResultsPanel::rects() const {
    QMap<int, QVector<QRectF>> out;
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) { QVector<QRectF> r; for (const auto& h : *it) r << h.rect; out.insert(it.key(), r); }
    return out;
}
void SearchResultsPanel::setCurrent(int global) {
    m_setting = true;
    m_list->setCurrentRow(global);
    if (global >= 0) m_list->scrollToItem(m_list->item(global));
    m_setting = false;
}

// ------------------------------------------------------------------ feature
class ViewSidebar : public Feature {
public:
    const char* id() const override { return "view-sidebar"; }
    void documentOpened(DocumentPage& p) override {
        auto* thumbs = new ThumbnailPanel(&p);
        p.addSidebarTab("thumbs", thumbs, icons::get("files"), QObject::tr("Page thumbnails"));
        auto* outline = new OutlinePanel(&p);
        p.addSidebarTab("outline", outline, icons::get("list-tree"), QObject::tr("Outline"));
        auto* results = new SearchResultsPanel;
        p.addSidebarTab("search", results, icons::get("search"), QObject::tr("Search results"));
        p.showSidebarTab("thumbs");
    }
};
FOLIO_FEATURE(ViewSidebar)
} // namespace folio
