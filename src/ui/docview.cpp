#include "ui/docview.h"
#include "ui/perf.h"
#include "ui/actionlist.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QDebug>
#include <QQuickWindow>
#include <QWheelEvent>
#include <cmath>

namespace folio {
namespace {
constexpr double kGap = 12, kMargin = 16, kMinZoom = 0.1, kMaxZoom = 8.0;

qint64 mkKey(int page, int tx, int ty, int scaleKey, bool inv) {
    return (qint64(page) << 38) | (qint64(scaleKey & 0xFFFFF) << 18) | (qint64(tx & 0x1FF) << 9) | qint64(ty & 0x1FF) | (inv ? (qint64(1) << 37) : 0);
}
int keyPage(qint64 k) { return int(k >> 38); }
} // namespace

// ---------------------------------------------------------------- render job
class TileJob : public QRunnable {
public:
    TileJob(QPointer<DocView> v, PdfDoc* d, quint64 gen, std::shared_ptr<std::atomic<quint64>> want, int page, qint64 key,
            double scale, QRect dev, bool inv, bool preview, int tone = 0)
        : m_v(v), m_d(d), m_gen(gen), m_want(want), m_page(page), m_key(key), m_scale(scale), m_dev(dev), m_inv(inv), m_preview(preview), m_tone(tone) { setAutoDelete(true); }
    void run() override {
        QImage img;
        if (m_want->load() == m_gen) {
            try {
                RenderOptions o; o.scale = m_scale; o.devRect = m_dev; o.invert = m_inv; o.tone = m_tone;
                if (m_preview) { const QSizeF ps = m_d->pageSize(m_page); o.scale = m_scale / std::max(ps.width(), ps.height()); o.devRect = QRect(); }   // low-res placeholder in the same reading mode
                img = m_d->render(m_page, o);
            } catch (const std::exception&) { img = QImage(); }
        }
        QPointer<DocView> v = m_v;
        if (!v) return;
        QMetaObject::invokeMethod(v.data(), "onTileReady", Qt::QueuedConnection, Q_ARG(quint64, m_gen), Q_ARG(int, m_preview ? -1 - m_page : m_page), Q_ARG(qint64, m_key), Q_ARG(QImage, img));
    }
private:
    QPointer<DocView> m_v; PdfDoc* m_d; quint64 m_gen; std::shared_ptr<std::atomic<quint64>> m_want;
    int m_page; qint64 m_key; double m_scale; QRect m_dev; bool m_inv, m_preview; int m_tone;
};

// ---------------------------------------------------------------- view
DocView::DocView(QQuickItem* parent) : QQuickPaintedItem(parent) { init(); }
DocView::DocView(PdfDoc* doc, QQuickItem* parent) : QQuickPaintedItem(parent) { init(); setDocument(doc); }

void DocView::init() {
    qRegisterMetaType<quint64>("quint64");
    qRegisterMetaType<qint64>("qint64");
    setFlag(ItemHasContents, true);
    setFlag(ItemAcceptsInputMethod, false);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    setOpaquePainting(true);
    setClip(true);
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
    setPerformanceHint(QQuickPaintedItem::FastFBOResizing, true);
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() - 1, 2, 4));
    m_wantEpoch = std::make_shared<std::atomic<quint64>>(m_epoch);
    m_settleTimer = new QTimer(this);
    m_settleTimer->setSingleShot(true);
    m_settleTimer->setInterval(140);
    connect(m_settleTimer, &QTimer::timeout, this, [this] { m_settled = true; requestVisibleTiles(); update(); });
}

void DocView::setDocument(PdfDoc* doc) {
    if (m_doc == doc) return;
    m_doc = doc;
    if (!doc) return;
    connect(doc, &PdfDoc::changed, this, &DocView::onDocChanged);
    relayout();
}

double DocView::dpr() const { return window() ? window()->effectiveDevicePixelRatio() : 1.0; }

DocView::~DocView() { m_wantEpoch->store(0); m_pool.clear(); m_pool.waitForDone(); }

int DocView::pageCount() const { return m_rects.size(); }

