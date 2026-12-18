#include "features/organise_grid.h"
#include "core/organise_ops.h"
#include "ui/actionlist.h"
#include "ui/perf.h"
#include <QQuickWindow>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace folio {
namespace {
QString paperName(QSizeF s) {
    double a = std::min(s.width(), s.height()), b = std::max(s.width(), s.height());
    struct P { const char* n; double w, h; };
    static const P papers[] = {{"A5", 419.5, 595.3}, {"A4", 595.3, 841.9}, {"A3", 841.9, 1190.6}, {"Letter", 612, 792}, {"Legal", 612, 1008}};
    for (const auto& p : papers) if (std::abs(a - p.w) < 3 && std::abs(b - p.h) < 3) return QString::fromLatin1(p.n);
    return {};
}
} // namespace

OrganiseGrid::OrganiseGrid(PdfDoc* doc, int docId, QObject* parent) : QAbstractListModel(parent), m_doc(doc), m_docId(docId) {
    m_wantEpoch = std::make_shared<std::atomic<quint64>>(m_epoch);
    m_pool.setMaxThreadCount(1);
    m_items.resize(doc->pageCount());
    for (Item& it : m_items) it.token = newToken();
    connect(doc, &PdfDoc::changed, this, &OrganiseGrid::onDocChanged);
    requestSizes();
}

OrganiseGrid::~OrganiseGrid() {
    m_wantEpoch->store(~quint64(0));
    m_pool.clear();
    m_pool.waitForDone();
}

QObject* OrganiseGrid::contextMenu() const { return m_ctx.data(); }

QHash<int, QByteArray> OrganiseGrid::roleNames() const {
    return {{PageRole, "pageNumber"}, {SelectedRole, "selected"}, {TokenRole, "token"}, {BadgeRole, "badge"},
            {RotationRole, "rotation"}, {AspectRole, "aspect"}, {CurrentRole, "isCurrent"}};
}

QVariant OrganiseGrid::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_items.size()) return {};
    const int i = idx.row();
    switch (role) {
    case PageRole: return i + 1;
    case SelectedRole: return m_sel.contains(i);
    case TokenRole: return QString::number(m_items[i].token);
    case BadgeRole: return m_mixed ? sizeBadge(i) : QString();
    case RotationRole: try { return m_doc->pageRotation(i) % 360; } catch (...) { return 0; }
    case AspectRole: { const QSizeF s = m_items[i].size; return s.isValid() ? s.width() / s.height() : 0.0; }
    case CurrentRole: return i == m_current;
    default: return {};
    }
}

QString OrganiseGrid::sizeBadge(int page) const {
    if (page < 0 || page >= m_items.size() || !m_items[page].size.isValid()) return {};
    QSizeF s = m_items[page].size;
    QString n = paperName(s);
    if (n.isEmpty()) n = QStringLiteral("%1×%2 mm").arg(int(std::round(s.width() * 25.4 / 72))).arg(int(std::round(s.height() * 25.4 / 72)));
    return n;
}

void OrganiseGrid::setThumbSize(int px) {
    px = std::clamp(px, kMinThumb, kMaxThumb);
    if (px == m_thumb) return;
    m_thumb = px;
    emit thumbSizeChanged();
}

void OrganiseGrid::inputEvent(const QString& kind) {
    perf::LatencyMeter::instance().begin(kind.toLatin1().constData());
    if (!m_window) return;
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(m_window.data(), &QQuickWindow::frameSwapped, this, [conn, this] {
        QObject::disconnect(*conn);
        perf::LatencyMeter::instance().done();
    });
    m_window->update();
}

