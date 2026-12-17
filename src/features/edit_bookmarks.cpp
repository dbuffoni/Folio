// Bookmark editor sidebar (FR-EDT-11, FR-EDT-27).
#include "core/edit_outline.h"
#include "features/edit_bookmarks.h"
#include "ui/icons.h"
#include <QDropEvent>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QToolButton>
#include <QVBoxLayout>

namespace folio::edit {

namespace {
class BTree : public QTreeWidget {
public:
    std::function<void(const Path&, const Path&, int)> onMove;
    using QTreeWidget::QTreeWidget;
protected:
    void dropEvent(QDropEvent* e) override {
        QTreeWidgetItem* src = currentItem();
        QTreeWidgetItem* tgt = itemAt(e->position().toPoint());
        if (!src) { e->ignore(); return; }
        auto pathOf = [](QTreeWidgetItem* it) { Path p; for (; it; it = it->parent()) { QTreeWidgetItem* par = it->parent(); p.prepend(par ? par->indexOfChild(it) : it->treeWidget()->indexOfTopLevelItem(it)); } return p; };
        Path from = pathOf(src), parent; int index = 0;
        if (!tgt) { index = topLevelItemCount(); }
        else {
            Path t = pathOf(tgt);
            switch (dropIndicatorPosition()) {
            case OnItem: parent = t; index = tgt->childCount(); break;
            case AboveItem: parent = t.mid(0, t.size() - 1); index = t.last(); break;
            case BelowItem: parent = t.mid(0, t.size() - 1); index = t.last() + 1; break;
            default: e->ignore(); return;
            }
        }
        e->accept();
        if (onMove) onMove(from, parent, index);
    }
};
} // namespace


struct PaneState { QVector<BNode> nodes; };
static QHash<const BookmarkPane*, PaneState>& states() { static QHash<const BookmarkPane*, PaneState> s; return s; }

BookmarkPane::BookmarkPane(DocumentPage* p) : m_page(p) {
    setObjectName("edit-bookmark-pane");
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);
    auto* row = new QHBoxLayout;
    auto mk = [&](const QString& text, const QString& icon, auto fn) {
        auto* b = new QToolButton; b->setIcon(icons::get(icon)); b->setText(text); b->setToolTip(text); b->setAccessibleName(text);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        connect(b, &QToolButton::clicked, this, fn); row->addWidget(b); return b;
    };
    mk(tr("Add bookmark at the current page"), "bookmark-plus", [this] { addAtCurrentPage(); });
    mk(tr("Rename bookmark (F2)"), "pencil", [this] { renameCurrent(); });
    mk(tr("Delete bookmark"), "trash-2", [this] { deleteCurrent(); });
    mk(tr("Indent (Alt+Right)"), "arrow-right", [this] { indent(true); });
    mk(tr("Outdent (Alt+Left)"), "arrow-left", [this] { indent(false); });
    mk(tr("Move up (Alt+Up)"), "arrow-up", [this] { moveCurrent(-1); });
    mk(tr("Move down (Alt+Down)"), "arrow-down", [this] { moveCurrent(1); });
    row->addStretch();
    lay->addLayout(row);
    auto* t = new BTree;
    m_tree = t;
    m_tree->setHeaderHidden(true);
    m_tree->setAccessibleName(tr("Bookmarks"));
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lay->addWidget(m_tree, 1);
    t->onMove = [this](const Path& from, const Path& parent, int index) {
        auto& n = states()[this].nodes;
        if (moveNodeTo(n, from, parent, index)) save(tr("Move bookmark"));
    };
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* it) {
        int pg = it->data(0, Qt::UserRole + 1).toInt();
        if (pg >= 0) m_page->view()->goToPage(pg);
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) { Q_UNUSED(it) renameCurrent(); });
    m_tree->installEventFilter(this);
    // shortcuts scoped to the tree
    auto sc = [this](const QKeySequence& k, auto fn) { auto* a = new QAction(this); a->setShortcut(k); a->setShortcutContext(Qt::WidgetWithChildrenShortcut); connect(a, &QAction::triggered, this, fn); addAction(a); };
    sc(Qt::Key_F2, [this] { renameCurrent(); });
    sc(Qt::Key_Delete, [this] { deleteCurrent(); });
    sc(QKeySequence(Qt::ALT | Qt::Key_Right), [this] { indent(true); });
    sc(QKeySequence(Qt::ALT | Qt::Key_Left), [this] { indent(false); });
    sc(QKeySequence(Qt::ALT | Qt::Key_Up), [this] { moveCurrent(-1); });
    sc(QKeySequence(Qt::ALT | Qt::Key_Down), [this] { moveCurrent(1); });
    connect(p->doc(), &PdfDoc::changed, this, [this] { if (!m_saving) reload(); });
    reload();
}

