// DocView: the document canvas. Pages are laid out in a QAbstractScrollArea and painted from cached tiles that are
// rendered on worker threads, so scrolling/zooming never waits on MuPDF: a stale or low-resolution image is painted
// immediately and sharpened when the tile arrives.
//
// Overlays (annotation tools, selection, form fields, search hits...) paint and receive input in PAGE SPACE
// (points, origin top-left, y down; see core/pdfdoc.h).
#pragma once
#include "core/pdfdoc.h"
#include <QAbstractScrollArea>
#include <QCache>
#include <QHash>
#include <QPixmap>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <memory>

namespace folio {

class DocView;

struct PageHit {
    int page = -1;
    QPointF pt;            // page space
    bool valid() const { return page >= 0; }
};

/// Paints above the page image and may consume mouse/key events. Events arrive top-most (last added) first.
class Overlay : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    /// `p` is already translated/scaled to page space for `page` (1 unit = 1 pt). Called for every visible page.
    virtual void paintPage(QPainter& p, DocView& v, int page) { Q_UNUSED(p) Q_UNUSED(v) Q_UNUSED(page) }
    virtual bool mousePress(DocView&, const PageHit&, QMouseEvent*) { return false; }
    virtual bool mouseMove(DocView&, const PageHit&, QMouseEvent*) { return false; }
    virtual bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) { return false; }
    virtual bool mouseDoubleClick(DocView&, const PageHit&, QMouseEvent*) { return false; }
    virtual bool keyPress(DocView&, QKeyEvent*) { return false; }
    virtual bool contextMenu(DocView&, const PageHit&, QContextMenuEvent*) { return false; }
    virtual QCursor cursorAt(DocView&, const PageHit&) { return {}; }
    /// Overlays that are "tools" (exclusive) report an id; the view keeps at most one active tool.
    virtual QString toolId() const { return {}; }
signals:
    void updateRequested();
};

class DocView : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum class Layout { Continuous, Single, TwoPage };
    enum class FitMode { Custom, Width, Page, Actual };

    explicit DocView(PdfDoc* doc, QWidget* parent = nullptr);
    ~DocView() override;

    PdfDoc* doc() const { return m_doc; }

    // ---- view state ----
    double zoom() const { return m_zoom; }                 // logical px per point (1.0 = 72 dpi)
    FitMode fitMode() const { return m_fit; }
    Layout layout() const { return m_layout; }
    int currentPage() const { return m_current; }
    bool invertColours() const { return m_invert; }
    void setZoom(double z);                                 // custom zoom, clamped 0.1..8 (x 96/72 for percent display)
    void setFitMode(FitMode m);
    void setLayout(Layout l);
    void setInvert(bool on);
    int readingTone() const { return m_tone; }              // 0 none, 1 sepia, 2 high contrast (core/view_reading.h)
    void setReadingTone(int tone);
    void zoomBy(double factor, const QPointF* anchorViewport = nullptr);
    double zoomPercent() const { return m_zoom * 100.0 * 72.0 / 96.0; }   // 100% = 96 dpi like other viewers

    // ---- navigation ----
    void goToPage(int page, const QPointF& destPage = {-1, -1});
    void ensureVisible(int page, const QRectF& rectPage, int margin = 40);

    // ---- geometry ----
    int pageCount() const;
    QRectF pageRect(int page) const;                       // content (scroll) coordinates
    QRectF pageRectInViewport(int page) const;
    QList<int> visiblePages() const;
    PageHit hitTest(const QPoint& viewportPos, bool clamp = false) const;   // clamp: nearest page when outside
    QPointF toViewport(int page, const QPointF& pt) const;
    QRectF toViewport(int page, const QRectF& r) const;
    double pageScale() const { return m_zoom; }            // viewport px per page-space unit (rotation excluded)

    // ---- overlays & tools ----
    void addOverlay(Overlay* o);
    void removeOverlay(Overlay* o);
    void setTool(Overlay* tool);                           // nullptr = none; tool must also be added as overlay
    Overlay* tool() const { return m_tool; }
    QList<Overlay*> overlays() const { return m_overlays; }

    // ---- invalidation ----
    void invalidatePages(const QList<int>& pages);         // empty = everything
    void updatePage(int page);                             // repaint overlays only
    int pendingTiles() const;                              // tiles requested but not delivered (tests/profiler)
    void setSearchHighlights(const QMap<int, QVector<QRectF>>& hits, QPair<int, int> current);   // (page, index in page)

    QSize sizeHint() const override { return {900, 700}; }

signals:
    void currentPageChanged(int page);
    void zoomChanged(double zoom);
    void layoutChanged();
    void viewChanged();
    void tilesIdle();                                      // all visible tiles delivered

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void scrollContentsBy(int dx, int dy) override;
    void leaveEvent(QEvent*) override;

private slots:
    void onDocChanged(const QList<int>& pages);
    void onTileReady(quint64 gen, int page, qint64 key, const QImage& img);

private:
    struct Tile { int page; int tx, ty; int scaleKey; bool inv; quint64 gen; };
    friend class TileJob;
    void relayout();
    void updateScrollBars();
    void updateCurrentPage();
    void requestVisibleTiles();
    void requestTile(int page, int tx, int ty, int scaleKey, int priority);
    void requestPreview(int page, int priority);
    void resetTiles();
    qint64 tileKey(int page, int tx, int ty, int scaleKey) const;
    double effectiveFit(FitMode m) const;
    bool dispatch(QMouseEvent* e, int kind);

    PdfDoc* m_doc;
    double m_zoom = 1.0;
    FitMode m_fit = FitMode::Width;
    Layout m_layout = Layout::Continuous;
    bool m_invert = false;
    int m_tone = 0;
    bool m_navigating = false;                             // goToPage in progress: keep the requested page current
    int m_current = 0;
    QVector<QRectF> m_rects;                               // content coords
    QSizeF m_content;
    QList<Overlay*> m_overlays;
    Overlay* m_tool = nullptr;
    Overlay* m_grab = nullptr;                             // overlay that consumed the press
    QCache<qint64, QPixmap> m_tiles{256 * 1024};           // cost in KB
    QHash<int, QPixmap> m_previews;
    QSet<qint64> m_pending;
    QSet<int> m_pendingPreviews;
    QThreadPool m_pool;
    quint64 m_epoch = 1;                                   // bumps on any change that invalidates cached tiles
    std::shared_ptr<std::atomic<quint64>> m_wantEpoch;
    QMap<int, QVector<QRectF>> m_hits;
    QPair<int, int> m_curHit{-1, -1};
    bool m_inRelayout = false;
    double m_dpr = 1.0;
    int m_tileSize = 512;
    bool m_settled = true;                                 // zoom settled: render at the exact scale
    QTimer* m_settleTimer = nullptr;
    bool m_scrolling = false;
};
} // namespace folio