// ------------------------------------------------------------------ sizes
void OrganiseGrid::recomputeAspect() {
    double a = 0;
    bool known = false, mixed = false;
    QSizeF first;
    for (const Item& it : m_items) {
        if (!it.size.isValid()) continue;
        if (!known) first = it.size;
        known = true;
        a = std::max(a, it.size.height() / it.size.width());
        if (std::abs(it.size.width() - first.width()) > 1 || std::abs(it.size.height() - first.height()) > 1) mixed = true;
    }
    const double asp = known ? std::clamp(a, 0.7, 1.6) : 1.414;
    if (asp != m_aspect || mixed != m_mixed) {
        m_aspect = asp;
        const bool badgeChange = mixed != m_mixed;
        m_mixed = mixed;
        emit layoutChanged();
        if (badgeChange && !m_items.isEmpty()) emit dataChanged(index(0), index(int(m_items.size()) - 1), {BadgeRole});
    }
}

void OrganiseGrid::requestSizes() {
    const quint64 epoch = m_epoch;
    const PdfDoc* doc = m_doc;
    const int n = int(m_items.size());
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
    if (!sizes.isEmpty()) emit dataChanged(index(sizes.first().first), index(std::min(int(m_items.size()) - 1, sizes.last().first)), {AspectRole, BadgeRole});
    recomputeAspect();
}

// ------------------------------------------------------------------ document changes
void OrganiseGrid::touch(int p) {
    if (p < 0 || p >= m_items.size()) return;
    m_items[p].token = newToken();
    try { m_items[p].size = m_doc->pageSize(p); } catch (...) {}
    emit dataChanged(index(p), index(p));
}

void OrganiseGrid::onDocChanged(const QList<int>& pages) {
    if (m_internal > 0) return;
    const int n = m_doc->pageCount();
    if (pages.isEmpty() || n != m_items.size()) {
        ++m_epoch;
        m_wantEpoch->store(m_epoch);
        beginResetModel();
        const bool countChangedNow = n != m_items.size();
        m_items.clear();
        m_items.resize(n);
        for (Item& it : m_items) it.token = newToken();
        const int selBefore = int(m_sel.size());
        for (int p : QList<int>(m_sel.begin(), m_sel.end())) if (p >= n) m_sel.remove(p);
        m_current = std::clamp(m_current, 0, std::max(0, n - 1));
        endResetModel();
        if (countChangedNow) emit countChanged();
        if (selBefore != m_sel.size()) emit selectionChanged();
        requestSizes();
        recomputeAspect();
    } else {
        for (int p : pages) touch(p);
        recomputeAspect();
    }
}

void OrganiseGrid::applyOp(const std::function<void()>& op) {
    ++m_internal;
    try { op(); } catch (...) { --m_internal; throw; }
    --m_internal;
}

void OrganiseGrid::removeRows(const QList<int>& rows) {
    // contiguous runs, from the end so that earlier indices stay valid
    int i = int(rows.size()) - 1;
    while (i >= 0) {
        int last = rows[i], first = last;
        while (i > 0 && rows[i - 1] == first - 1) { --i; first = rows[i]; }
        beginRemoveRows({}, first, last);
        m_items.remove(first, last - first + 1);
        endRemoveRows();
        --i;
    }
    emit countChanged();
}

void OrganiseGrid::insertItems(int at, int count) {
    beginInsertRows({}, at, at + count - 1);
    QVector<Item> fresh(count);
    for (int k = 0; k < count; ++k) {
        fresh[k].token = newToken();
        try { fresh[k].size = m_doc->pageSize(at + k); } catch (...) {}
    }
    m_items.insert(at, count, Item());
    for (int k = 0; k < count; ++k) m_items[at + k] = fresh[k];
    endInsertRows();
    emit countChanged();
}

void OrganiseGrid::permute(const QVector<int>& newToOld, int from, int to) {
    QVector<Item> items;
    items.reserve(newToOld.size());
    for (int old : newToOld) items.push_back(m_items[old]);
    m_items = items;
    if (to >= from) emit dataChanged(index(from), index(to));
}

// ------------------------------------------------------------------ selection
QList<int> OrganiseGrid::selection() const {
    QList<int> l(m_sel.begin(), m_sel.end());
    std::sort(l.begin(), l.end());
    return l;
}

