// DocView: the document canvas, a Qt Quick item. Pages are laid out in content coordinates (scrollX/scrollY are
// its scroll offsets, driven by QML scroll bars or the wheel) and painted from cached tiles that are rendered on
// worker threads, so scrolling/zooming never waits on MuPDF: a stale or low-resolution image is painted
// immediately and sharpened when the tile arrives.
//
// Overlays (annotation tools, selection, form fields, search hits...) paint and receive input in PAGE SPACE
// (points, origin top-left, y down; see core/pdfdoc.h). The overlay API is the same as in the Widgets port; only
// `contextMenu` changed (see Overlay::contextMenu).
#pragma once
#include "core/pdfdoc.h"
#include <QCache>
#include <QCursor>
#include <QHash>
#include <QPixmap>
#include <QQuickPaintedItem>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <memory>

class QMouseEvent;
class QKeyEvent;

namespace folio {
class DocView;
class ActionList;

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
    /// Right click. To show a menu call `v.showContextMenu(list, viewportPos)` (an ActionList built on the fly) and return true.
    virtual bool contextMenu(DocView&, const PageHit&, const QPointF& viewportPos) { Q_UNUSED(viewportPos) return false; }
    virtual QCursor cursorAt(DocView&, const PageHit&) { return {}; }
    /// Overlays that are "tools" (exclusive) report an id; the view keeps at most one active tool.
    virtual QString toolId() const { return {}; }
signals:
    void updateRequested();
};

class DocView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(double scrollX READ scrollX WRITE setScrollX NOTIFY scrolled)
    Q_PROPERTY(double scrollY READ scrollY WRITE setScrollY NOTIFY scrolled)
    Q_PROPERTY(double contentWidth READ contentWidth NOTIFY layoutChanged)
    Q_PROPERTY(double contentHeight READ contentHeight NOTIFY layoutChanged)
    Q_PROPERTY(int currentPage READ currentPage NOTIFY currentPageChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY layoutChanged)
    Q_PROPERTY(double zoomPercent READ zoomPercent NOTIFY zoomChanged)
    Q_PROPERTY(int viewRotation READ viewRotation WRITE setViewRotation NOTIFY viewRotationChanged)
    Q_PROPERTY(QColor canvasColor READ canvasColor WRITE setCanvasColor NOTIFY canvasColorChanged)
    QML_ELEMENT
