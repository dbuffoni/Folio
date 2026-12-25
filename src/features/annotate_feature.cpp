// Annotate mode: toolbar, commands, per-document wiring (FR-ANN-01..11).
#include "features/annotate_ctrl.h"
#include "features/annotate_edit.h"
#include "features/annotate_inspector.h"
#include "features/annotate_list.h"
#include "features/annotate_minibar.h"
#include "features/annotate_tools.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QActionGroup>
#include <QFileInfo>
#include <QDir>
#include <QSaveFile>
#include <QThread>
#include <memory>

namespace folio::annot {

/// Window-level model behind the toolbar colour button: shows the colour of the active tool / selection and applies picks.
class ToolbarController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor colour READ colour NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QVariantList palette READ palette CONSTANT)
public:
    explicit ToolbarController(MainWindow* w) : QObject(w), m_w(w) {}
    QColor colour() const { auto* i = insp(); return i ? i->colour() : QColor(StyleState::instance().markupColor); }
    bool available() const { auto* i = insp(); return i && i->showColour(); }
    QVariantList palette() const { QVariantList l; for (const QColor& c : markupPalette()) l << c; return l; }
    Q_INVOKABLE void pick(const QColor& c) { if (auto* i = insp()) i->setColour(c); }
    Q_INVOKABLE void custom() { if (auto* i = insp()) i->chooseColour(); }
    void touch() { emit changed(); }
signals:
    void changed();
private:
    InspectorController* insp() const { auto* p = m_w->current(); return p ? p->data<InspectorController>("annotate-inspector") : nullptr; }
    MainWindow* m_w;
};



class AnnotateFeature : public Feature {
public:
    const char* id() const override { return "annotate"; }