QSizeF DocView::displaySize(int page) const {
    const QSizeF s = m_doc->pageSize(page);
    return (m_rot == 90 || m_rot == 270) ? QSizeF(s.height(), s.width()) : s;
}
QPointF DocView::pageToDisplay(int page, const QPointF& pt) const {
    if (m_rot == 0 || page < 0 || page >= m_rects.size()) return pt;
    const QSizeF s = m_doc->pageSize(page);
    switch (m_rot) { case 90: return {s.height() - pt.y(), pt.x()}; case 180: return {s.width() - pt.x(), s.height() - pt.y()}; default: return {pt.y(), s.width() - pt.x()}; }
}
QPointF DocView::displayToPage(int page, const QPointF& d) const {
    if (m_rot == 0 || page < 0 || page >= m_rects.size()) return d;
    const QSizeF s = m_doc->pageSize(page);
    switch (m_rot) { case 90: return {d.y(), s.height() - d.x()}; case 180: return {s.width() - d.x(), s.height() - d.y()}; default: return {s.width() - d.y(), d.x()}; }
}
QTransform DocView::unrotatedToDisplayPx(int page) const {
    const QSizeF s = m_doc->pageSize(page) * m_zoom;
    switch (m_rot) {
    case 90: return QTransform(0, 1, -1, 0, s.height(), 0);       // (x,y) -> (H - y, x)
    case 180: return QTransform(-1, 0, 0, -1, s.width(), s.height());
    case 270: return QTransform(0, -1, 1, 0, 0, s.width());       // (x,y) -> (y, W - x)
    default: return QTransform();
    }
}
void DocView::setViewRotation(int deg) {
    deg = ((deg % 360) + 360) % 360;
    deg -= deg % 90;
    if (deg == m_rot) return;
    m_rot = deg;
    relayout();
    resetTiles();
    emit viewRotationChanged(m_rot);
    emit viewChanged();
}

double DocView::effectiveFit(FitMode m) const {
    const int n = m_doc ? m_doc->pageCount() : 0;
    if (n == 0) return 1.0;
    const double vw = width() - 2 * kMargin, vh = height() - 2 * kMargin;
    if (m == FitMode::Actual) return 96.0 / 72.0;
    if (m == FitMode::Page) {
        QSizeF s = displaySize(std::clamp(m_current, 0, n - 1));
        double w = m_layout == Layout::TwoPage ? s.width() * 2 + kGap : s.width();
        return std::clamp(std::min(vw / w, vh / s.height()), kMinZoom, kMaxZoom);
    }
    double maxW = 1;
    int lo = 0, hi = n;
    if (n > 400) { lo = std::max(0, m_current - 20); hi = std::min(n, m_current + 20); }   // sizes of far pages are not needed
    for (int i = lo; i < hi; ++i) {
        double w = displaySize(i).width();
        if (m_layout == Layout::TwoPage && i + 1 < n) w += displaySize(i + 1).width() + kGap / std::max(m_zoom, 0.1);
        maxW = std::max(maxW, w);
    }
    return std::clamp(vw / maxW, kMinZoom, kMaxZoom);
}

