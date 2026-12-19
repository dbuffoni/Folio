// Edit mode: toolbar, commands, inspector, bookmarks tab (FR-EDT-01..11).
#include "features/edit_bookmarks.h"
#include "features/edit_tool.h"
#include "features/edit_ui.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QMap>

// Provided by the optimise area when it is compiled in (table extraction dialog); the table tool is inert without it.
namespace folio::opt { void showTables(MainWindow& w, int page, const QRectF& area) __attribute__((weak)); }

namespace folio::edit {

class EditFeature : public Feature {
public:
    const char* id() const override { return "edit"; }

    void install(MainWindow& w) override {
        m_win = &w;
        ActionList* tb = w.toolbar(Mode::Edit);
        ActionList* tools = w.menu("tools");
        auto kind_bar = [](Kind k) { return k == Kind::Text || k == Kind::AddText; };
        auto mk = [&](Kind k, const QString& id, const QString& text, const QString& shortText, const QString& icon, Qt::Key key, const QString& tip, int prio, ActionList* dest = nullptr) {
            QAction* a = w.addCommand("edit." + id, text, icon, QKeySequence(Qt::ALT | Qt::SHIFT | key), tools);
            a->setCheckable(true);
            a->setIconText(shortText);
            a->setProperty("labelPriority", prio);
            a->setToolTip(tip + QStringLiteral(" (") + a->shortcut().toString(QKeySequence::NativeText) + QStringLiteral(")"));
            m_actions[k] = a;
            QObject::connect(a, &QAction::triggered, &w, [this, k, a] { choose(a->isChecked() ? k : Kind::None); });
            if (dest) dest->addAction(a); else if (kind_bar(k)) tb->addAction(a);
            return a;
        };
        tools->addSeparator();
        ActionList* whiteout = nullptr; ActionList* imageMenu = nullptr;
        mk(Kind::Text, "text", QObject::tr("Edit &text"), QObject::tr("Edit text"), "text-cursor-input", Qt::Key_E, QObject::tr("Edit existing text: click a line"), 9);
        mk(Kind::AddText, "addtext", QObject::tr("&Add text"), QObject::tr("Add text"), "type", Qt::Key_T, QObject::tr("Add new text anywhere on the page"), 8);
        whiteout = tb->addMenu(QObject::tr("Whiteout"), "eraser");
        mk(Kind::Cover, "cover", QObject::tr("Co&ver area (whiteout)"), QObject::tr("Cover"), "eraser", Qt::Key_C, QObject::tr("Cover an area with the page colour (does not remove content)"), 4, whiteout);
        imageMenu = tb->addMenu(QObject::tr("Image"), "image");
        mk(Kind::Image, "image", QObject::tr("Select &images"), QObject::tr("Images"), "image", Qt::Key_I, QObject::tr("Select, move, resize, rotate or delete images"), 6, imageMenu);
        QAction* ins = w.addCommand("edit.insertimage", QObject::tr("Insert i&mage…"), "image-plus", QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_I), tools);
        ins->setIconText(QObject::tr("Insert image"));
        ins->setProperty("labelPriority", 5);
        QObject::connect(ins, &QAction::triggered, &w, [this] { if (auto* t = tool()) t->insertImage(); });
        imageMenu->addAction(ins);
        mk(Kind::Redact, "redact", QObject::tr("&Redact (mark areas)"), QObject::tr("Redact"), "square-dashed", Qt::Key_X, QObject::tr("Mark areas to redact; apply from Tools"), 3, whiteout);
        mk(Kind::Table, "table", QObject::tr("Extract ta&ble from area"), QObject::tr("Table"), "table-2", Qt::Key_B, QObject::tr("Draw around a table to extract it"), 2, nullptr);
        auto dlg = [&](const QString& id, const QString& text, const QString& shortText, const QString& icon, const QKeySequence& sc, std::function<void()> fn, bool bar, int prio) {
            QAction* a = w.addCommand(id, text, icon, sc, w.menu("tools"));
            if (!shortText.isEmpty()) a->setIconText(shortText);
            a->setProperty("labelPriority", prio);
            QObject::connect(a, &QAction::triggered, &w, [fn] { fn(); });
            if (bar) tb->addAction(a);
            return a;
        };
        dlg("edit.findreplace", QObject::tr("Find and &replace in document…"), QObject::tr("Replace"), "replace", QKeySequence(Qt::CTRL | Qt::Key_H), [&w] { showFindReplace(w); }, false, 7);
        dlg("edit.watermark", QObject::tr("Add &watermark…"), QObject::tr("Watermark"), "droplets", QKeySequence(), [&w] { showWatermark(w); }, false, 3);
        dlg("edit.headerfooter", QObject::tr("Header, footer and page &numbers…"), QObject::tr("Header & footer"), "hash", QKeySequence(), [&w] { showHeaderFooter(w); }, false, 2);
        dlg("edit.bookmarks", QObject::tr("&Bookmarks…"), QString(), "bookmark", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_B), [&w] {
            if (auto* p = w.current()) { p->setSidebarVisible(true); p->showSidebarTab("edit-bookmarks"); } }, false, 5);
        dlg("edit.addbookmark", QObject::tr("Add bookmark at current page"), QString(), "bookmark-plus", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B), [&w] {
            if (auto* p = w.current()) if (auto* b = qobject_cast<BookmarkModel*>(p->sidebarController("edit-bookmarks"))) {
                p->setSidebarVisible(true); p->showSidebarTab("edit-bookmarks"); b->addAtCurrentPage(); } }, false, 5);
        tools->addSeparator();
        // dropdown "More": bookmarks plus the dialogs of the security / optimise areas (filled when it opens)
        m_more = tb->addMenu(QObject::tr("More"), "ellipsis");
        QObject::connect(m_more, &ActionList::aboutToShow, &w, [this] { fillMore(); });
        QObject::connect(&w, &MainWindow::currentChanged, &w, [this](DocumentPage*) { sync(); });
        QObject::connect(&w, &MainWindow::modeChanged, &w, [this](Mode m) { if (m != Mode::Edit) deactivate(); sync(); });
    }

    void documentOpened(DocumentPage& p) override {
        auto* c = new EditController(&p);
        p.setData("edit", c);
        auto* t = new EditTool(c);
        p.view()->addOverlay(t);
        p.setData("edit-tool", t);
        MainWindow* mw = p.window();
        t->onTableArea = [mw](int pg, const QRectF& r) { if (opt::showTables) opt::showTables(*mw, pg, r); };
        p.addInspector("edit", QObject::tr("Edit"), qmlUrl("edit/EditInspector"), c);
        p.addCanvasItem("edit-inline", qmlUrl("edit/EditInlineEditor"), c, {int(Mode::Edit)});
        auto* bm = new BookmarkModel(&p);
        p.addSidebarTab("edit-bookmarks", QObject::tr("Bookmarks"), "bookmark", qmlUrl("edit/EditBookmarkPanel"), bm);
        p.setData("edit-bookmarks", bm);
        DocumentPage* pg = &p;
        QObject::connect(&p, &DocumentPage::modeChanged, t, [this, pg, t](Mode m) {
            if (m == Mode::Edit) pg->showInspector("edit");
            else { t->setKind(Kind::None); if (pg->activeInspector() == "edit") pg->hideInspector(); }
            sync();
        });
        QObject::connect(t, &EditTool::kindChanged, t, [this](Kind) { sync(); });
        if (p.mode() == Mode::Edit) pg->showInspector("edit");
    }

