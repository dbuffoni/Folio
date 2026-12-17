#include "features/organise_grid.h"
#include "core/organise_ops.h"
#include "ui/perf.h"
#include <QApplication>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace folio {
namespace {
constexpr int kPad = 10;

QString paperName(QSizeF s) {
    double a = std::min(s.width(), s.height()), b = std::max(s.width(), s.height());
    struct P { const char* n; double w, h; };
    static const P papers[] = {{"A5", 419.5, 595.3}, {"A4", 595.3, 841.9}, {"A3", 841.9, 1190.6}, {"Letter", 612, 792}, {"Legal", 612, 1008}};
    for (const auto& p : papers) if (std::abs(a - p.w) < 3 && std::abs(b - p.h) < 3) return QString::fromLatin1(p.n);
    return {};
}
} // namespace

OrganiseGrid::OrganiseGrid(PdfDoc* doc, QWidget* parent) : QAbstractScrollArea(parent), m_doc(doc) {
    setObjectName(QStringLiteral("organise-grid"));
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(false);
    viewport()->setAcceptDrops(true);
    viewport()->setBackgroundRole(QPalette::Window);
    viewport()->setAutoFillBackground(true);
    horizontalScrollBar()->setRange(0, 0);
    verticalScrollBar()->setSingleStep(40);
    setAccessibleName(tr("Page grid"));
    m_wantEpoch = std::make_shared<std::atomic<quint64>>(m_epoch);
    m_pool.setMaxThreadCount(2);
    m_reqTimer.setSingleShot(true);
    m_reqTimer.setInterval(0);
    connect(&m_reqTimer, &QTimer::timeout, this, &OrganiseGrid::requestVisible);
    m_scrollTimer.setInterval(30);
    connect(&m_scrollTimer, &QTimer::timeout, this, &OrganiseGrid::autoScroll);
    m_items.resize(doc->pageCount());
    connect(doc, &PdfDoc::changed, this, &OrganiseGrid::onDocChanged);
    requestSizes();
    relayout();
}

OrganiseGrid::~OrganiseGrid() {
    m_wantEpoch->store(~quint64(0));
    m_pool.clear();
    m_pool.waitForDone();
}

// ------------------------------------------------------------------ geometry
int OrganiseGrid::cellW() const { return m_thumb + 2 * kPad; }
int OrganiseGrid::labelH() const { return fontMetrics().height() + 6; }
int OrganiseGrid::boxH() const { return int(std::round(m_thumb * m_aspect)); }
int OrganiseGrid::cellH() const { return boxH() + labelH() + 2 * kPad; }
int OrganiseGrid::columns() const { return std::max(1, (viewport()->width() - 2 * margin()) / cellW()); }
int OrganiseGrid::left() const { return margin() + std::max(0, (viewport()->width() - 2 * margin() - columns() * cellW()) / 2); }

QRect OrganiseGrid::cellRectContent(int page) const {
    int c = columns();
    return QRect(left() + (page % c) * cellW(), margin() + (page / c) * cellH(), cellW(), cellH());
}
QRect OrganiseGrid::cellRect(int page) const { return cellRectContent(page).translated(0, -verticalScrollBar()->value()); }

QRect OrganiseGrid::thumbRect(int page) const {
    QRect cell = cellRect(page);
    QRect box(cell.x() + kPad, cell.y() + kPad, m_thumb, boxH());
    QSizeF s = page < m_items.size() && m_items[page].size.isValid() ? m_items[page].size : QSizeF(595, 842);
    double w = std::min<double>(m_thumb, boxH() * s.width() / s.height());
    double h = w * s.height() / s.width();
    return QRect(int(box.center().x() - w / 2 + 0.5), int(box.center().y() - h / 2 + 0.5), int(w), int(h));
}

int OrganiseGrid::pageAt(const QPoint& p) const {
    int c = columns();
    int x = p.x() - left(), y = p.y() + verticalScrollBar()->value() - margin();
    if (x < 0 || y < 0) return -1;
    int col = x / cellW(), row = y / cellH();
    if (col >= c) return -1;
    int i = row * c + col;
    return i < m_items.size() ? i : -1;
}

int OrganiseGrid::insertionIndexAt(const QPoint& p) const {
    int n = m_items.size(), c = columns();
    if (n == 0) return 0;
    int y = p.y() + verticalScrollBar()->value() - margin();
    int row = std::clamp(y < 0 ? 0 : y / cellH(), 0, (n - 1) / c);
    int xin = p.x() - left();
    int col = std::clamp(xin < 0 ? 0 : xin / cellW(), 0, c - 1);
    int i = row * c + col;
    if (i >= n) return n;
    bool rightHalf = xin - col * cellW() > cellW() / 2;
    return std::min(n, i + (rightHalf ? 1 : 0));
}