void DocView::relayout() {
    if (m_inRelayout || !m_doc || width() < 1 || height() < 1) return;
    m_inRelayout = true;
    const int n = m_doc->pageCount();
    // keep the point at the top of the viewport stable across relayouts
    int anchorPage = -1; QPointF anchorPt;
    if (!m_rects.isEmpty()) { PageHit h = hitTest(QPointF(width() / 2, 4), true); anchorPage = h.page; anchorPt = h.pt; }
    double oldZoom = m_zoom;
    if (m_fit != FitMode::Custom) m_zoom = effectiveFit(m_fit);
    m_rects.clear(); m_rects.reserve(n);
    const double vw = width(), vh = height();
    double y = kMargin, maxRight = 0;
    if (m_layout == Layout::TwoPage) {
        for (int i = 0; i < n; i += 2) {
            QSizeF a = displaySize(i) * m_zoom;
            QSizeF b = i + 1 < n ? displaySize(i + 1) * m_zoom : QSizeF();
            double rowW = a.width() + (i + 1 < n ? kGap + b.width() : 0), rowH = std::max(a.height(), b.height());
            double x0 = std::max(kMargin, (vw - rowW) / 2);
            m_rects.push_back(QRectF(QPointF(x0, y), a));
            if (i + 1 < n) m_rects.push_back(QRectF(QPointF(x0 + a.width() + kGap, y), b));
            maxRight = std::max(maxRight, x0 + rowW + kMargin);
            y += rowH + kGap;
        }
    } else {
        for (int i = 0; i < n; ++i) {
            QSizeF s = displaySize(i) * m_zoom;
            double x0 = std::max(kMargin, (vw - s.width()) / 2);
            if (m_layout == Layout::Single) {
                double cellH = std::max(vh, s.height() + 2 * kMargin);
                m_rects.push_back(QRectF(QPointF(x0, y - kMargin + (cellH - s.height()) / 2), s));
                y += cellH;
            } else {
                m_rects.push_back(QRectF(QPointF(x0, y), s));
                y += s.height() + kGap;
            }
            maxRight = std::max(maxRight, x0 + s.width() + kMargin);
        }
    }
    m_content = QSizeF(std::max(maxRight, vw), y + (m_layout == Layout::Single ? 0 : kMargin - kGap));
    m_sx = std::clamp(m_sx, 0.0, maxScrollX());
    m_sy = std::clamp(m_sy, 0.0, maxScrollY());
    if (anchorPage >= 0 && anchorPage < m_rects.size()) {
        QPointF c = m_rects[anchorPage].topLeft() + anchorPt * m_zoom;
        m_sy = std::clamp(std::floor(c.y() - 4), 0.0, maxScrollY());
    }
    m_inRelayout = false;
    if (std::abs(m_zoom - oldZoom) > 1e-9) {
        m_settled = false; m_settleTimer->start();
        emit zoomChanged(m_zoom);
    }
    updateCurrentPage();
    requestVisibleTiles();
    update();
    emit layoutChanged();
    emit scrolled();
}

void DocView::geometryChange(const QRectF& n, const QRectF& o) {
    QQuickPaintedItem::geometryChange(n, o);
    if (n.size() != o.size()) relayout();
}

void DocView::applyScroll() {
    perf::LatencyMeter::instance().begin("scroll");
    updateCurrentPage();
    requestVisibleTiles();
    update();
    emit scrolled();
    emit viewChanged();
}
void DocView::setScrollX(double v) { v = std::clamp(std::round(v), 0.0, maxScrollX()); if (v == m_sx) return; m_sx = v; applyScroll(); }
void DocView::setScrollY(double v) { v = std::clamp(std::round(v), 0.0, maxScrollY()); if (v == m_sy) return; m_sy = v; applyScroll(); }

QRectF DocView::pageRect(int page) const { return page >= 0 && page < m_rects.size() ? m_rects[page] : QRectF(); }
QRectF DocView::pageRectInViewport(int page) const { return pageRect(page).translated(-m_sx, -m_sy); }

QList<int> DocView::visiblePages() const {
    QList<int> out;
    if (m_rects.isEmpty()) return out;
    const double top = m_sy, bottom = top + height();
    auto it = std::lower_bound(m_rects.begin(), m_rects.end(), top, [](const QRectF& r, double y) { return r.bottom() < y; });
    for (int i = int(it - m_rects.begin()); i < m_rects.size() && m_rects[i].top() <= bottom; ++i) out << i;
    return out;
}

