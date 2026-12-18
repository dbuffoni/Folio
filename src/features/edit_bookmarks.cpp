// Bookmark editor model (FR-EDT-11, FR-EDT-27).
#include "features/edit_bookmarks.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"

namespace folio::edit {

BookmarkModel::BookmarkModel(DocumentPage* p) : QAbstractListModel(p), m_page(p) {
    connect(p->doc(), &PdfDoc::changed, this, [this] { if (!m_saving) reload(); });
    reload();
}

QHash<int, QByteArray> BookmarkModel::roleNames() const {
    return {{TitleRole, "title"}, {DepthRole, "depth"}, {PageRole, "page"}, {UriRole, "uri"}, {TipRole, "tip"}};
}
QVariant BookmarkModel::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_ptr.size()) return {};
    const BNode& n = *m_ptr[idx.row()];
    switch (role) {
    case TitleRole: return n.title.isEmpty() ? tr("(untitled)") : n.title;
    case DepthRole: return m_rows[idx.row()].size() - 1;
    case PageRole: return n.page;
    case UriRole: return n.uri;
    case TipRole: return n.page >= 0 ? tr("Page %1").arg(n.page + 1) : n.uri;
    }
    return {};
}

void BookmarkModel::flatten(const QVector<BNode>& v, Path prefix) {
    for (int i = 0; i < v.size(); ++i) {
        Path p = prefix; p << i;
        m_rows << p; m_ptr << &v[i];
        flatten(v[i].kids, p);
    }
}
void BookmarkModel::rebuild() {
    beginResetModel();
    m_rows.clear(); m_ptr.clear();
    flatten(m_nodes, {});
    endResetModel();
    emit countChanged();
}
void BookmarkModel::reload() {
    const Path cur = currentPath();
    try { m_nodes = loadOutline(*m_page->doc()); } catch (...) { m_nodes.clear(); }
    rebuild();
    selectPath(cur);
}
void BookmarkModel::selectPath(const Path& p) {
    int row = -1;
    if (!p.isEmpty()) {
        row = m_rows.indexOf(p);
        if (row < 0) {   // the row is gone: keep a neighbour selected
            Path q = p;
            while (!q.isEmpty() && row < 0) {
                row = m_rows.indexOf(q);
                if (row < 0) { if (q.last() > 0) q.last()--; else q.removeLast(); }
            }
        }
    }
    if (row != m_current) { m_current = row; emit currentChanged(); }
}
void BookmarkModel::select(int row) {
    row = row < 0 || row >= m_rows.size() ? -1 : row;
    if (row != m_current) { m_current = row; emit currentChanged(); }
}
QString BookmarkModel::titleAt(int row) const { return row >= 0 && row < m_ptr.size() ? m_ptr[row]->title : QString(); }

void BookmarkModel::save(const QString& label, const Path& sel) {
    m_saving = true;
    try { saveOutline(*m_page->doc(), m_nodes, label); }
    catch (const std::exception& e) { if (m_page->window()) m_page->window()->error(tr("The bookmarks could not be saved."), QString::fromUtf8(e.what())); }
    m_saving = false;
    try { m_nodes = loadOutline(*m_page->doc()); } catch (...) { m_nodes.clear(); }
    rebuild();
    selectPath(sel);
}

void BookmarkModel::activate(int row) {
    select(row);
    if (row < 0 || row >= m_ptr.size()) return;
    perf::LatencyMeter::instance().begin("mouse");
    const int pg = m_ptr[row]->page;
    if (pg >= 0) m_page->view()->goToPage(pg);
}
void BookmarkModel::addAtCurrentPage() {
    const int pg = m_page->view()->currentPage();
    bool ok = true;
    auto* w = m_page->window();
    const QString title = w->inputText(tr("Add bookmark"), tr("Title:"), tr("Page %1").arg(pg + 1), false, &ok);
    if (!ok) return;
    const Path np = addNode(m_nodes, currentPath(), title.isEmpty() ? tr("Page %1").arg(pg + 1) : title, pg);
    save(tr("Add bookmark"), np);
}
void BookmarkModel::renameCurrent() {
    const Path p = currentPath();
    BNode* b = p.isEmpty() ? nullptr : nodeAt(m_nodes, p);
    if (!b) return;
    bool ok = false;
    const QString t = m_page->window()->inputText(tr("Rename bookmark"), tr("Title:"), b->title, false, &ok);
    if (!ok) return;
    b->title = t; b->titleChanged = true;
    save(tr("Rename bookmark"), p);
}
void BookmarkModel::deleteCurrent() {
    const Path p = currentPath();
    if (p.isEmpty()) return;
    if (removeNode(m_nodes, p)) save(tr("Delete bookmark"), p);
}
void BookmarkModel::indent(bool in) {
    Path p = currentPath();
    if (p.isEmpty()) return;
    if (!(in ? indentNode(m_nodes, p) : outdentNode(m_nodes, p))) return;
    save(in ? tr("Indent bookmark") : tr("Outdent bookmark"), p);
}
void BookmarkModel::moveCurrent(int delta) {
    Path p = currentPath();
    if (p.isEmpty()) return;
    if (!moveNode(m_nodes, p, delta)) return;
    save(tr("Move bookmark"), p);
}
bool BookmarkModel::dropMove(int from, int to, int zone) {
    perf::LatencyMeter::instance().begin("mouse");
    if (from < 0 || from >= m_rows.size() || to < 0 || to >= m_rows.size() || from == to) return false;
    const Path f = m_rows[from], t = m_rows[to];
    Path parent; int index = 0;
    if (zone == 1) { parent = t; index = m_ptr[to]->kids.size(); }
    else { parent = t.mid(0, t.size() - 1); index = t.last() + (zone == 2 ? 1 : 0); }
    Path result;
    if (!moveNodeTo(m_nodes, f, parent, index, &result)) return false;
    save(tr("Move bookmark"), result.isEmpty() ? f : result);
    return true;
}

} // namespace folio::edit