void OrganiseGrid::relayout() {
    // aspect of the thumbnail box from the known page sizes
    double a = 0;
    bool known = false;
    m_mixed = false;
    QSizeF first;
    for (const Item& it : m_items) {
        if (!it.size.isValid()) continue;
        if (!known) first = it.size;
        known = true;
        a = std::max(a, it.size.height() / it.size.width());
        if (std::abs(it.size.width() - first.width()) > 1 || std::abs(it.size.height() - first.height()) > 1) m_mixed = true;
    }
    m_aspect = known ? std::clamp(a, 0.7, 1.6) : 1.414;
    int rows = (int(m_items.size()) + columns() - 1) / columns();
    int total = rows * cellH() + 2 * margin();
    auto* sb = verticalScrollBar();
    sb->setPageStep(viewport()->height());
    sb->setRange(0, std::max(0, total - viewport()->height()));
    viewport()->update();
    m_reqTimer.start();
}

void OrganiseGrid::setThumbSize(int px) {
    px = std::clamp(px, kMinThumb, kMaxThumb);
    if (px == m_thumb) return;
    // keep the row that is at the top of the viewport
    int c = columns();
    int topRow = verticalScrollBar()->value() / std::max(1, cellH());
    int topItem = topRow * c;
    m_thumb = px;
    relayout();
    int row = topItem / columns();
    verticalScrollBar()->setValue(row * cellH());
    m_reqTimer.start(120);
}

void OrganiseGrid::resizeEvent(QResizeEvent* e) {
    QAbstractScrollArea::resizeEvent(e);
    relayout();
}

void OrganiseGrid::ensureVisible(int page) {
    if (page < 0 || page >= m_items.size()) return;
    QRect r = cellRectContent(page);
    auto* sb = verticalScrollBar();
    if (r.top() - 4 < sb->value()) sb->setValue(r.top() - 4);
    else if (r.bottom() + 4 > sb->value() + viewport()->height()) sb->setValue(r.bottom() + 4 - viewport()->height());
}

QString OrganiseGrid::sizeBadge(int page) const {
    if (page < 0 || page >= m_items.size() || !m_items[page].size.isValid()) return {};
    QSizeF s = m_items[page].size;
    QString n = paperName(s);
    if (n.isEmpty()) n = QStringLiteral("%1×%2 mm").arg(int(std::round(s.width() * 25.4 / 72))).arg(int(std::round(s.height() * 25.4 / 72)));
    return n;
}

// ------------------------------------------------------------------ thumbnails
int OrganiseGrid::wantedSide() const {
    double dpr = viewport()->devicePixelRatioF();
    int side = int(std::max(m_thumb, boxH()) * dpr);
    return (side + 31) / 32 * 32;
}

void OrganiseGrid::scrollContentsBy(int, int) {
    perf::LatencyMeter::instance().begin("scroll");
    viewport()->update();
    m_reqTimer.start(30);
}

void OrganiseGrid::requestSizes() {
    const quint64 epoch = m_epoch;
    const PdfDoc* doc = m_doc;
    int n = m_items.size();
    auto want = m_wantEpoch;
    QPointer<OrganiseGrid> self(this);
    m_pool.start([=] {
        QList<QPair<int, QSizeF>> out;
        try {
            for (int i = 0; i < n; ++i) {
                if (want->load() != epoch) return;
                out.append({i, doc->pageSize(i)});
                if (out.size() >= 64 || i == n - 1) {
                    QMetaObject::invokeMethod(self.data(), [self, epoch, out] { if (self) self->onSizes(epoch, out); }, Qt::QueuedConnection);
                    out.clear();
                }
            }
        } catch (...) {}
    });
}

void OrganiseGrid::onSizes(quint64 epoch, const QList<QPair<int, QSizeF>>& sizes) {
    if (epoch != m_epoch) return;
    for (const auto& s : sizes) if (s.first < m_items.size()) m_items[s.first].size = s.second;
    relayout();
}