PageHit DocView::hitTest(const QPointF& vp, bool clamp) const {
    PageHit h;
    if (m_rects.isEmpty()) return h;
    QPointF c(vp.x() + m_sx, vp.y() + m_sy);
    auto it = std::lower_bound(m_rects.begin(), m_rects.end(), c.y(), [](const QRectF& r, double y) { return r.bottom() < y; });
    int best = -1; double bestD = 1e18;
    for (int i = int(it - m_rects.begin()); i < m_rects.size() && (i == it - m_rects.begin() || m_rects[i].top() <= c.y() + 1e-6 || clamp); ++i) {
        const QRectF& r = m_rects[i];
        if (r.contains(c)) { best = i; break; }
        double dx = c.x() < r.left() ? r.left() - c.x() : (c.x() > r.right() ? c.x() - r.right() : 0);
        double dy = c.y() < r.top() ? r.top() - c.y() : (c.y() > r.bottom() ? c.y() - r.bottom() : 0);
        double d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = i; }
        if (r.top() > c.y() + 400) break;
    }
    if (best < 0) return h;
    if (!clamp && !m_rects[best].contains(c)) return h;
    h.page = best;
    h.pt = displayToPage(best, (c - m_rects[best].topLeft()) / m_zoom);
    return h;
}

QPointF DocView::toViewport(int page, const QPointF& pt) const { return pageRectInViewport(page).topLeft() + pageToDisplay(page, pt) * m_zoom; }
QRectF DocView::toViewport(int page, const QRectF& r) const {
    if (m_rot == 0) return QRectF(toViewport(page, r.topLeft()), r.size() * m_zoom);
    return QRectF(toViewport(page, r.topLeft()), toViewport(page, r.bottomRight())).normalized();
}

void DocView::updateCurrentPage() {
    if (m_rects.isEmpty() || m_navigating) return;
    PageHit h = hitTest(QPointF(width() / 2, height() / 3), true);
    if (h.page >= 0 && h.page != m_current) { m_current = h.page; emit currentPageChanged(m_current); }
}

// ---------------------------------------------------------------- zoom / layout / nav
void DocView::setZoom(double z) {
    double nz = std::clamp(z, kMinZoom, kMaxZoom);
    m_fit = FitMode::Custom;
    if (std::abs(nz - m_zoom) < 1e-9) return;
    zoomBy(nz / m_zoom);
}
void DocView::setFitMode(FitMode m) { m_fit = m; perf::LatencyMeter::instance().begin("zoom"); relayout(); emit zoomChanged(m_zoom); }
void DocView::setLayout(Layout l) { if (l == m_layout) return; m_layout = l; relayout(); goToPage(m_current); }
void DocView::resetTiles() { ++m_epoch; m_wantEpoch->store(m_epoch); m_tiles.clear(); m_previews.clear(); m_pending.clear(); m_pendingPreviews.clear(); requestVisibleTiles(); update(); }
void DocView::setInvert(bool on) { if (on == m_invert) return; m_invert = on; resetTiles(); }
void DocView::setReadingTone(int tone) { if (tone == m_tone) return; m_tone = tone; resetTiles(); }

void DocView::zoomBy(double factor, const QPointF* anchor) {
    QPointF a = anchor ? *anchor : QPointF(width() / 2, height() / 2);
    PageHit h = hitTest(a, true);
    double nz = std::clamp(m_zoom * factor, kMinZoom, kMaxZoom);
    if (std::abs(nz - m_zoom) < 1e-9) return;
    m_fit = FitMode::Custom;
    m_zoom = nz;
    perf::LatencyMeter::instance().begin("zoom");
    const double saved = m_zoom;
    relayout();
    m_zoom = saved;
    if (h.page >= 0 && h.page < m_rects.size()) {
        QPointF c = m_rects[h.page].topLeft() + h.pt * m_zoom;
        m_sx = std::clamp(std::floor(c.x() - a.x()), 0.0, maxScrollX());
        m_sy = std::clamp(std::floor(c.y() - a.y()), 0.0, maxScrollY());
        updateCurrentPage();
        requestVisibleTiles();
        update();
        emit scrolled();
    }
    emit zoomChanged(m_zoom);
}

void DocView::goToPage(int page, const QPointF& dest) {
    if (page < 0 || page >= m_rects.size()) return;
    QRectF r = m_rects[page];
    double y = r.top() - (m_layout == Layout::Single ? 0 : kMargin / 2);
    if (m_layout == Layout::Single) y = r.center().y() - height() / 2.0;
    if (dest.y() >= 0) y = r.top() + pageToDisplay(page, dest).y() * m_zoom - 24;
    m_navigating = true;                                   // the scroll below must not pick a different 'current' page (small pages)
    setScrollY(y);
    m_navigating = false;
    if (m_current != page) { m_current = page; emit currentPageChanged(page); }
}