public:
    enum class Layout { Continuous, Single, TwoPage };
    enum class FitMode { Custom, Width, Page, Actual };

    explicit DocView(QQuickItem* parent = nullptr);               // QML-instantiable; call setDocument()
    explicit DocView(PdfDoc* doc, QQuickItem* parent = nullptr);
    ~DocView() override;
    void setDocument(PdfDoc* doc);

    PdfDoc* doc() const { return m_doc; }
    QColor canvasColor() const { return m_canvas; }
    void setCanvasColor(const QColor& c) { if (c != m_canvas) { m_canvas = c; update(); emit canvasColorChanged(); } }
    void paint(QPainter* p) override;

    // ---- scrolling (content coordinates, pixels) ----
    double scrollX() const { return m_sx; }
    double scrollY() const { return m_sy; }
    void setScrollX(double v);
    void setScrollY(double v);
    double contentWidth() const { return m_content.width(); }
    double contentHeight() const { return m_content.height(); }
    double maxScrollX() const { return std::max(0.0, m_content.width() - width()); }
    double maxScrollY() const { return std::max(0.0, m_content.height() - height()); }
    QSizeF viewportSize() const { return {width(), height()}; }

    // ---- view state ----
    double zoom() const { return m_zoom; }                 // logical px per point (1.0 = 72 dpi)
    FitMode fitMode() const { return m_fit; }
    Layout layout() const { return m_layout; }
    int currentPage() const { return m_current; }
    bool invertColours() const { return m_invert; }
    void setZoom(double z);                                 // custom zoom, clamped 0.1..8
    void setFitMode(FitMode m);
    void setLayout(Layout l);
    void setInvert(bool on);
    int viewRotation() const { return m_rot; }              // non-destructive display rotation: 0, 90, 180, 270 (clockwise)
    void setViewRotation(int deg);
    Q_INVOKABLE void rotateView(int deltaDeg) { setViewRotation(m_rot + deltaDeg); }
    QSizeF displaySize(int page) const;                     // page size as displayed (swapped at 90/270), points
    int readingTone() const { return m_tone; }              // 0 none, 1 sepia, 2 high contrast (core/view_reading.h)
    void setReadingTone(int tone);
    void zoomBy(double factor, const QPointF* anchorViewport = nullptr);
    double zoomPercent() const { return m_zoom * 100.0 * 72.0 / 96.0; }   // 100% = 96 dpi like other viewers
    Q_INVOKABLE void zoomPercentTo(double percent) { setZoom(percent / 100.0 * 96.0 / 72.0); }
    Q_INVOKABLE void fitWidth() { setFitMode(FitMode::Width); }
    Q_INVOKABLE void fitPage() { setFitMode(FitMode::Page); }
    Q_INVOKABLE void actualSize() { setFitMode(FitMode::Actual); }

    // ---- navigation ----
    Q_INVOKABLE void goToPage(int page, const QPointF& destPage = {-1, -1});
    void ensureVisible(int page, const QRectF& rectPage, int margin = 40);

    // ---- geometry ----
    int pageCount() const;
    QRectF pageRect(int page) const;                       // content (scroll) coordinates
    QRectF pageRectInViewport(int page) const;
    QList<int> visiblePages() const;
    PageHit hitTest(const QPointF& viewportPos, bool clamp = false) const;   // clamp: nearest page when outside
    QPointF toViewport(int page, const QPointF& pt) const;
    QRectF toViewport(int page, const QRectF& r) const;
    double pageScale() const { return m_zoom; }            // viewport px per page-space unit (rotation excluded)

    // ---- overlays & tools ----
    void addOverlay(Overlay* o);
    void removeOverlay(Overlay* o);
    void setTool(Overlay* tool);                           // nullptr = none; tool must also be added as overlay
    Overlay* tool() const { return m_tool; }
    QList<Overlay*> overlays() const { return m_overlays; }
    void showContextMenu(ActionList* menu, const QPointF& viewportPos);   // QML opens it; the view takes ownership of `menu`
    void setCursorShape(const QCursor& c) { setCursor(c); }

    // ---- invalidation ----
    void invalidatePages(const QList<int>& pages);         // empty = everything
    void updatePage(int page);                             // repaint overlays only
    int pendingTiles() const;                              // tiles requested but not delivered (tests/profiler)
    void setSearchHighlights(const QMap<int, QVector<QRectF>>& hits, QPair<int, int> current);   // (page, index in page)

signals:
    void currentPageChanged(int page);
    void zoomChanged(double zoom);
    void layoutChanged();
    void viewChanged();
    void scrolled();
    void canvasColorChanged();
    void viewRotationChanged(int deg);
    void mouseReleased();                                  // after every mouse release (overlays have handled it)
    void tilesIdle();                                      // all visible tiles delivered
    void contextMenuRequested(QObject* menu, const QPointF& viewportPos);

protected:
    void geometryChange(const QRectF& n, const QRectF& o) override;
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void hoverMoveEvent(QHoverEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private slots:
    void onDocChanged(const QList<int>& pages);
    void onTileReady(quint64 gen, int page, qint64 key, const QImage& img);

private:
    friend class TileJob;
    void init();
    void relayout();
    void applyScroll();
    void updateCurrentPage();
    void requestVisibleTiles();
    void requestTile(int page, int tx, int ty, int scaleKey, int priority);
    void requestPreview(int page, int priority);
    void resetTiles();
    double effectiveFit(FitMode m) const;
    QPointF pageToDisplay(int page, const QPointF& pt) const;   // page space (pt) -> displayed page (pt), top-left of the displayed page
    QPointF displayToPage(int page, const QPointF& pt) const;
    QTransform unrotatedToDisplayPx(int page) const;            // unrotated page pixels (at zoom) -> displayed page pixels
    bool dispatch(QMouseEvent* e, int kind);
    double dpr() const;

    PdfDoc* m_doc = nullptr;
    double m_zoom = 1.0;
    double m_sx = 0, m_sy = 0;
    FitMode m_fit = FitMode::Width;
    Layout m_layout = Layout::Continuous;
    bool m_invert = false;
    int m_tone = 0;
    int m_rot = 0;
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
    QColor m_canvas{0xe1, 0xe4, 0xea};
};
} // namespace folio