    void install(MainWindow& w) override {
        m_win = &w;
        m_toolbarCtl = new ToolbarController(&w);
        ActionList* tb = w.toolbar(Mode::Annotate);
        ActionList* tools = w.menu("tools");
        ActionList* edit = w.menu("edit");
        m_group = new QActionGroup(&w);
        // Tools that share a dropdown button on the toolbar (the same actions are also listed flat in the Tools menu).
        ActionList* markup = nullptr; ActionList* shapes = nullptr; ActionList* draw = nullptr;
        auto tool = [&](Tool k, const QString& id, const QString& text, const QString& icon, Qt::Key key, const QString& tip, ActionList* bar) {
            QAction* a = w.addCommand("annotate." + id, text, icon, QKeySequence(Qt::ALT | key), tools);
            a->setCheckable(true);
            a->setToolTip(tip + QStringLiteral(" (") + a->shortcut().toString(QKeySequence::NativeText) + QStringLiteral(")"));
            m_group->addAction(a);
            m_actions[k] = a;
            QObject::connect(a, &QAction::triggered, &w, [this, k] { choose(k); });
            bar->addAction(a);
            return a;
        };
        tool(Tool::Select, "select", QObject::tr("Select annotation"), "mouse-pointer-2", Qt::Key_S, QObject::tr("Select, move and resize annotations"), tb);
        if (QAction* sa = w.action("annotate.select")) sa->setIconText(QObject::tr("Select"));   // short toolbar label; the command keeps its full name
        tb->addSeparator();
        tool(Tool::Highlight, "highlight", QObject::tr("Highlight"), "highlighter", Qt::Key_D, QObject::tr("Highlight text (stays on while selecting)"), tb);
        markup = tb->addMenu(QObject::tr("Markup"), "underline");
        tool(Tool::Underline, "underline", QObject::tr("Underline"), "underline", Qt::Key_U, QObject::tr("Underline text"), markup);
        tool(Tool::StrikeOut, "strikeout", QObject::tr("Strikethrough"), "strikethrough", Qt::Key_K, QObject::tr("Strike through text"), markup);
        tool(Tool::Squiggly, "squiggly", QObject::tr("Squiggly underline"), "waves", Qt::Key_Q, QObject::tr("Squiggly underline"), markup);
        tb->addSeparator();
        tool(Tool::Note, "note", QObject::tr("Sticky note"), "message-square", Qt::Key_N, QObject::tr("Add a sticky note"), tb);
        tool(Tool::TextBox, "textbox", QObject::tr("Text box"), "type", Qt::Key_X, QObject::tr("Add a text box"), tb);
        // shapes and the freehand pens share one labelled "Draw" dropdown (card 268: fewer icon-only buttons at 1024 px)
        draw = tb->addMenu(QObject::tr("Draw"), "pencil");
        shapes = draw;
        tool(Tool::Rect, "rect", QObject::tr("Rectangle"), "square", Qt::Key_R, QObject::tr("Draw a rectangle (Shift for a square)"), shapes);
        tool(Tool::Ellipse, "ellipse", QObject::tr("Ellipse"), "circle", Qt::Key_O, QObject::tr("Draw an ellipse (Shift for a circle)"), shapes);
        tool(Tool::Line, "line", QObject::tr("Line"), "minus", Qt::Key_L, QObject::tr("Draw a line (Shift snaps to 45°)"), shapes);
        tool(Tool::Arrow, "arrow", QObject::tr("Arrow"), "arrow-up-right", Qt::Key_A, QObject::tr("Draw an arrow (Shift snaps to 45°)"), shapes);
        tool(Tool::PolyLine, "polyline", QObject::tr("Polyline"), "route", Qt::Key_Y, QObject::tr("Draw a polyline (double-click or Enter to finish)"), shapes);
        draw->addSeparator();
        tool(Tool::Pen, "pen", QObject::tr("Pen"), "pencil", Qt::Key_P, QObject::tr("Freehand pen"), draw);
        tool(Tool::Marker, "marker", QObject::tr("Highlighter pen"), "brush", Qt::Key_M, QObject::tr("Freehand highlighter"), draw);
        {   // Alt+E and Alt+Shift+E belong to Edit text: the eraser takes Alt+Shift+Z
            QAction* er = tool(Tool::Eraser, "eraser", QObject::tr("Eraser"), "eraser", Qt::Key_E, QObject::tr("Erase freehand strokes: click or drag over a pen or highlighter stroke"), draw);
            er->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Z));
            er->setToolTip(QObject::tr("Erase freehand strokes: click or drag over a pen or highlighter stroke") + QStringLiteral(" (") + er->shortcut().toString(QKeySequence::NativeText) + QStringLiteral(")"));
        }
        tool(Tool::Link, "link", QObject::tr("Link"), "link", Qt::Key_J, QObject::tr("Create a link (web address or page)"), tb);
        tb->addSeparator();
        m_groups = {{markup, {Tool::Underline, Tool::StrikeOut, Tool::Squiggly}}, {draw, {Tool::Rect, Tool::Ellipse, Tool::Line, Tool::Arrow, Tool::PolyLine, Tool::Pen, Tool::Marker, Tool::Eraser}}};
        draw->setProperty("labelPriority", 9);
        for (auto it = m_groups.begin(); it != m_groups.end(); ++it) m_groupDefault[it.key()] = it.key()->iconName();
        tb->addCustom("annotate-colour", qmlUrl("annotate/AnnotColorButton"), m_toolbarCtl);

        // selection commands
        auto cmd = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, ActionList* menu, std::function<void(AnnotController*)> fn, bool toolbar = false) {
            QAction* a = w.addCommand("annotate." + id, text, icon, sc, menu);
            QObject::connect(a, &QAction::triggered, &w, [this, fn] { if (auto* c = ctrl()) fn(c); });
            if (toolbar) tb->addAction(a);
            return a;
        };
        edit->addSeparator();
        cmd("cut", QObject::tr("Cu&t annotation"), "scissors", QKeySequence::Cut, edit, [](AnnotController* c) { c->cutSelected(); });
        cmd("paste", QObject::tr("&Paste annotation"), "copy-plus", QKeySequence::Paste, edit, [](AnnotController* c) { c->paste(); });
        cmd("duplicate", QObject::tr("D&uplicate annotation"), "copy", QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_D), edit, [](AnnotController* c) { c->duplicateSelected(); });
        cmd("delete", QObject::tr("&Delete annotation"), "trash-2", QKeySequence(), edit, [](AnnotController* c) { c->deleteSelected(); }, true);
        cmd("front", QObject::tr("Bring to &front"), "bring-to-front", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketRight), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::ToFront); });
        cmd("forward", QObject::tr("Bring &forward"), "chevrons-up", QKeySequence(Qt::CTRL | Qt::Key_BracketRight), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::Forward); });
        cmd("backward", QObject::tr("Send &backward"), "chevrons-down", QKeySequence(Qt::CTRL | Qt::Key_BracketLeft), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::Backward); });
        cmd("back", QObject::tr("Send to bac&k"), "send-to-back", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketLeft), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::ToBack); });
        cmd("rotate", QObject::tr("&Rotate annotation 90°"), "rotate-cw", QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_R), edit, [](AnnotController* c) { c->rotateSelected(); });
        cmd("selectall", QObject::tr("Select all annotations on page"), "", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), edit, [](AnnotController* c) { c->selectAll(c->view()->currentPage()); });
        {   // align / distribute (Edit menu and the selection's context menu): needs two or more annotations selected
            ActionList* al = edit->addMenu(QObject::tr("Align annotations"), "align-left");
            const struct { const char* id; const char* text; const char* icon; Align op; } aligns[] = {
                {"align-left", "Align left", "align-left", Align::Left}, {"align-hcenter", "Align centres horizontally", "align-center", Align::HCenter},
                {"align-right", "Align right", "align-right", Align::Right}, {"align-top", "Align top", "", Align::Top},
                {"align-vcenter", "Align centres vertically", "", Align::VCenter}, {"align-bottom", "Align bottom", "", Align::Bottom},
                {"distribute-h", "Distribute horizontally", "", Align::DistributeH},
                {"distribute-v", "Distribute vertically", "", Align::DistributeV}};
            for (const auto& a : aligns) {
                QAction* act = cmd(a.id, QObject::tr(a.text), a.icon, QKeySequence(), al, [this, op = a.op](AnnotController* c) {
                    if (!c->alignSelected(op)) m_win->toast(op == Align::DistributeH || op == Align::DistributeV ? QObject::tr("Select three or more annotations to distribute them.") : QObject::tr("Select two or more annotations to align them."));
                });
                Q_UNUSED(act)
            }
        }
        tools->addSeparator();
        cmd("flatten", QObject::tr("&Flatten annotations…"), "layers", QKeySequence(), tools, [this](AnnotController* c) { flatten(c); });
        cmd("exportflat", QObject::tr("Export a flattened &copy…"), "file-down", QKeySequence(), tools, [this](AnnotController* c) { exportFlat(c); });
        cmd("author", QObject::tr("Set annotation &author name…"), "user", QKeySequence(), tools, [this](AnnotController*) { askAuthor(); });
        QAction* list = w.addCommand("annotate.list", QObject::tr("Show annotations list"), "list", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_A), tools);
        QObject::connect(list, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) { p->setSidebarVisible(true); p->showSidebarTab("annotations"); } });
        QAction* opts = w.addCommand("annotate.options", QObject::tr("Tool options"), "sliders-horizontal", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_O), tools);
        QObject::connect(opts, &QAction::triggered, &w, [this] {
            auto* p = m_win->current();
            if (!p) return;
            if (m_win->mode() != Mode::Annotate) m_win->setMode(Mode::Annotate);
            if (p->activeInspector() == "annotate") p->hideInspector(); else p->showInspector("annotate");
        });
        w.action("annotate.delete")->setIconText(QObject::tr("Delete"));
        w.action("annotate.flatten")->setIconText(QObject::tr("Flatten"));
        opts->setIconText(QObject::tr("Options"));
        tb->addAction(w.action("annotate.flatten"));
        opts->setToolTip(QObject::tr("Show or hide the tool options panel (%1)").arg(opts->shortcut().toString(QKeySequence::NativeText)));
        tb->addAction(opts);
        const std::pair<const char*, int> prio[] = {{"select", 4}, {"highlight", 6}, {"underline", 8}, {"strikeout", 8}, {"note", 8}, {"textbox", 8}, {"rect", 6}, {"ellipse", 5},
            {"line", 4}, {"arrow", 5}, {"polyline", 3}, {"squiggly", 3}, {"pen", 7}, {"marker", 5}, {"link", 6}, {"delete", 8}, {"flatten", 3}, {"options", 7}};
        for (const auto& pr : prio) if (QAction* a = w.action(QStringLiteral("annotate.") + QLatin1String(pr.first))) a->setProperty("labelPriority", pr.second);
        QObject::connect(&w, &MainWindow::currentChanged, &w, [this](DocumentPage*) { syncActions(); m_toolbarCtl->touch(); });
        QObject::connect(&StyleState::instance(), &StyleState::changed, m_toolbarCtl, &ToolbarController::touch);
    }

    void documentOpened(DocumentPage& p) override {
        auto* c = new AnnotController(&p);
        p.setData("annotate", c);
        auto* t = new AnnotTool(c);
        p.view()->addOverlay(t);
        p.setData("annotate-tool", t);
        auto* ed = new TextEditors(c);
        p.addCanvasItem("annotate-editors", qmlUrl("annotate/AnnotEditors"), ed);
        auto* insp = new InspectorController(c, t);
        p.setData("annotate-inspector", insp);
        p.addInspector("annotate", QObject::tr("Annotation"), qmlUrl("annotate/AnnotInspector"), insp);
        auto* lst = new AnnotListModel(c);
        p.setData("annotate-list", lst);
        p.addSidebarTab("annotations", QObject::tr("Annotations"), "message-square", qmlUrl("annotate/AnnotListPanel"), lst);
        auto* mini = new MiniBarController(c, t);
        p.addCanvasItem("annotate-minibar", qmlUrl("annotate/AnnotMiniBar"), mini);
        QObject::connect(insp, &InspectorController::changed, m_toolbarCtl, &ToolbarController::touch);
        DocumentPage* pg = &p;
        auto onMode = [pg, t](Mode m) {
            // Fill & Sign uses the same pointer for the things the user placed (move, resize, edit, delete)
            t->setActive(m == Mode::Annotate || m == Mode::FillSign);
            t->setPlacedOnly(m == Mode::FillSign);
            if (m == Mode::Annotate) pg->showInspector("annotate");
            else if (pg->activeInspector() == "annotate") pg->hideInspector();
        };
        QObject::connect(&p, &DocumentPage::modeChanged, t, onMode);
        QObject::connect(t, &AnnotTool::kindChanged, t, [this](Tool) { syncActions(); });
        if (p.mode() == Mode::Annotate) onMode(Mode::Annotate);
        // Copy: the shell's text copy handles text; selected annotations are copied here
        if (!p.window()->property("annotate-copy-hooked").toBool()) {
            p.window()->setProperty("annotate-copy-hooked", true);
            if (QAction* a = p.window()->action("edit.copy"))
                QObject::connect(a, &QAction::triggered, p.window(), [this] { if (auto* ctl = ctrl(); ctl && !ctl->selection().isEmpty()) ctl->copySelected(); });
        }
    }