private:
    EditTool* tool() const { auto* p = m_win ? m_win->current() : nullptr; return p ? p->data<EditTool>("edit-tool") : nullptr; }
    void fillMore() {
        // sec_/opt_ features register commands with these ids; list them in the More menu when present
        m_more->clear();
        for (const char* id : {"edit.bookmarks", "edit.addbookmark", "sec.metadata", "sec.removemetadata", "sec.hidden", "sec.password", "sec.removepassword", "sec.applyredactions", "opt.compress", "ocr.run"})
            if (QAction* a = m_win->action(id)) m_more->addAction(a);
    }
    void choose(Kind k) {
        if (!m_win->current()) return;
        if (m_win->mode() != Mode::Edit) m_win->setMode(Mode::Edit);
        if (auto* t = tool()) t->setKind(k);
        sync();
    }
    void deactivate() { for (auto* p : m_win->pages()) if (auto* t = p->data<EditTool>("edit-tool")) t->setKind(Kind::None); }
    void sync() {
        auto* t = tool();
        for (auto it = m_actions.begin(); it != m_actions.end(); ++it) it.value()->setChecked(t && t->kind() == it.key());
    }
    MainWindow* m_win = nullptr;
    ActionList* m_more = nullptr;
    QMap<Kind, QAction*> m_actions;
};
FOLIO_FEATURE(EditFeature)

} // namespace folio::edit
