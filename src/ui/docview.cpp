#include "ui/docview.h"
#include "ui/perf.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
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
DocView::DocView(PdfDoc* doc, QWidget* parent) : QAbstractScrollArea(parent), m_doc(doc) {
    qRegisterMetaType<quint64>("quint64");
    qRegisterMetaType<qint64>("qint64");
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    viewport()->setBackgroundRole(QPalette::Dark);
    horizontalScrollBar()->setSingleStep(40);
    verticalScrollBar()->setSingleStep(48);
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() - 1, 2, 4));
    m_wantEpoch = std::make_shared<std::atomic<quint64>>(m_epoch);
    m_settleTimer = new QTimer(this);
    m_settleTimer->setSingleShot(true);
    m_settleTimer->setInterval(140);
    connect(m_settleTimer, &QTimer::timeout, this, [this] { m_settled = true; requestVisibleTiles(); viewport()->update(); });
    connect(doc, &PdfDoc::changed, this, &DocView::onDocChanged);
    relayout();
}

DocView::~DocView() { m_wantEpoch->store(0); m_pool.clear(); m_pool.waitForDone(); }

int DocView::pageCount() const { return m_rects.size(); }

double DocView::effectiveFit(FitMode m) const {
    const int n = m_doc->pageCount();
    if (n == 0) return 1.0;
    const double vw = viewport()->width() - 2 * kMargin, vh = viewport()->height() - 2 * kMargin;
    if (m == FitMode::Actual) return 96.0 / 72.0;
    if (m == FitMode::Page) {
        QSizeF s = m_doc->pageSize(std::clamp(m_current, 0, n - 1));
        double w = m_layout == Layout::TwoPage ? s.width() * 2 + kGap : s.width();
        return std::clamp(std::min(vw / w, vh / s.height()), kMinZoom, kMaxZoom);
    }
    double maxW = 1;
    int lo = 0, hi = n;
    if (n > 400) { lo = std::max(0, m_current - 20); hi = std::min(n, m_current + 20); }   // sizes of far pages are not needed
    for (int i = lo; i < hi; ++i) {
        double w = m_doc->pageSize(i).width();
        if (m_layout == Layout::TwoPage && i + 1 < n) w += m_doc->pageSize(i + 1).width() + kGap / std::max(m_zoom, 0.1);
        maxW = std::max(maxW, w);
    }
    return std::clamp(vw / maxW, kMinZoom, kMaxZoom);
}