void DocView::ensureVisible(int page, const QRectF& rp, int margin) {
    if (page < 0 || page >= m_rects.size()) return;
    QRectF r = toViewport(page, rp).translated(m_sx, m_sy);
    if (r.top() - margin < m_sy) setScrollY(r.top() - margin);
    else if (r.bottom() + margin > m_sy + height()) setScrollY(r.bottom() + margin - height());
    if (r.left() - margin < m_sx) setScrollX(r.left() - margin);
    else if (r.right() + margin > m_sx + width()) setScrollX(r.right() + margin - width());
}

// ---------------------------------------------------------------- overlays
void DocView::addOverlay(Overlay* o) {
    if (m_overlays.contains(o)) return;
    m_overlays.append(o);
    connect(o, &Overlay::updateRequested, this, [this] { update(); });
    update();
}
void DocView::removeOverlay(Overlay* o) { m_overlays.removeAll(o); if (m_tool == o) m_tool = nullptr; if (m_grab == o) m_grab = nullptr; update(); }
void DocView::setTool(Overlay* t) {
    if (t && !m_overlays.contains(t)) addOverlay(t);
    m_tool = t;
    setCursor(Qt::ArrowCursor);
    update();
}
void DocView::updatePage(int) { update(); }
void DocView::setSearchHighlights(const QMap<int, QVector<QRectF>>& hits, QPair<int, int> cur) { m_hits = hits; m_curHit = cur; update(); }
void DocView::showContextMenu(ActionList* menu, const QPointF& pos) { menu->setParent(this); emit contextMenuRequested(menu, pos); }

// ---------------------------------------------------------------- tiles
void DocView::invalidatePages(const QList<int>& pages) {
    ++m_epoch; m_wantEpoch->store(m_epoch);
    if (pages.isEmpty()) { m_tiles.clear(); m_previews.clear(); }
    else {
        for (qint64 k : m_tiles.keys()) if (pages.contains(keyPage(k))) m_tiles.remove(k);
        for (int p : pages) m_previews.remove(p);
    }
    m_pending.clear(); m_pendingPreviews.clear();
    requestVisibleTiles();
    update();
}

void DocView::onDocChanged(const QList<int>& pages) {
    // a changed page count (delete, insert, undo of either) always means a new layout, whatever pages the change names
    if (pages.isEmpty() || m_doc->pageCount() != m_rects.size()) {
        const int n = m_doc->pageCount();
        if (m_current >= n) m_current = std::max(0, n - 1);
        // drop every tile first, then lay out: requesting tiles against the old page rectangles would ask for pages that are gone
        ++m_epoch; m_wantEpoch->store(m_epoch);
        m_tiles.clear(); m_previews.clear(); m_pending.clear(); m_pendingPreviews.clear();
        m_rects.resize(std::min(int(m_rects.size()), n));
        relayout();
        update();
    } else {
        invalidatePages(pages);
    }
}

int DocView::pendingTiles() const { return m_pending.size() + m_pendingPreviews.size(); }

static int quantKey(double s, bool exact) {
    if (exact) return int(std::lround(s * 1000.0)) + 100000;
    return int(std::lround(std::log(s) / std::log(1.04))) + 500;
}