void OrganiseGrid::requestVisible() {
    if (m_items.isEmpty()) return;
    int c = columns(), ch = cellH();
    int top = verticalScrollBar()->value(), bottom = top + viewport()->height();
    int r0 = std::max(0, (top - margin()) / ch - 1), r1 = (bottom - margin()) / ch + 1;
    int first = r0 * c, last = std::min(int(m_items.size()) - 1, (r1 + 1) * c - 1);
    const int side = wantedSide();
    const quint64 epoch = m_epoch;
    const PdfDoc* doc = m_doc;
    auto want = m_wantEpoch;
    QPointer<OrganiseGrid> self(this);
    // visible rows first, then the prefetch band
    QList<int> order;
    int v0 = std::max(0, (top - margin()) / ch) * c, v1 = std::min(int(m_items.size()) - 1, ((bottom - margin()) / ch + 1) * c - 1);
    for (int i = v0; i <= v1; ++i) order << i;
    for (int i = first; i <= last; ++i) if (i < v0 || i > v1) order << i;
    for (int i : order) {
        Item& it = m_items[i];
        bool ok = !it.thumb.isNull() && !it.stale && it.side >= side * 0.9 && it.side <= side * 1.8;
        if (ok || m_pending.contains(i)) continue;
        m_pending.insert(i);
        m_pool.start([=] {
            if (want->load() != epoch) return;
            QImage img;
            try { img = doc->thumbnail(i, side); } catch (...) {}
            QMetaObject::invokeMethod(self.data(), [self, epoch, i, side, img] { if (self) self->onThumb(epoch, i, side, img); }, Qt::QueuedConnection);
        });
    }
}

void OrganiseGrid::onThumb(quint64 epoch, int page, int side, const QImage& img) {
    if (epoch != m_epoch) return;
    m_pending.remove(page);
    if (page >= m_items.size() || img.isNull()) return;
    Item& it = m_items[page];
    it.thumb = QPixmap::fromImage(img);
    it.side = side;
    it.stale = false;
    if (!it.size.isValid()) it.size = QSizeF(img.width(), img.height());
    QRect r = cellRect(page);
    if (r.intersects(viewport()->rect())) viewport()->update(r);
}

// ------------------------------------------------------------------ document changes
void OrganiseGrid::onDocChanged(const QList<int>& pages) {
    ++m_epoch;
    m_wantEpoch->store(m_epoch);
    m_pending.clear();
    const int n = m_doc->pageCount();
    if (m_items.size() != n) m_items.resize(n);
    if (m_internal == 0) {
        if (pages.isEmpty()) {
            for (Item& it : m_items) it.stale = true;
            requestSizes();
        } else {
            for (int p : pages) if (p >= 0 && p < n) { m_items[p].stale = true; m_items[p].size = m_doc->pageSize(p); }
        }
        bool changed = false;
        for (int p : QList<int>(m_sel.begin(), m_sel.end())) if (p >= n) { m_sel.remove(p); changed = true; }
        m_current = std::clamp(m_current, 0, std::max(0, n - 1));
        if (changed) emit selectionChanged();
    } else {
        for (int p : pages) if (p >= 0 && p < n) { m_items[p].stale = true; m_items[p].size = m_doc->pageSize(p); }
    }
    relayout();
}

void OrganiseGrid::remap(const QVector<int>& newToOld) {
    QVector<Item> items;
    items.reserve(newToOld.size());
    for (int old : newToOld) {
        if (old >= 0 && old < m_items.size()) items.push_back(m_items[old]);
        else items.push_back(Item{});
    }
    m_items = items;
    ++m_epoch;
    m_wantEpoch->store(m_epoch);
    m_pending.clear();
    // new pages: sizes come from the document (cheap, few pages)
    for (int i = 0; i < newToOld.size(); ++i) if (newToOld[i] < 0) m_items[i].size = m_doc->pageSize(i);
}

void OrganiseGrid::applyOp(const std::function<void()>& op) {
    ++m_internal;
    try { op(); } catch (...) { --m_internal; throw; }
    --m_internal;
}

// ------------------------------------------------------------------ selection
QList<int> OrganiseGrid::selection() const {
    QList<int> l(m_sel.begin(), m_sel.end());
    std::sort(l.begin(), l.end());
    return l;
}

void OrganiseGrid::setSelection(const QList<int>& pages, bool keepAnchor) {
    QSet<int> s;
    for (int p : pages) if (p >= 0 && p < m_items.size()) s.insert(p);
    bool changed = s != m_sel;
    m_sel = s;
    if (!pages.isEmpty() && !keepAnchor) { m_anchor = m_current = *std::min_element(s.begin(), s.end()); }
    if (changed) emitSel(); else viewport()->update();
}
void OrganiseGrid::selectAll() { setSelection(organise::allPages(m_items.size()), true); }
void OrganiseGrid::selectNone() { setSelection({}, true); }
void OrganiseGrid::selectOdd() { setSelection(organise::oddPages(m_items.size()), true); }
void OrganiseGrid::selectEven() { setSelection(organise::evenPages(m_items.size()), true); }
void OrganiseGrid::invertSelection() {
    QList<int> l;
    for (int i = 0; i < m_items.size(); ++i) if (!m_sel.contains(i)) l << i;
    setSelection(l, true);
}