void OrganiseGrid::emitSel(const QSet<int>& before) {
    QSet<int> diff = before;
    diff.unite(m_sel);
    QSet<int> same = before;
    same.intersect(m_sel);
    diff.subtract(same);
    for (int p : diff) if (p >= 0 && p < m_items.size()) emit dataChanged(index(p), index(p), {SelectedRole});
    emit selectionChanged();
}

void OrganiseGrid::setSel(const QSet<int>& s) {
    if (s == m_sel) return;
    const QSet<int> before = m_sel;
    m_sel = s;
    emitSel(before);
}

void OrganiseGrid::setCurrent(int page) {
    page = std::clamp(page, 0, std::max(0, int(m_items.size()) - 1));
    if (page == m_current) return;
    const int old = m_current;
    m_current = page;
    if (old < m_items.size()) emit dataChanged(index(old), index(old), {CurrentRole});
    if (page < m_items.size()) emit dataChanged(index(page), index(page), {CurrentRole});
    emit currentChanged();
}

void OrganiseGrid::setSelection(const QList<int>& pages, bool keepAnchor) {
    QSet<int> s;
    for (int p : pages) if (p >= 0 && p < m_items.size()) s.insert(p);
    if (!s.isEmpty() && !keepAnchor) { m_anchor = *std::min_element(s.begin(), s.end()); setCurrent(m_anchor); }
    setSel(s);
}
void OrganiseGrid::selectAll() { setSelection(organise::allPages(int(m_items.size())), true); }
void OrganiseGrid::selectNone() { setSelection({}, true); }
void OrganiseGrid::selectOdd() { setSelection(organise::oddPages(int(m_items.size())), true); }
void OrganiseGrid::selectEven() { setSelection(organise::evenPages(int(m_items.size())), true); }
void OrganiseGrid::invertSelection() {
    QList<int> l;
    for (int i = 0; i < m_items.size(); ++i) if (!m_sel.contains(i)) l << i;
    setSelection(l, true);
}

void OrganiseGrid::press(int page, int mods) {
    if (page < 0 || page >= m_items.size()) return;
    const bool shift = mods & Qt::ShiftModifier, ctrl = mods & Qt::ControlModifier;
    m_pressWasSelected = m_sel.contains(page);
    if (m_pressWasSelected && !shift && !ctrl) { setCurrent(page); return; }   // keep the group so that it can be dragged
    QSet<int> s;
    if (shift) {
        const int a = std::min(m_anchor, page), b = std::max(m_anchor, page);
        if (ctrl) s = m_sel;
        for (int i = a; i <= b; ++i) s.insert(i);
    } else if (ctrl) {
        s = m_sel;
        if (s.contains(page)) s.remove(page); else s.insert(page);
        m_anchor = page;
    } else {
        s = {page};
        m_anchor = page;
    }
    setCurrent(page);
    setSel(s);
}

void OrganiseGrid::clickRelease(int page, int mods) {
    if (page < 0 || page >= m_items.size()) return;
    if (m_pressWasSelected && !(mods & (Qt::ControlModifier | Qt::ShiftModifier))) { m_anchor = page; setSel({page}); }
}

void OrganiseGrid::moveCurrent(int target, bool extend, bool keepSelection) {
    if (m_items.isEmpty()) return;
    target = std::clamp(target, 0, int(m_items.size()) - 1);
    if (keepSelection) { setCurrent(target); }
    else if (extend) {
        const int a = std::min(m_anchor, target), b = std::max(m_anchor, target);
        QSet<int> s;
        for (int i = a; i <= b; ++i) s.insert(i);
        setCurrent(target);
        setSel(s);
    } else {
        m_anchor = target;
        setCurrent(target);
        setSel({target});
    }
    ensureVisible(target);
}

void OrganiseGrid::toggleCurrent() {
    if (m_items.isEmpty()) return;
    QSet<int> s = m_sel;
    if (s.contains(m_current)) s.remove(m_current); else s.insert(m_current);
    m_anchor = m_current;
    setSel(s);
}