void DocView::requestVisibleTiles() {
    if (m_rects.isEmpty() || !m_doc) return;
    m_dpr = dpr();
    const double S = m_zoom * m_dpr;
    const int sk = quantKey(S, m_settled);
    const double R = m_settled ? (sk - 100000) / 1000.0 : std::pow(1.04, sk - 500);
    const double top = m_sy, bottom = top + height();
    const double pre = height() * 0.75;     // prefetch band
    auto it = std::lower_bound(m_rects.begin(), m_rects.end(), top - pre, [](const QRectF& r, double y) { return r.bottom() < y; });
    for (int p = int(it - m_rects.begin()); p < m_rects.size() && m_rects[p].top() <= bottom + pre; ++p) {
        bool vis = m_rects[p].bottom() >= top && m_rects[p].top() <= bottom;
        if (!m_previews.contains(p)) requestPreview(p, vis ? 20 : 8);
        if (!vis && !m_settled) continue;
        QSizeF ps = m_doc->pageSize(p);
        const double pw = ps.width() * R, ph = ps.height() * R;
        const double f = S / R, df = f / m_dpr;          // logical px per device px at scale R
        QRectF r = m_rects[p];
        const QRectF vr = QRectF(m_sx - r.left(), top - r.top(), width(), bottom - top).intersected(QRectF(QPointF(0, 0), r.size()));
        const QRectF u = vr.isEmpty() ? QRectF() : unrotatedToDisplayPx(p).inverted().mapRect(vr);   // visible part in unrotated pixels
        double y0 = std::max(0.0, u.top() / df);
        double y1 = std::min(ph, u.bottom() / df);
        double x0 = std::max(0.0, u.left() / df);
        double x1 = std::min(pw, u.right() / df);
        if (!vis) { y0 = 0; y1 = std::min(ph, 2.0 * m_tileSize); x0 = 0; x1 = std::min(pw, 2.0 * m_tileSize); }
        int tx0 = int(x0 / m_tileSize), tx1 = int(std::max(x0, x1 - 1) / m_tileSize), ty0 = int(y0 / m_tileSize), ty1 = int(std::max(y0, y1 - 1) / m_tileSize);
        for (int ty = ty0; ty <= ty1; ++ty) for (int tx = tx0; tx <= tx1; ++tx) requestTile(p, tx, ty, sk, vis ? 10 : 2);
    }
}

void DocView::requestTile(int page, int tx, int ty, int sk, int prio) {
    qint64 key = mkKey(page, tx, ty, sk, m_invert);
    if (m_tiles.contains(key) || m_pending.contains(key)) return;
    const double R = sk >= 100000 ? (sk - 100000) / 1000.0 : std::pow(1.04, sk - 500);
    QSizeF ps = m_doc->pageSize(page);
    QRect full(0, 0, int(std::ceil(ps.width() * R)), int(std::ceil(ps.height() * R)));
    QRect dev = QRect(tx * m_tileSize, ty * m_tileSize, m_tileSize, m_tileSize).intersected(full);
    if (dev.isEmpty()) return;
    m_pending.insert(key);
    m_pool.start(new TileJob(this, m_doc, m_epoch, m_wantEpoch, page, key, R, dev, m_invert, false, m_tone), prio);
}

void DocView::requestPreview(int page, int prio) {
    if (m_pendingPreviews.contains(page)) return;
    m_pendingPreviews.insert(page);
    m_pool.start(new TileJob(this, m_doc, m_epoch, m_wantEpoch, page, page, 240.0, QRect(), m_invert, true, m_tone), prio);
}

void DocView::onTileReady(quint64 gen, int page, qint64 key, const QImage& img) {
    if (page < 0) {   // preview
        int p = -1 - page;
        m_pendingPreviews.remove(p);
        if (gen != m_epoch || img.isNull()) return;
        if (m_previews.size() > 400) m_previews.clear();
        m_previews.insert(p, QPixmap::fromImage(img));
        if (visiblePages().contains(p)) update();
        return;
    }
    m_pending.remove(key);
    if (gen == m_epoch && !img.isNull()) {
        auto* pm = new QPixmap(QPixmap::fromImage(img));
        m_tiles.insert(key, pm, std::max(1, int(img.sizeInBytes() / 1024)));
        update();
    }
    if (m_pending.isEmpty() && m_pendingPreviews.isEmpty()) emit tilesIdle();
}