void DocView::relayout() {
    if (m_inRelayout) return;
    m_inRelayout = true;
    const int n = m_doc->pageCount();
    // keep the point at the top of the viewport stable across relayouts
    int anchorPage = -1; QPointF anchorPt;
    if (!m_rects.isEmpty()) { PageHit h = hitTest(QPoint(viewport()->width() / 2, 4), true); anchorPage = h.page; anchorPt = h.pt; }
    double oldZoom = m_zoom;
    if (m_fit != FitMode::Custom) m_zoom = effectiveFit(m_fit);
    m_rects.clear(); m_rects.reserve(n);
    const double vw = viewport()->width(), vh = viewport()->height();
    double y = kMargin, maxRight = 0;
    if (m_layout == Layout::TwoPage) {
        for (int i = 0; i < n; i += 2) {
            QSizeF a = m_doc->pageSize(i) * m_zoom;
            QSizeF b = i + 1 < n ? m_doc->pageSize(i + 1) * m_zoom : QSizeF();
            double rowW = a.width() + (i + 1 < n ? kGap + b.width() : 0), rowH = std::max(a.height(), b.height());
            double x0 = std::max(kMargin, (vw - rowW) / 2);
            m_rects.push_back(QRectF(QPointF(x0, y), a));
            if (i + 1 < n) m_rects.push_back(QRectF(QPointF(x0 + a.width() + kGap, y), b));
            maxRight = std::max(maxRight, x0 + rowW + kMargin);
            y += rowH + kGap;
        }
    } else {
        for (int i = 0; i < n; ++i) {
            QSizeF s = m_doc->pageSize(i) * m_zoom;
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
    updateScrollBars();
    if (anchorPage >= 0 && anchorPage < m_rects.size()) {
        QPointF c = m_rects[anchorPage].topLeft() + anchorPt * m_zoom;
        verticalScrollBar()->setValue(int(c.y() - 4));
    }
    m_inRelayout = false;
    if (std::abs(m_zoom - oldZoom) > 1e-9) {
        m_settled = false; m_settleTimer->start();
        emit zoomChanged(m_zoom);
    }
    updateCurrentPage();
    requestVisibleTiles();
    viewport()->update();
    emit layoutChanged();
}

void DocView::updateScrollBars() {
    QSize vp = viewport()->size();
    horizontalScrollBar()->setRange(0, std::max(0, int(m_content.width()) - vp.width()));
    horizontalScrollBar()->setPageStep(vp.width());
    verticalScrollBar()->setRange(0, std::max(0, int(std::ceil(m_content.height())) - vp.height()));
    verticalScrollBar()->setPageStep(int(vp.height() * 0.9));
}

QRectF DocView::pageRect(int page) const { return page >= 0 && page < m_rects.size() ? m_rects[page] : QRectF(); }
QRectF DocView::pageRectInViewport(int page) const {
    return pageRect(page).translated(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
}

QList<int> DocView::visiblePages() const {
    QList<int> out;
    if (m_rects.isEmpty()) return out;
    const double top = verticalScrollBar()->value(), bottom = top + viewport()->height();
    auto it = std::lower_bound(m_rects.begin(), m_rects.end(), top, [](const QRectF& r, double y) { return r.bottom() < y; });
    for (int i = int(it - m_rects.begin()); i < m_rects.size() && m_rects[i].top() <= bottom; ++i) out << i;
    return out;
}

PageHit DocView::hitTest(const QPoint& vp, bool clamp) const {
    PageHit h;
    if (m_rects.isEmpty()) return h;
    QPointF c(vp.x() + horizontalScrollBar()->value(), vp.y() + verticalScrollBar()->value());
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
    h.pt = (c - m_rects[best].topLeft()) / m_zoom;
    return h;
}

QPointF DocView::toViewport(int page, const QPointF& pt) const { return pageRectInViewport(page).topLeft() + pt * m_zoom; }
QRectF DocView::toViewport(int page, const QRectF& r) const { return QRectF(toViewport(page, r.topLeft()), r.size() * m_zoom); }

void DocView::updateCurrentPage() {
    if (m_rects.isEmpty() || m_navigating) return;
    PageHit h = hitTest(QPoint(viewport()->width() / 2, viewport()->height() / 3), true);
    if (h.page >= 0 && h.page != m_current) { m_current = h.page; emit currentPageChanged(m_current); }
}

// ---------------------------------------------------------------- zoom / layout / nav
void DocView::setZoom(double z) {
    m_fit = FitMode::Custom;
    double nz = std::clamp(z, kMinZoom, kMaxZoom);
    if (std::abs(nz - m_zoom) < 1e-9) return;
    m_zoom = nz;
    // relayout keeps m_zoom for Custom; emulate the anchor handling by faking oldZoom
    double keep = m_zoom;
    m_zoom = keep;
    perf::LatencyMeter::instance().begin("zoom");
    relayout();
    emit zoomChanged(m_zoom);
}
void DocView::setFitMode(FitMode m) { m_fit = m; perf::LatencyMeter::instance().begin("zoom"); relayout(); emit zoomChanged(m_zoom); }
void DocView::setLayout(Layout l) { if (l == m_layout) return; m_layout = l; relayout(); goToPage(m_current); }
void DocView::resetTiles() { ++m_epoch; m_wantEpoch->store(m_epoch); m_tiles.clear(); m_previews.clear(); m_pending.clear(); m_pendingPreviews.clear(); requestVisibleTiles(); viewport()->update(); }
void DocView::setInvert(bool on) { if (on == m_invert) return; m_invert = on; resetTiles(); }
void DocView::setReadingTone(int tone) { if (tone == m_tone) return; m_tone = tone; resetTiles(); }

void DocView::zoomBy(double factor, const QPointF* anchor) {
    QPoint a = anchor ? anchor->toPoint() : QPoint(viewport()->width() / 2, viewport()->height() / 2);
    PageHit h = hitTest(a, true);
    double nz = std::clamp(m_zoom * factor, kMinZoom, kMaxZoom);
    if (std::abs(nz - m_zoom) < 1e-9) return;
    m_fit = FitMode::Custom;
    m_zoom = nz;
    perf::LatencyMeter::instance().begin("zoom");
    double saved = m_zoom;
    relayout();
    m_zoom = saved;
    if (h.page >= 0 && h.page < m_rects.size()) {
        QPointF c = m_rects[h.page].topLeft() + h.pt * m_zoom;
        horizontalScrollBar()->setValue(int(c.x() - a.x()));
        verticalScrollBar()->setValue(int(c.y() - a.y()));
    }
    emit zoomChanged(m_zoom);
}

void DocView::goToPage(int page, const QPointF& dest) {
    if (page < 0 || page >= m_rects.size()) return;
    QRectF r = m_rects[page];
    double y = r.top() - (m_layout == Layout::Single ? 0 : kMargin / 2);
    if (m_layout == Layout::Single) y = r.center().y() - viewport()->height() / 2.0;
    if (dest.y() >= 0) y = r.top() + dest.y() * m_zoom - 24;
    m_navigating = true;                                   // the scroll below must not pick a different 'current' page (small pages)
    verticalScrollBar()->setValue(int(y));
    m_navigating = false;
    if (m_current != page) { m_current = page; emit currentPageChanged(page); }
}

void DocView::ensureVisible(int page, const QRectF& rp, int margin) {
    if (page < 0 || page >= m_rects.size()) return;
    QRectF r = QRectF(m_rects[page].topLeft() + rp.topLeft() * m_zoom, rp.size() * m_zoom);
    int top = verticalScrollBar()->value(), vh = viewport()->height();
    if (r.top() - margin < top) verticalScrollBar()->setValue(int(r.top() - margin));
    else if (r.bottom() + margin > top + vh) verticalScrollBar()->setValue(int(r.bottom() + margin - vh));
    int left = horizontalScrollBar()->value(), vw = viewport()->width();
    if (r.left() - margin < left) horizontalScrollBar()->setValue(int(r.left() - margin));
    else if (r.right() + margin > left + vw) horizontalScrollBar()->setValue(int(r.right() + margin - vw));
}

// ---------------------------------------------------------------- overlays
void DocView::addOverlay(Overlay* o) {
    if (m_overlays.contains(o)) return;
    m_overlays.append(o);
    connect(o, &Overlay::updateRequested, viewport(), qOverload<>(&QWidget::update));
    viewport()->update();
}
void DocView::removeOverlay(Overlay* o) { m_overlays.removeAll(o); if (m_tool == o) m_tool = nullptr; if (m_grab == o) m_grab = nullptr; viewport()->update(); }
void DocView::setTool(Overlay* t) {
    if (t && !m_overlays.contains(t)) addOverlay(t);
    m_tool = t;
    viewport()->setCursor(Qt::ArrowCursor);
    viewport()->update();
}
void DocView::updatePage(int) { viewport()->update(); }
void DocView::setSearchHighlights(const QMap<int, QVector<QRectF>>& hits, QPair<int, int> cur) { m_hits = hits; m_curHit = cur; viewport()->update(); }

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
    viewport()->update();
}

void DocView::onDocChanged(const QList<int>& pages) {
    if (pages.isEmpty()) {
        const int n = m_doc->pageCount();
        if (m_current >= n) m_current = std::max(0, n - 1);
        invalidatePages({});
        relayout();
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
    if (m_rects.isEmpty()) return;
    m_dpr = viewport()->devicePixelRatioF();
    const double S = m_zoom * m_dpr;
    const int sk = quantKey(S, m_settled);
    const double R = m_settled ? (sk - 100000) / 1000.0 : std::pow(1.04, sk - 500);
    const double top = verticalScrollBar()->value(), bottom = top + viewport()->height();
    const double pre = viewport()->height() * 0.75;     // prefetch band
    auto it = std::lower_bound(m_rects.begin(), m_rects.end(), top - pre, [](const QRectF& r, double y) { return r.bottom() < y; });
    for (int p = int(it - m_rects.begin()); p < m_rects.size() && m_rects[p].top() <= bottom + pre; ++p) {
        bool vis = m_rects[p].bottom() >= top && m_rects[p].top() <= bottom;
        if (!m_previews.contains(p)) requestPreview(p, vis ? 20 : 8);
        if (!vis && !m_settled) continue;
        QSizeF ps = m_doc->pageSize(p);
        const double pw = ps.width() * R, ph = ps.height() * R;
        // tile range intersecting the viewport, in device px of the page at scale R
        const double f = S / R, df = f / m_dpr;          // logical px per device px at scale R
        QRectF r = m_rects[p];
        double y0 = std::max(0.0, (top - r.top()) / df);
        double y1 = std::min(ph, (bottom - r.top()) / df);
        double x0 = std::max(0.0, (horizontalScrollBar()->value() - r.left()) / df);
        double x1 = std::min(pw, (horizontalScrollBar()->value() + viewport()->width() - r.left()) / df);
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
        if (visiblePages().contains(p)) viewport()->update();
        return;
    }
    m_pending.remove(key);
    if (gen == m_epoch && !img.isNull()) {
        auto* pm = new QPixmap(QPixmap::fromImage(img));
        m_tiles.insert(key, pm, std::max(1, int(img.sizeInBytes() / 1024)));
        viewport()->update();
    }
    if (m_pending.isEmpty() && m_pendingPreviews.isEmpty()) emit tilesIdle();
}

// ---------------------------------------------------------------- painting
void DocView::paintEvent(QPaintEvent* ev) {
    QPainter p(viewport());
    const QPalette pal = palette();
    p.fillRect(ev->rect(), pal.color(QPalette::Dark).darker(m_invert ? 150 : 100));
    const double dpr = viewport()->devicePixelRatioF();
    const double S = m_zoom * dpr;
    const int sk = quantKey(S, m_settled);
    const double R = m_settled ? (sk - 100000) / 1000.0 : std::pow(1.04, sk - 500);
    const double f = S / R;
    const int ox = horizontalScrollBar()->value(), oy = verticalScrollBar()->value();
    for (int page : visiblePages()) {
        QRectF pr = m_rects[page].translated(-ox, -oy);
        if (!pr.intersects(ev->rect())) continue;
        QRectF prAligned = QRectF(pr.topLeft(), pr.size());
        p.setPen(QPen(QColor(0, 0, 0, 60), 1));
        p.setBrush(m_invert ? QColor(30, 30, 30) : (m_tone == 1 ? QColor(244, 232, 206) : QColor(Qt::white)));
        p.drawRect(prAligned.adjusted(-0.5, -0.5, 0.5, 0.5));
        p.save();
        p.setClipRect(prAligned);
        auto pv = m_previews.constFind(page);
        if (pv != m_previews.constEnd()) p.drawPixmap(prAligned, *pv, QRectF(QPointF(0, 0), QSizeF(pv->size())));
        QSizeF ps = m_doc->pageSize(page);
        const int tsz = m_tileSize;
        const double pw = ps.width() * R, ph = ps.height() * R;
        const double df = f / dpr;
        double vx0 = std::max(0.0, (-pr.left()) / df), vy0 = std::max(0.0, (-pr.top()) / df);
        double vx1 = std::min(pw, (viewport()->width() - pr.left()) / df), vy1 = std::min(ph, (viewport()->height() - pr.top()) / df);
        for (int ty = int(vy0 / tsz); ty <= int(std::max(vy0, vy1 - 1) / tsz); ++ty)
            for (int tx = int(vx0 / tsz); tx <= int(std::max(vx0, vx1 - 1) / tsz); ++tx) {
                qint64 key = mkKey(page, tx, ty, sk, m_invert);
                QPixmap* t = m_tiles.object(key);
                if (!t) continue;
                QRectF d2(pr.left() + (tx * tsz) * df, pr.top() + (ty * tsz) * df, t->width() * df, t->height() * df);
                p.drawPixmap(d2, *t, QRectF(QPointF(0, 0), QSizeF(t->size())));
            }
        // search highlights
        auto hit = m_hits.constFind(page);
        if (hit != m_hits.constEnd()) {
            p.save(); p.translate(pr.topLeft()); p.scale(m_zoom, m_zoom);
            for (int i = 0; i < hit->size(); ++i) {
                bool cur = m_curHit.first == page && m_curHit.second == i;
                p.fillRect((*hit)[i], cur ? QColor(255, 140, 0, 130) : QColor(255, 235, 0, 110));
            }
            p.restore();
        }
        for (Overlay* o : m_overlays) {
            p.save(); p.translate(pr.topLeft()); p.scale(m_zoom, m_zoom); p.setRenderHint(QPainter::Antialiasing);
            o->paintPage(p, *this, page);
            p.restore();
        }
        p.restore();
    }
    p.end();
    perf::LatencyMeter::instance().done();
}

void DocView::resizeEvent(QResizeEvent* e) {
    QAbstractScrollArea::resizeEvent(e);
    relayout();
}

void DocView::scrollContentsBy(int, int) {
    perf::LatencyMeter::instance().begin("scroll");
    updateCurrentPage();
    requestVisibleTiles();
    viewport()->update();
    emit viewChanged();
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
    QAbstractScrollArea::wheelEvent(e);
}

bool DocView::dispatch(QMouseEvent* e, int kind) {
    PageHit h = hitTest(e->position().toPoint(), m_grab != nullptr);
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
        if (used) { viewport()->update(); return true; }
    }
    return false;
}

void DocView::mousePressEvent(QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    setFocus();
    if (!dispatch(e, 0)) QAbstractScrollArea::mousePressEvent(e);
}
void DocView::mouseMoveEvent(QMouseEvent* e) {
    if (!dispatch(e, 1)) {
        PageHit h = hitTest(e->position().toPoint());
        QCursor c = Qt::ArrowCursor;
        for (int i = m_overlays.size() - 1; i >= 0; --i) { QCursor oc = m_overlays[i]->cursorAt(*this, h); if (oc.shape() != Qt::ArrowCursor || oc.pixmap().isNull() == false) { c = oc; break; } }
        viewport()->setCursor(c);
    }
}
void DocView::mouseReleaseEvent(QMouseEvent* e) { dispatch(e, 2); m_grab = nullptr; }
void DocView::mouseDoubleClickEvent(QMouseEvent* e) { if (!dispatch(e, 3)) QAbstractScrollArea::mouseDoubleClickEvent(e); }
void DocView::leaveEvent(QEvent* e) { QAbstractScrollArea::leaveEvent(e); }

void DocView::contextMenuEvent(QContextMenuEvent* e) {
    PageHit h = hitTest(viewport()->mapFromGlobal(e->globalPos()));
    for (int i = m_overlays.size() - 1; i >= 0; --i) if (m_overlays[i]->contextMenu(*this, h, e)) { e->accept(); return; }
}

void DocView::keyPressEvent(QKeyEvent* e) {
    perf::LatencyMeter::instance().begin("key");
    for (int i = m_overlays.size() - 1; i >= 0; --i) if (m_overlays[i]->keyPress(*this, e)) { e->accept(); viewport()->update(); return; }
    auto* vs = verticalScrollBar();
    switch (e->key()) {
    case Qt::Key_PageDown: case Qt::Key_PageUp: case Qt::Key_Space: {
        const bool back = e->key() == Qt::Key_PageUp || (e->key() == Qt::Key_Space && (e->modifiers() & Qt::ShiftModifier));
        if (m_layout != Layout::Continuous) {            // one screen = one page (or one spread)
            const int step = m_layout == Layout::TwoPage ? 2 : 1;
            int target = m_layout == Layout::TwoPage ? (m_current & ~1) + (back ? -step : step) : m_current + (back ? -step : step);
            goToPage(std::clamp(target, 0, std::max(0, pageCount() - 1)));
        } else vs->setValue(vs->value() + (back ? -vs->pageStep() : vs->pageStep()));
        return;
    }
    case Qt::Key_Home: if (e->modifiers() & Qt::ControlModifier || true) { goToPage(0); } return;
    case Qt::Key_End: goToPage(std::max(0, pageCount() - 1)); return;
    case Qt::Key_Down: vs->setValue(vs->value() + vs->singleStep()); return;
    case Qt::Key_Up: vs->setValue(vs->value() - vs->singleStep()); return;
    case Qt::Key_Left: horizontalScrollBar()->setValue(horizontalScrollBar()->value() - 40); return;
    case Qt::Key_Right: horizontalScrollBar()->setValue(horizontalScrollBar()->value() + 40); return;
    default: break;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

} // namespace folio