static void fill(QTreeWidgetItem* parent, QTreeWidget* tree, const QVector<BNode>& v) {
    for (const BNode& n : v) {
        auto* it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
        it->setText(0, n.title.isEmpty() ? QObject::tr("(untitled)") : n.title);
        it->setData(0, Qt::UserRole + 1, n.page);
        it->setToolTip(0, n.page >= 0 ? QObject::tr("Page %1").arg(n.page + 1) : n.uri);
        fill(it, tree, n.kids);
        it->setExpanded(true);
    }
}
void BookmarkPane::reload() {
    Path cur = currentPath();
    try { states()[this].nodes = loadOutline(*m_page->doc()); } catch (...) { states()[this].nodes.clear(); }
    m_tree->clear();
    fill(nullptr, m_tree, states()[this].nodes);
    if (!cur.isEmpty()) selectPath(cur);
}
Path BookmarkPane::currentPath() const {
    Path p;
    for (QTreeWidgetItem* it = m_tree->currentItem(); it; it = it->parent())
        p.prepend(it->parent() ? it->parent()->indexOfChild(it) : m_tree->indexOfTopLevelItem(it));
    return p;
}
void BookmarkPane::selectPath(const Path& p) {
    QTreeWidgetItem* it = nullptr;
    for (int i : p) {
        it = it ? (i < it->childCount() ? it->child(i) : nullptr) : (i < m_tree->topLevelItemCount() ? m_tree->topLevelItem(i) : nullptr);
        if (!it) return;
    }
    if (it) m_tree->setCurrentItem(it);
}
void BookmarkPane::save(const QString& label) {
    m_saving = true;
    Path cur = currentPath();
    try { saveOutline(*m_page->doc(), states()[this].nodes, label); }
    catch (const std::exception& e) { if (m_page->window()) m_page->window()->error(tr("The bookmarks could not be saved."), QString::fromUtf8(e.what())); }
    m_saving = false;
    reload();
}
int BookmarkPane::count() const { return countAll(states()[this].nodes); }
void BookmarkPane::addAtCurrentPage() {
    auto& n = states()[this].nodes;
    int pg = m_page->view()->currentPage();
    bool ok = true;
    QString title = QInputDialog::getText(this, tr("Add bookmark"), tr("Title:"), QLineEdit::Normal, tr("Page %1").arg(pg + 1), &ok);
    if (!ok) return;
    Path after = currentPath();
    Path np = addNode(n, after, title.isEmpty() ? tr("Page %1").arg(pg + 1) : title, pg);
    save(tr("Add bookmark"));
    selectPath(np);
}
void BookmarkPane::renameCurrent() {
    Path p = currentPath();
    auto& n = states()[this].nodes;
    BNode* b = p.isEmpty() ? nullptr : nodeAt(n, p);
    if (!b) return;
    bool ok = false;
    QString t = QInputDialog::getText(this, tr("Rename bookmark"), tr("Title:"), QLineEdit::Normal, b->title, &ok);
    if (!ok) return;
    b->title = t; b->titleChanged = true;
    save(tr("Rename bookmark"));
}
void BookmarkPane::deleteCurrent() {
    Path p = currentPath();
    if (p.isEmpty()) return;
    if (removeNode(states()[this].nodes, p)) save(tr("Delete bookmark"));
}
void BookmarkPane::indent(bool in) {
    Path p = currentPath();
    if (p.isEmpty()) return;
    bool ok = in ? indentNode(states()[this].nodes, p) : outdentNode(states()[this].nodes, p);
    if (!ok) return;
    save(in ? tr("Indent bookmark") : tr("Outdent bookmark"));
    selectPath(p);
}
void BookmarkPane::moveCurrent(int delta) {
    Path p = currentPath();
    if (p.isEmpty()) return;
    if (!moveNode(states()[this].nodes, p, delta)) return;
    save(tr("Move bookmark"));
    selectPath(p);
}

} // namespace folio::edit