// ---------------------------------------------------------------- painting
void DocView::paint(QPainter* p) {
    if (!m_doc) return;
    p->fillRect(QRectF(0, 0, width(), height()), m_canvas);
    const double dp = dpr();
    const double S = m_zoom * dp;
    const int sk = quantKey(S, m_settled);
    const double R = m_settled ? (sk - 100000) / 1000.0 : std::pow(1.04, sk - 500);
    const double f = S / R;
    const double ox = m_sx, oy = m_sy;
    for (int page : visiblePages()) {
        QRectF pr = m_rects[page].translated(-ox, -oy);
        QRectF prAligned = QRectF(pr.topLeft(), pr.size());
        p->setPen(QPen(QColor(0, 0, 0, 40), 1));
        p->setBrush(m_invert ? QColor(30, 30, 30) : (m_tone == 1 ? QColor(244, 232, 206) : QColor(Qt::white)));
        p->drawRect(prAligned.adjusted(-0.5, -0.5, 0.5, 0.5));
        p->save();
        p->setClipRect(prAligned);
        p->translate(pr.topLeft());
        p->setTransform(unrotatedToDisplayPx(page), true);      // from here on: unrotated page pixels at the current zoom
        QSizeF ps = m_doc->pageSize(page);
        auto pv = m_previews.constFind(page);
        if (pv != m_previews.constEnd()) p->drawPixmap(QRectF(QPointF(0, 0), ps * m_zoom), *pv, QRectF(QPointF(0, 0), QSizeF(pv->size())));
        const int tsz = m_tileSize;
        const double pw = ps.width() * R, ph = ps.height() * R;
        const double df = f / dp;
        const QRectF vr = QRectF(0, 0, width(), height()).translated(-pr.left(), -pr.top()).intersected(QRectF(QPointF(0, 0), pr.size()));
        const QRectF u = vr.isEmpty() ? QRectF() : unrotatedToDisplayPx(page).inverted().mapRect(vr);
        double vx0 = std::max(0.0, u.left() / df), vy0 = std::max(0.0, u.top() / df);
        double vx1 = std::min(pw, u.right() / df), vy1 = std::min(ph, u.bottom() / df);
        if (!vr.isEmpty())
        for (int ty = int(vy0 / tsz); ty <= int(std::max(vy0, vy1 - 1) / tsz); ++ty)
            for (int tx = int(vx0 / tsz); tx <= int(std::max(vx0, vx1 - 1) / tsz); ++tx) {
                qint64 key = mkKey(page, tx, ty, sk, m_invert);
                QPixmap* t = m_tiles.object(key);
                if (!t) continue;
                QRectF d2((tx * tsz) * df, (ty * tsz) * df, t->width() * df, t->height() * df);
                p->drawPixmap(d2, *t, QRectF(QPointF(0, 0), QSizeF(t->size())));
            }
        p->scale(m_zoom, m_zoom);                               // from here on: page space (points)
        auto hit = m_hits.constFind(page);
        if (hit != m_hits.constEnd()) {
            for (int i = 0; i < hit->size(); ++i) {
                bool cur = m_curHit.first == page && m_curHit.second == i;
                p->fillRect((*hit)[i], cur ? QColor(255, 140, 0, 130) : QColor(255, 235, 0, 110));
            }
        }
        for (Overlay* o : m_overlays) {
            p->save(); p->setRenderHint(QPainter::Antialiasing);
            o->paintPage(*p, *this, page);
            p->restore();
        }
        p->restore();
    }
    perf::LatencyMeter::instance().done();
}

void DocView::wheelEvent(QWheelEvent* e) {
    if (e->modifiers() & Qt::ControlModifier) {
        double d = e->angleDelta().y() ? e->angleDelta().y() : e->pixelDelta().y();
        QPointF a = e->position();
        zoomBy(std::pow(1.0016, d), &a);
        e->accept();
        return;
    }
    perf::LatencyMeter::instance().begin("scroll");
    const QPoint px = e->pixelDelta(), ang = e->angleDelta();
    double dy = !px.isNull() ? px.y() : ang.y() * 0.4 * 3;
    double dx = !px.isNull() ? px.x() : ang.x() * 0.33 * 3;
    if (e->modifiers() & Qt::ShiftModifier) std::swap(dx, dy);
    setScrollY(m_sy - dy);
    setScrollX(m_sx - dx);
    e->accept();
}