void OrganiseGrid::startRubber(bool additive) {
    m_rubberBase = additive ? m_sel : QSet<int>();
    if (!additive) setSel({});
}
void OrganiseGrid::rubberSelect(const QList<int>& pages) {
    QSet<int> s = m_rubberBase;
    for (int p : pages) if (p >= 0 && p < m_items.size()) s.insert(p);
    setSel(s);
}

void OrganiseGrid::showContextMenu(int page, double x, double y) {
    if (page >= 0 && page < m_items.size() && !m_sel.contains(page)) { m_anchor = page; setCurrent(page); setSel({page}); }
    emit contextMenuRequested(x, y);
}

void OrganiseGrid::dropFiles(const QList<QUrl>& urls, int at) {
    QStringList files;
    for (const QUrl& u : urls) if (u.isLocalFile()) files << u.toLocalFile();
    if (!files.isEmpty()) emit filesDropped(files, std::clamp(at, 0, int(m_items.size())));
}

// ------------------------------------------------------------------ operations
bool OrganiseGrid::rotateSelection(int deg) {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    try { applyOp([&] { m_doc->rotatePages(sel, deg); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    for (int p : sel) touch(p);
    recomputeAspect();
    emit done(tr("Rotated %n page(s)", nullptr, int(sel.size())));
    return true;
}

bool OrganiseGrid::deleteSelection() {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    if (sel.size() >= m_items.size()) { emit refused(tr("A document needs at least one page: not every page can be deleted.")); return false; }
    try { applyOp([&] { m_doc->deletePages(sel); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    const QSet<int> before = m_sel;
    m_sel.clear();
    removeRows(sel);
    m_current = m_anchor = std::min(sel.first(), int(m_items.size()) - 1);
    emit currentChanged();
    emit selectionChanged();
    Q_UNUSED(before)
    if (!m_items.isEmpty()) emit dataChanged(index(0), index(int(m_items.size()) - 1), {SelectedRole, CurrentRole, PageRole});
    recomputeAspect();
    emit done(tr("Deleted %n page(s)", nullptr, int(sel.size())));
    return true;
}

bool OrganiseGrid::duplicateSelection() {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    try { applyOp([&] { organise::duplicatePages(*m_doc, sel); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QList<int> fresh;
    for (int k = 0; k < sel.size(); ++k) fresh << sel[k] + 1 + k;
    m_sel.clear();
    for (int f : fresh) insertItems(f, 1);
    m_sel = QSet<int>(fresh.begin(), fresh.end());
    m_current = m_anchor = fresh.first();
    emit currentChanged();
    emit selectionChanged();
    emit dataChanged(index(0), index(int(m_items.size()) - 1), {SelectedRole, CurrentRole, PageRole});
    emit done(tr("Duplicated %n page(s)", nullptr, int(sel.size())));
    return true;
}

bool OrganiseGrid::moveSelection(int to) {
    QList<int> sel = selection();
    if (sel.isEmpty()) return false;
    QVector<int> order = organise::movedOrder(int(m_items.size()), sel, to);
    int lo = int(order.size()), hi = -1;
    for (int i = 0; i < order.size(); ++i) if (order[i] != i) { lo = std::min(lo, i); hi = std::max(hi, i); }
    if (hi < 0) return false;
    try { applyOp([&] { m_doc->movePages(sel, to); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    const QSet<int> moved(sel.begin(), sel.end());
    permute(order, lo, hi);
    QSet<int> ns;
    for (int i = 0; i < order.size(); ++i) if (moved.contains(order[i])) ns.insert(i);
    m_sel = ns;
    m_current = m_anchor = *std::min_element(ns.begin(), ns.end());
    emit currentChanged();
    emit selectionChanged();
    emit dataChanged(index(0), index(int(m_items.size()) - 1), {SelectedRole, CurrentRole});
    ensureVisible(m_current);
    emit done(tr("Moved %n page(s)", nullptr, int(sel.size())));
    return true;
}

bool OrganiseGrid::moveSelectionBy(int delta) {
    QList<int> sel = selection();
    if (sel.isEmpty() || delta == 0) return false;
    const int n = int(m_items.size());
    const int to = delta < 0 ? std::max(0, sel.first() + delta) : std::min(n, sel.last() + 1 + delta);
    return moveSelection(to);
}

bool OrganiseGrid::insertBlankAt(int at, int count, QSizeF size) {
    at = std::clamp(at, 0, int(m_items.size()));
    try { applyOp([&] { organise::insertBlankPages(*m_doc, at, count, size); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    insertItems(at, count);
    QSet<int> s;
    for (int k = 0; k < count; ++k) s.insert(at + k);
    m_sel = s;
    m_current = m_anchor = at;
    emit currentChanged();
    emit selectionChanged();
    emit dataChanged(index(0), index(int(m_items.size()) - 1), {SelectedRole, CurrentRole, PageRole});
    recomputeAspect();
    ensureVisible(m_current);
    emit done(tr("Inserted %n blank page(s)", nullptr, count));
    return true;
}

bool OrganiseGrid::importFrom(PdfDoc& src, const QList<int>& srcPages, int at) {
    at = std::clamp(at, 0, int(m_items.size()));
    if (srcPages.isEmpty()) return false;
    try { applyOp([&] { organise::importPages(*m_doc, src, srcPages, at); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    const int count = int(srcPages.size());
    insertItems(at, count);
    QSet<int> s;
    for (int k = 0; k < count; ++k) s.insert(at + k);
    m_sel = s;
    m_current = m_anchor = at;
    emit currentChanged();
    emit selectionChanged();
    emit dataChanged(index(0), index(int(m_items.size()) - 1), {SelectedRole, CurrentRole, PageRole});
    recomputeAspect();
    ensureVisible(m_current);
    emit done(tr("Inserted %n page(s)", nullptr, count));
    return true;
}

bool OrganiseGrid::reversePages() {
    QList<int> sel = selection();
    const int n = int(m_items.size());
    if (n < 2) return false;
    QVector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    const bool part = sel.size() >= 2;
    if (part) for (int i = 0; i < sel.size(); ++i) order[sel[i]] = sel[sel.size() - 1 - i];
    else std::reverse(order.begin(), order.end());
    try { applyOp([&] { organise::reversePages(*m_doc, part ? sel : QList<int>{}); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    QSet<int> ns;
    if (part) ns = m_sel;
    else for (int p : m_sel) ns.insert(n - 1 - p);
    permute(order, 0, n - 1);
    m_sel = ns;
    emit selectionChanged();
    emit dataChanged(index(0), index(n - 1), {SelectedRole});
    emit done(part ? tr("Reversed %n selected page(s)", nullptr, int(sel.size())) : tr("Reversed the page order"));
    return true;
}

bool OrganiseGrid::replaceSelection(PdfDoc& src, const QList<int>& srcPages) {
    QList<int> sel = selection();
    if (sel.isEmpty() || srcPages.isEmpty()) return false;
    try { applyOp([&] { organise::replacePages(*m_doc, sel, src, srcPages); }); }
    catch (const std::exception& e) { emit refused(QString::fromUtf8(e.what())); return false; }
    // the document is the truth: rebuild the rows (rare operation)
    const int n = m_doc->pageCount();
    beginResetModel();
    m_items.clear();
    m_items.resize(n);
    for (Item& it : m_items) it.token = newToken();
    m_sel.clear();
    const int first = sel.first();
    for (int k = 0; k < srcPages.size() && first + k < n; ++k) m_sel.insert(first + k);
    m_current = m_anchor = std::min(first, n - 1);
    ++m_epoch;
    m_wantEpoch->store(m_epoch);
    endResetModel();
    emit countChanged();
    emit currentChanged();
    emit selectionChanged();
    requestSizes();
    recomputeAspect();
    emit done(tr("Replaced %n page(s)", nullptr, int(sel.size())));
    return true;
}

} // namespace folio