private:
    AnnotController* ctrl() const { return m_win ? AnnotController::of(m_win->current()) : nullptr; }
    AnnotTool* toolOf() const { auto* p = m_win ? m_win->current() : nullptr; return p ? p->data<AnnotTool>("annotate-tool") : nullptr; }

    void choose(Tool k) {
        if (!m_win->current()) return;
        if (m_win->mode() != Mode::Annotate) m_win->setMode(Mode::Annotate);
        if (auto* t = toolOf()) t->setKind(k);
    }
    void syncActions() {
        auto* t = toolOf();
        for (auto it = m_actions.begin(); it != m_actions.end(); ++it) it.value()->setChecked(t && t->kind() == it.key());
        // a dropdown button shows the icon of its active tool
        for (auto it = m_groups.begin(); it != m_groups.end(); ++it) {
            QString icon = m_groupDefault.value(it.key());
            if (t && it.value().contains(t->kind())) if (QAction* a = m_actions.value(t->kind())) icon = a->property("iconName").toString();
            if (it.key()->iconName() != icon) it.key()->setIconName(icon);
        }
    }
    void flatten(AnnotController* c) {
        if (!m_win->confirm(QObject::tr("Flatten annotations"),
                QObject::tr("Flatten all annotations into the page content? They will no longer be editable. You can undo this."), QObject::tr("Flatten"))) return;
        try {
            int n = annot::flatten(*c->doc());
            m_win->toast(QObject::tr("%n annotation(s) flattened", nullptr, n), [c] { c->doc()->undo(); });
        } catch (const std::exception& e) { m_win->error(QObject::tr("Could not flatten annotations."), QString::fromUtf8(e.what())); }
    }
    void exportFlat(AnnotController* c) {
        QString base = c->doc()->path();
        QString def = base.isEmpty() ? QStringLiteral("flattened.pdf") : QFileInfo(base).completeBaseName() + QObject::tr("-flattened") + ".pdf";
        QString out = m_win->saveFileName(QObject::tr("Export a flattened copy"), QFileInfo(base).dir().filePath(def), QObject::tr("PDF documents (*.pdf)"));
        if (out.isEmpty()) return;
        QString err;
        QByteArray bytes = c->doc()->toBytes({}, &err);
        if (bytes.isEmpty()) { m_win->error(QObject::tr("Could not export the document."), err); return; }
        m_win->toast(QObject::tr("Exporting flattened copy…"));
        auto result = std::make_shared<QPair<QByteArray, QString>>();
        QThread* th = QThread::create([bytes, result] { QString e; QByteArray r = flattenedCopy(bytes, &e); *result = {r, e}; });
        QObject::connect(th, &QThread::finished, m_win, [this, th, result, out] {
            th->deleteLater();
            if (result->first.isEmpty()) { m_win->error(QObject::tr("Could not export the flattened copy."), result->second); return; }
            QSaveFile f(out);
            if (!f.open(QIODevice::WriteOnly) || f.write(result->first) != result->first.size() || !f.commit()) { m_win->error(QObject::tr("Could not write %1.").arg(out)); return; }
            m_win->toast(QObject::tr("Saved flattened copy to %1").arg(QFileInfo(out).fileName()));
        });
        th->start();
    }
    void askAuthor() {
        bool ok = false;
        QString a = m_win->inputText(QObject::tr("Annotation author"), QObject::tr("Name stored in new annotations:"), author(), false, &ok);
        if (ok) settings::store().setValue("author", a.trimmed());
    }

    MainWindow* m_win = nullptr;
    ToolbarController* m_toolbarCtl = nullptr;
    QActionGroup* m_group = nullptr;
    QMap<Tool, QAction*> m_actions;
    QMap<ActionList*, QList<Tool>> m_groups;
    QMap<ActionList*, QString> m_groupDefault;
};
FOLIO_FEATURE(AnnotateFeature)
} // namespace folio::annot
#include "annotate_feature.moc"