bool DocView::dispatch(QMouseEvent* e, int kind) {
    PageHit h = hitTest(e->position(), m_grab != nullptr);
    QList<Overlay*> order;
    if (m_grab && kind != 0) order << m_grab;
    else { if (m_tool) order << m_tool; for (int i = m_overlays.size() - 1; i >= 0; --i) if (m_overlays[i] != m_tool) order << m_overlays[i]; }
    for (Overlay* o : order) {
        bool used = false;
        switch (kind) {
        case 0: used = o->mousePress(*this, h, e); if (used) m_grab = o; break;
        case 1: used = o->mouseMove(*this, h, e); break;
        case 2: used = o->mouseRelease(*this, h, e); break;
        case 3: used = o->mouseDoubleClick(*this, h, e); break;
        }
        if (used) { update(); return true; }
    }
    return false;
}

void DocView::mousePressEvent(QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    forceActiveFocus();
    if (e->button() == Qt::RightButton) {
        PageHit h = hitTest(e->position());
        for (int i = m_overlays.size() - 1; i >= 0; --i) if (m_overlays[i]->contextMenu(*this, h, e->position())) { e->accept(); update(); return; }
        e->accept();
        return;
    }
    dispatch(e, 0);
    e->accept();
}
void DocView::mouseMoveEvent(QMouseEvent* e) { dispatch(e, 1); }
void DocView::hoverMoveEvent(QHoverEvent* he) {
    perf::LatencyMeter::instance().begin("mouse");
    QMouseEvent e(QEvent::MouseMove, he->position(), he->position(), Qt::NoButton, Qt::NoButton, he->modifiers());
    if (!dispatch(&e, 1)) {
        PageHit h = hitTest(he->position());
        QCursor c = Qt::ArrowCursor;
        for (int i = m_overlays.size() - 1; i >= 0; --i) { QCursor oc = m_overlays[i]->cursorAt(*this, h); if (oc.shape() != Qt::ArrowCursor || !oc.pixmap().isNull()) { c = oc; break; } }
        setCursor(c);
    }
}
void DocView::mouseReleaseEvent(QMouseEvent* e) { dispatch(e, 2); m_grab = nullptr; emit mouseReleased(); }
void DocView::mouseDoubleClickEvent(QMouseEvent* e) { dispatch(e, 3); }

void DocView::keyPressEvent(QKeyEvent* e) {
    perf::LatencyMeter::instance().begin("key");
    for (int i = m_overlays.size() - 1; i >= 0; --i) if (m_overlays[i]->keyPress(*this, e)) { e->accept(); update(); return; }
    const double step = 48, page = height() * 0.9;
    switch (e->key()) {
    case Qt::Key_PageDown: case Qt::Key_PageUp: case Qt::Key_Space: {
        const bool back = e->key() == Qt::Key_PageUp || (e->key() == Qt::Key_Space && (e->modifiers() & Qt::ShiftModifier));
        if (m_layout != Layout::Continuous) {            // one screen = one page (or one spread)
            const int st = m_layout == Layout::TwoPage ? 2 : 1;
            int target = m_layout == Layout::TwoPage ? (m_current & ~1) + (back ? -st : st) : m_current + (back ? -st : st);
            goToPage(std::clamp(target, 0, std::max(0, pageCount() - 1)));
        } else setScrollY(m_sy + (back ? -page : page));
        e->accept(); return;
    }
    case Qt::Key_Home: goToPage(0); e->accept(); return;
    case Qt::Key_End: goToPage(std::max(0, pageCount() - 1)); e->accept(); return;
    case Qt::Key_Down: setScrollY(m_sy + step); e->accept(); return;
    case Qt::Key_Up: setScrollY(m_sy - step); e->accept(); return;
    case Qt::Key_Left: setScrollX(m_sx - 40); e->accept(); return;
    case Qt::Key_Right: setScrollX(m_sx + 40); e->accept(); return;
    default: break;
    }
    e->ignore();
}

} // namespace folio