void OrganiseGrid::select(int page, Qt::KeyboardModifiers mods) {
    if (page < 0) return;
    if (mods & Qt::ShiftModifier) {
        int a = std::min(m_anchor, page), b = std::max(m_anchor, page);
        QSet<int> s = (mods & Qt::ControlModifier) ? m_sel : QSet<int>();
        for (int i = a; i <= b; ++i) s.insert(i);
        m_sel = s;
    } else if (mods & Qt::ControlModifier) {
        if (m_sel.contains(page)) m_sel.remove(page); else m_sel.insert(page);
        m_anchor = page;
    } else {
        m_sel = {page};
        m_anchor = page;
    }
    m_current = page;
    emitSel();
}

void OrganiseGrid::setCurrent(int page, bool extend) {
    page = std::clamp(page, 0, std::max(0, int(m_items.size()) - 1));
    if (extend) select(page, Qt::ShiftModifier);
    else select(page, Qt::NoModifier);
    ensureVisible(page);
}

// ------------------------------------------------------------------ operations
bool OrganiseGrid::rotateSelection(int deg) {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    try { applyOp([&] { m_doc->rotatePages(sel, deg); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    for (int p : sel) {
        Item& it = m_items[p];
        if (!it.thumb.isNull()) it.thumb = it.thumb.transformed(QTransform().rotate(deg), Qt::SmoothTransformation);   // instant feedback
        it.stale = true;
        it.size = m_doc->pageSize(p);
    }
    ++m_epoch; m_wantEpoch->store(m_epoch); m_pending.clear();
    relayout();
    emit done(tr("Rotated %n page(s)", nullptr, sel.size()));
    return true;
}

bool OrganiseGrid::deleteSelection() {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    if (sel.size() >= m_items.size()) { emit refused(tr("A document needs at least one page: not every page can be deleted.")); return false; }
    try { applyOp([&] { m_doc->deletePages(sel); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QVector<int> order;
    for (int i = 0; i < m_items.size(); ++i) if (!m_sel.contains(i)) order.push_back(i);
    remap(order);
    int cur = std::min(sel.first(), int(m_items.size()) - 1);
    m_sel.clear();
    m_current = m_anchor = cur;
    emit selectionChanged();
    relayout();
    emit done(tr("Deleted %n page(s)", nullptr, sel.size()));
    return true;
}

bool OrganiseGrid::duplicateSelection() {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    try { applyOp([&] { organise::duplicatePages(*m_doc, sel); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QVector<int> order;
    QList<int> fresh;
    for (int i = 0; i < m_items.size(); ++i) {
        order.push_back(i);
        if (m_sel.contains(i)) { fresh << order.size(); order.push_back(i); }
    }
    remap(order);
    for (int i = 0; i < fresh.size(); ++i) m_items[fresh[i]].stale = m_items[fresh[i]].stale;   // copies reuse the picture
    m_sel = QSet<int>(fresh.begin(), fresh.end());
    m_current = m_anchor = fresh.first();
    emit selectionChanged();
    relayout();
    emit done(tr("Duplicated %n page(s)", nullptr, sel.size()));
    return true;
}

bool OrganiseGrid::moveSelection(int to) {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    QVector<int> order = organise::movedOrder(m_items.size(), sel, to);
    bool identity = true;
    for (int i = 0; i < order.size(); ++i) if (order[i] != i) { identity = false; break; }
    if (identity) return false;
    try { applyOp([&] { m_doc->movePages(sel, to); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QSet<int> moved(sel.begin(), sel.end());
    remap(order);
    QSet<int> ns;
    for (int i = 0; i < order.size(); ++i) if (moved.contains(order[i])) ns.insert(i);
    m_sel = ns;
    m_current = m_anchor = *std::min_element(ns.begin(), ns.end());
    emit selectionChanged();
    relayout();
    ensureVisible(m_current);
    emit done(tr("Moved %n page(s)", nullptr, sel.size()));
    return true;
}

bool OrganiseGrid::moveSelectionBy(int delta) {
    QList<int> sel = selection();
    if (sel.isEmpty() || delta == 0) return false;
    int n = m_items.size();
    int to = delta < 0 ? std::max(0, sel.first() + delta) : std::min(n, sel.last() + 1 + delta);
    return moveSelection(to);
}

bool OrganiseGrid::insertBlankAt(int at, int count, QSizeF size) {
    at = std::clamp(at, 0, int(m_items.size()));
    try { applyOp([&] { organise::insertBlankPages(*m_doc, at, count, size); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QVector<int> order;
    QList<int> fresh;
    for (int i = 0; i < at; ++i) order.push_back(i);
    for (int k = 0; k < count; ++k) { fresh << order.size(); order.push_back(-1); }
    for (int i = at; i < m_items.size(); ++i) order.push_back(i);
    remap(order);
    m_sel = QSet<int>(fresh.begin(), fresh.end());
    m_current = m_anchor = fresh.first();
    emit selectionChanged();
    relayout();
    ensureVisible(m_current);
    emit done(tr("Inserted %n blank page(s)", nullptr, count));
    return true;
}

bool OrganiseGrid::importFrom(PdfDoc& src, const QList<int>& srcPages, int at) {
    at = std::clamp(at, 0, int(m_items.size()));
    if (srcPages.isEmpty()) return false;
    try { applyOp([&] { organise::importPages(*m_doc, src, srcPages, at); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QVector<int> order;
    QList<int> fresh;
    for (int i = 0; i < at; ++i) order.push_back(i);
    for (int k = 0; k < srcPages.size(); ++k) { fresh << order.size(); order.push_back(-1); }
    for (int i = at; i < m_items.size(); ++i) order.push_back(i);
    remap(order);
    m_sel = QSet<int>(fresh.begin(), fresh.end());
    m_current = m_anchor = fresh.first();
    emit selectionChanged();
    relayout();
    ensureVisible(m_current);
    emit done(tr("Inserted %n page(s)", nullptr, srcPages.size()));
    return true;
}

bool OrganiseGrid::reversePages() {
    QList<int> sel = selection();
    int n = m_items.size();
    if (n < 2) return false;
    QVector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    bool part = sel.size() >= 2;
    if (part) for (int i = 0; i < sel.size(); ++i) order[sel[i]] = sel[sel.size() - 1 - i];
    else std::reverse(order.begin(), order.end());
    try { applyOp([&] { organise::reversePages(*m_doc, part ? sel : QList<int>{}); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QSet<int> ns;
    if (part) ns = m_sel;
    else for (int p : m_sel) ns.insert(n - 1 - p);
    remap(order);
    m_sel = ns;
    emit selectionChanged();
    relayout();
    emit done(part ? tr("Reversed %n selected page(s)", nullptr, sel.size()) : tr("Reversed the page order"));
    return true;
}

bool OrganiseGrid::replaceSelection(PdfDoc& src, const QList<int>& srcPages) {
    QList<int> sel = selection();
    if (sel.isEmpty() || srcPages.isEmpty()) return false;
    try { applyOp([&] { organise::replacePages(*m_doc, sel, src, srcPages); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QVector<int> order;
    QList<int> fresh;
    int first = sel.first();
    for (int i = 0; i < first; ++i) order.push_back(i);
    for (int k = 0; k < srcPages.size(); ++k) { fresh << order.size(); order.push_back(-1); }
    for (int i = first; i < m_items.size(); ++i) if (!m_sel.contains(i)) order.push_back(i);
    remap(order);
    m_sel = QSet<int>(fresh.begin(), fresh.end());
    m_current = m_anchor = fresh.first();
    emit selectionChanged();
    relayout();
    emit done(tr("Replaced %n page(s)", nullptr, sel.size()));
    return true;
}

// ------------------------------------------------------------------ painting
void OrganiseGrid::paintEvent(QPaintEvent* e) {
    QPainter p(viewport());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QPalette& pal = palette();
    int c = columns(), ch = cellH();
    int top = verticalScrollBar()->value();
    int r0 = std::max(0, (top - margin()) / ch), r1 = (top + viewport()->height() - margin()) / ch;
    int n = m_items.size();
    QSet<int> dragged;
    if (m_drag == Drag::Items) dragged = m_sel;
    QFont small = font();
    small.setPointSizeF(std::max(7.0, font().pointSizeF() * 0.85));
    for (int row = r0; row <= r1; ++row) for (int col = 0; col < c; ++col) {
        int i = row * c + col;
        if (i >= n) break;
        QRect cell = cellRect(i);
        if (!cell.intersects(e->rect())) continue;
        const Item& it = m_items[i];
        bool sel = m_sel.contains(i);
        p.setOpacity(dragged.contains(i) ? 0.35 : 1.0);
        if (sel) {
            QColor hl = pal.color(QPalette::Highlight);
            QColor fill = hl; fill.setAlpha(60);
            p.setPen(QPen(hl, 2));
            p.setBrush(fill);
            p.drawRoundedRect(cell.adjusted(2, 2, -2, -2), 6, 6);
        }
        QRect tr = thumbRect(i);
        if (it.thumb.isNull()) {
            p.fillRect(tr, pal.color(QPalette::Base));
        } else {
            p.drawPixmap(tr, it.thumb);
        }
        p.setPen(pal.color(QPalette::Mid));
        p.setBrush(Qt::NoBrush);
        p.drawRect(tr.adjusted(0, 0, -1, -1));
        if (m_mixed) {
            QString b = sizeBadge(i);
            if (!b.isEmpty()) {
                p.setFont(small);
                QRect br = QFontMetrics(small).boundingRect(b).adjusted(-4, -1, 4, 1);
                br.moveTopRight(QPoint(tr.right() - 2, tr.top() + 2));
                p.setPen(Qt::NoPen);
                QColor bg = pal.color(QPalette::ToolTipBase); bg.setAlpha(220);
                p.setBrush(bg);
                p.drawRoundedRect(br, 3, 3);
                p.setPen(pal.color(QPalette::ToolTipText));
                p.drawText(br, Qt::AlignCenter, b);
            }
        }
        p.setFont(font());
        p.setPen(sel ? pal.color(QPalette::HighlightedText).lightness() > 128 && false ? pal.color(QPalette::Text) : pal.color(QPalette::Text) : pal.color(QPalette::Text));
        QRect lr(cell.x(), cell.y() + kPad + boxH() + 2, cell.width(), labelH());
        p.drawText(lr, Qt::AlignCenter, QString::number(i + 1));
        if (hasFocus() && i == m_current) {
            p.setBrush(Qt::NoBrush);
            QPen fp(pal.color(QPalette::Highlight), 1, Qt::DotLine);
            p.setPen(fp);
            p.drawRoundedRect(cell.adjusted(3, 3, -4, -4), 5, 5);
        }
    }
    p.setOpacity(1.0);
    // insertion marker
    if (m_drag == Drag::Items && m_dropIndex >= 0) {
        int idx = m_dropIndex;
        QRect r;
        if (idx >= n) { QRect last = cellRect(n - 1); r = QRect(last.right() - 1, last.top() + kPad, 4, boxH()); }
        else { QRect cr = cellRect(idx); r = QRect(cr.left() - 2, cr.top() + kPad, 4, boxH()); }
        p.setPen(Qt::NoPen);
        p.setBrush(pal.color(QPalette::Highlight));
        p.drawRoundedRect(r, 2, 2);
    }
    if (m_drag == Drag::Rubber && !m_rubber.isEmpty()) {
        QColor hl = pal.color(QPalette::Highlight);
        QColor fill = hl; fill.setAlpha(50);
        p.setPen(hl);
        p.setBrush(fill);
        p.drawRect(m_rubber.translated(0, -verticalScrollBar()->value()));
    }
    if (m_drag == Drag::Items) paintDragGhost(p);
    perf::LatencyMeter::instance().done();
}

void OrganiseGrid::paintDragGhost(QPainter& p) {
    QList<int> sel = selection();
    if (sel.isEmpty()) return;
    int shown = std::min<int>(3, sel.size());
    p.setOpacity(0.8);
    for (int k = shown - 1; k >= 0; --k) {
        int pg = sel[k];
        QRect tr = thumbRect(pg);
        QSize sz = tr.size() * 0.6;
        QRect r(QPoint(m_cursor.x() - sz.width() / 2 + k * 8, m_cursor.y() - sz.height() / 2 + k * 8), sz);
        if (m_items[pg].thumb.isNull()) p.fillRect(r, palette().color(QPalette::Base));
        else p.drawPixmap(r, m_items[pg].thumb);
        p.setPen(palette().color(QPalette::Mid));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }
    p.setOpacity(1.0);
    if (sel.size() > 1) {
        QString t = QString::number(sel.size());
        QRect br = QFontMetrics(font()).boundingRect(t).adjusted(-6, -2, 6, 2);
        br.moveCenter(m_cursor + QPoint(24, -20));
        p.setPen(Qt::NoPen);
        p.setBrush(palette().color(QPalette::Highlight));
        p.drawRoundedRect(br, br.height() / 2.0, br.height() / 2.0);
        p.setPen(palette().color(QPalette::HighlightedText));
        p.drawText(br, Qt::AlignCenter, t);
    }
}

// ------------------------------------------------------------------ mouse
void OrganiseGrid::mousePressEvent(QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    setFocus();
    if (e->button() != Qt::LeftButton) { QAbstractScrollArea::mousePressEvent(e); return; }
    m_press = e->pos();
    m_cursor = e->pos();
    m_pressPage = pageAt(e->pos());
    m_pressWasSelected = m_pressPage >= 0 && m_sel.contains(m_pressPage);
    if (m_pressPage >= 0) {
        Qt::KeyboardModifiers m = e->modifiers();
        // a plain press on an already selected page keeps the selection so that the whole group can be dragged
        if (!(m_pressWasSelected && !(m & (Qt::ControlModifier | Qt::ShiftModifier)))) select(m_pressPage, m);
        else { m_current = m_pressPage; viewport()->update(); }
        m_drag = Drag::Pending;
    } else {
        m_rubberBase = (e->modifiers() & Qt::ControlModifier) ? m_sel : QSet<int>();
        if (!(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) && !m_sel.isEmpty()) { m_sel.clear(); emitSel(); }
        m_rubberOrigin = QPoint(e->pos().x(), e->pos().y() + verticalScrollBar()->value());
        m_rubber = QRect();
        m_drag = Drag::Rubber;
    }
}

void OrganiseGrid::updateDrop(const QPoint& pos) {
    m_dropIndex = insertionIndexAt(pos);
    // markers that would not change the order are still shown, the move itself is skipped
}

void OrganiseGrid::autoScroll() {
    if (m_drag != Drag::Items && m_drag != Drag::Rubber) { m_scrollTimer.stop(); return; }
    int y = m_cursor.y(), h = viewport()->height();
    int dy = y < 36 ? -(36 - y) / 2 - 6 : y > h - 36 ? (y - (h - 36)) / 2 + 6 : 0;
    if (dy == 0) { m_scrollTimer.stop(); return; }
    verticalScrollBar()->setValue(verticalScrollBar()->value() + dy);
    if (m_drag == Drag::Items) updateDrop(m_cursor);
    else rubberSelect();
    viewport()->update();
}

void OrganiseGrid::rubberSelect() {
    int sv = verticalScrollBar()->value();
    QPoint cur(m_cursor.x(), m_cursor.y() + sv);
    m_rubber = QRect(m_rubberOrigin, cur).normalized();
    QSet<int> s = m_rubberBase;
    int c = columns();
    int n = m_items.size();
    int r0 = std::max(0, (m_rubber.top() - margin()) / cellH()), r1 = (m_rubber.bottom() - margin()) / cellH();
    for (int row = r0; row <= r1; ++row) for (int col = 0; col < c; ++col) {
        int i = row * c + col;
        if (i >= n) break;
        QRect t = thumbRect(i).translated(0, sv);
        if (t.intersects(m_rubber)) s.insert(i);
    }
    if (s != m_sel) { m_sel = s; emit selectionChanged(); }
    viewport()->update();
}

void OrganiseGrid::mouseMoveEvent(QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    m_cursor = e->pos();
    if (!(e->buttons() & Qt::LeftButton)) return;
    if (m_drag == Drag::Pending && (e->pos() - m_press).manhattanLength() >= QApplication::startDragDistance()) {
        if (!m_sel.contains(m_pressPage)) select(m_pressPage, Qt::NoModifier);
        m_drag = Drag::Items;
    }
    if (m_drag == Drag::Items) {
        updateDrop(e->pos());
        if (e->pos().y() < 36 || e->pos().y() > viewport()->height() - 36) { if (!m_scrollTimer.isActive()) m_scrollTimer.start(); }
        viewport()->update();
    } else if (m_drag == Drag::Rubber) {
        rubberSelect();
        if (e->pos().y() < 36 || e->pos().y() > viewport()->height() - 36) { if (!m_scrollTimer.isActive()) m_scrollTimer.start(); }
    }
}

void OrganiseGrid::mouseReleaseEvent(QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    if (e->button() != Qt::LeftButton) { QAbstractScrollArea::mouseReleaseEvent(e); return; }
    m_scrollTimer.stop();
    Drag d = m_drag;
    m_drag = Drag::None;
    if (d == Drag::Items) {
        int to = insertionIndexAt(e->pos());
        m_dropIndex = -1;
        moveSelection(to);
    } else if (d == Drag::Pending) {
        // a click without dragging on a selected page: collapse to it (unless modifiers were used)
        if (m_pressWasSelected && !(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) select(m_pressPage, Qt::NoModifier);
    }
    m_rubber = QRect();
    m_dropIndex = -1;
    viewport()->update();
}

void OrganiseGrid::mouseDoubleClickEvent(QMouseEvent* e) {
    int p = pageAt(e->pos());
    if (p >= 0) emit pageActivated(p);
}

void OrganiseGrid::wheelEvent(QWheelEvent* e) {
    if (e->modifiers() & Qt::ControlModifier) {
        setThumbSize(m_thumb + (e->angleDelta().y() > 0 ? 20 : -20));
        e->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(e);
}

void OrganiseGrid::contextMenuEvent(QContextMenuEvent* e) {
    if (e->reason() == QContextMenuEvent::Mouse) {
        int p = pageAt(e->pos());
        if (p >= 0 && !m_sel.contains(p)) select(p, Qt::NoModifier);
        emit contextMenuRequested(e->globalPos());
    } else {
        QRect r = m_items.isEmpty() ? QRect() : cellRect(m_current);
        emit contextMenuRequested(viewport()->mapToGlobal(r.center()));
    }
    e->accept();
}

// ------------------------------------------------------------------ keyboard
bool OrganiseGrid::event(QEvent* e) {
    // Ctrl+A is also the window-wide "select all text" command: while the grid has focus it selects pages.
    if (e->type() == QEvent::ShortcutOverride) {
        auto* k = static_cast<QKeyEvent*>(e);
        if ((k->modifiers() & Qt::ControlModifier) && k->key() == Qt::Key_A) { e->accept(); return true; }
    }
    return QAbstractScrollArea::event(e);
}

void OrganiseGrid::keyPressEvent(QKeyEvent* e) {
    perf::LatencyMeter::instance().begin("key");
    const Qt::KeyboardModifiers m = e->modifiers();
    const int key = e->key();
    int n = m_items.size(), c = columns();
    if (n == 0) { QAbstractScrollArea::keyPressEvent(e); return; }
    bool alt = m & Qt::AltModifier, ctrl = m & Qt::ControlModifier, shift = m & Qt::ShiftModifier;
    if (alt && !ctrl) {
        int d = 0;
        if (key == Qt::Key_Left) d = -1; else if (key == Qt::Key_Right) d = 1;
        else if (key == Qt::Key_Up) d = -c; else if (key == Qt::Key_Down) d = c;
        if (d) { moveSelectionBy(d); e->accept(); return; }
    }
    int target = -1;
    switch (key) {
    case Qt::Key_Left: target = m_current - 1; break;
    case Qt::Key_Right: target = m_current + 1; break;
    case Qt::Key_Up: target = m_current - c; break;
    case Qt::Key_Down: target = m_current + c; break;
    case Qt::Key_Home: target = 0; break;
    case Qt::Key_End: target = n - 1; break;
    case Qt::Key_PageUp: target = m_current - c * std::max(1, viewport()->height() / cellH()); break;
    case Qt::Key_PageDown: target = m_current + c * std::max(1, viewport()->height() / cellH()); break;
    default: break;
    }
    if (target >= 0 || (key == Qt::Key_Left || key == Qt::Key_Up || key == Qt::Key_PageUp || key == Qt::Key_Home)) {
        target = std::clamp(target, 0, n - 1);
        if (ctrl && !shift) { m_current = target; ensureVisible(target); viewport()->update(); }
        else setCurrent(target, shift);
        e->accept();
        return;
    }
    if (key == Qt::Key_Down || key == Qt::Key_Right || key == Qt::Key_End || key == Qt::Key_PageDown) { e->accept(); return; }
    if (ctrl && key == Qt::Key_A) { selectAll(); e->accept(); return; }
    if (key == Qt::Key_Escape) { selectNone(); e->accept(); return; }
    if (key == Qt::Key_Space) { select(m_current, Qt::ControlModifier); e->accept(); return; }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) { emit pageActivated(m_current); e->accept(); return; }
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace) { deleteSelection(); e->accept(); return; }
    if (ctrl && key == Qt::Key_D) { duplicateSelection(); e->accept(); return; }
    if (!ctrl && !alt && key == Qt::Key_R) { rotateSelection(shift ? -90 : 90); e->accept(); return; }
    QAbstractScrollArea::keyPressEvent(e);
}

// ------------------------------------------------------------------ drops from the file manager
QList<QUrl> OrganiseGrid::pdfUrls(const QMimeData* md) const {
    QList<QUrl> out;
    if (!md || !md->hasUrls()) return out;
    for (const QUrl& u : md->urls()) if (u.isLocalFile() && u.toLocalFile().endsWith(".pdf", Qt::CaseInsensitive)) out << u;
    return out;
}
void OrganiseGrid::dragEnterEvent(QDragEnterEvent* e) {
    if (!pdfUrls(e->mimeData()).isEmpty()) { e->acceptProposedAction(); m_drag = Drag::None; }
}
void OrganiseGrid::dragMoveEvent(QDragMoveEvent* e) {
    if (pdfUrls(e->mimeData()).isEmpty()) return;
    e->acceptProposedAction();
    m_drag = Drag::Items;
    m_cursor = e->position().toPoint();
    updateDrop(m_cursor);
    viewport()->update();
}
void OrganiseGrid::dragLeaveEvent(QDragLeaveEvent*) { m_drag = Drag::None; m_dropIndex = -1; viewport()->update(); }
void OrganiseGrid::dropEvent(QDropEvent* e) {
    auto urls = pdfUrls(e->mimeData());
    int at = insertionIndexAt(e->position().toPoint());
    m_drag = Drag::None; m_dropIndex = -1; viewport()->update();
    if (urls.isEmpty()) return;
    QStringList files;
    for (const QUrl& u : urls) files << u.toLocalFile();
    e->acceptProposedAction();
    emit filesDropped(files, at);
}

} // namespace folio
