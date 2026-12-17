// Annotate mode: toolbar, commands, per-document wiring (FR-ANN-01..11).
#include "features/annotate_ctrl.h"
#include "features/annotate_edit.h"
#include "features/annotate_panels.h"
#include "features/annotate_tools.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QActionGroup>
#include <QColorDialog>
#include <QFileDialog>
#include <QThread>
#include <memory>
#include <QInputDialog>
#include <QMessageBox>
#include <QSaveFile>
#include <QToolButton>

namespace folio::annot {

class AnnotateFeature : public Feature {
public:
    const char* id() const override { return "annotate"; }

    void install(MainWindow& w) override {
        m_win = &w;
        QToolBar* tb = w.toolbar(Mode::Annotate);
        QMenu* tools = w.menu("tools");
        QMenu* edit = w.menu("edit");
        m_group = new QActionGroup(&w);
        auto tool = [&](Tool k, const QString& id, const QString& text, const QString& icon, Qt::Key key, const QString& tip) {
            QAction* a = w.addCommand("annotate." + id, text, icon, QKeySequence(Qt::ALT | key), tools);
            a->setCheckable(true);
            a->setToolTip(tip + QStringLiteral(" (") + a->shortcut().toString(QKeySequence::NativeText) + QStringLiteral(")"));
            m_group->addAction(a);
            m_actions[k] = a;
            QObject::connect(a, &QAction::triggered, &w, [this, k] { choose(k); });
            tb->addAction(a);
            return a;
        };
        tool(Tool::Select, "select", QObject::tr("Select"), "mouse-pointer-2", Qt::Key_S, QObject::tr("Select, move and resize annotations"));
        tb->addSeparator();
        tool(Tool::Highlight, "highlight", QObject::tr("Highlight"), "highlighter", Qt::Key_D, QObject::tr("Highlight text (stays on while selecting)"));
        tool(Tool::Underline, "underline", QObject::tr("Underline"), "underline", Qt::Key_U, QObject::tr("Underline text"));
        tool(Tool::StrikeOut, "strikeout", QObject::tr("Strikethrough"), "strikethrough", Qt::Key_K, QObject::tr("Strike through text"));
        tool(Tool::Squiggly, "squiggly", QObject::tr("Squiggly underline"), "waves", Qt::Key_Q, QObject::tr("Squiggly underline"));
        tb->addSeparator();
        tool(Tool::Note, "note", QObject::tr("Sticky note"), "message-square", Qt::Key_N, QObject::tr("Add a sticky note"));
        tool(Tool::TextBox, "textbox", QObject::tr("Text box"), "type", Qt::Key_X, QObject::tr("Add a text box"));
        tb->addSeparator();
        tool(Tool::Rect, "rect", QObject::tr("Rectangle"), "square", Qt::Key_R, QObject::tr("Draw a rectangle (Shift for a square)"));
        tool(Tool::Ellipse, "ellipse", QObject::tr("Ellipse"), "circle", Qt::Key_O, QObject::tr("Draw an ellipse (Shift for a circle)"));
        tool(Tool::Line, "line", QObject::tr("Line"), "minus", Qt::Key_L, QObject::tr("Draw a line (Shift snaps to 45°)"));
        tool(Tool::Arrow, "arrow", QObject::tr("Arrow"), "arrow-up-right", Qt::Key_A, QObject::tr("Draw an arrow (Shift snaps to 45°)"));
        tool(Tool::PolyLine, "polyline", QObject::tr("Polyline"), "route", Qt::Key_Y, QObject::tr("Draw a polyline (double-click or Enter to finish)"));
        tb->addSeparator();
        tool(Tool::Pen, "pen", QObject::tr("Pen"), "pencil", Qt::Key_P, QObject::tr("Freehand pen"));
        tool(Tool::Marker, "marker", QObject::tr("Highlighter pen"), "brush", Qt::Key_M, QObject::tr("Freehand highlighter"));
        tb->addSeparator();
        tool(Tool::Link, "link", QObject::tr("Link"), "link", Qt::Key_J, QObject::tr("Create a link (web address or page)"));
        tb->addSeparator();

        // colour menu
        auto* colourBtn = new QToolButton;
        colourBtn->setIcon(icons::get("palette")); colourBtn->setText(QObject::tr("Colour")); colourBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); colourBtn->setProperty("labelPriority", 7); colourBtn->setPopupMode(QToolButton::InstantPopup);
        colourBtn->setToolTip(QObject::tr("Colour of the selection or of the next annotation")); colourBtn->setAccessibleName(QObject::tr("Colour"));
        colourBtn->setObjectName("annot-colour-button");
        colourBtn->setAccessibleName(QObject::tr("Annotation colour"));
        auto* cm = new QMenu(colourBtn);
        for (const QColor& c : markupPalette()) {
            QAction* a = cm->addAction(swatch(c), c.name());
            QObject::connect(a, &QAction::triggered, &w, [this, c] { if (auto* ctl = ctrl()) applyColour(ctl, toolOf(), c); });
        }
        cm->addSeparator();
        QAction* custom = cm->addAction(icons::get("palette"), QObject::tr("Custom colour…"));
        QObject::connect(custom, &QAction::triggered, &w, [this] {
            QColor c = QColorDialog::getColor(StyleState::instance().strokeColor, m_win, QObject::tr("Choose colour"));
            if (c.isValid()) if (auto* ctl = ctrl()) applyColour(ctl, toolOf(), c);
        });
        colourBtn->setMenu(cm);
        tb->addWidget(colourBtn);

        // selection commands
        auto cmd = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, QMenu* menu, std::function<void(AnnotController*)> fn, bool toolbar = false) {
            QAction* a = w.addCommand("annotate." + id, text, icon, sc, menu);
            QObject::connect(a, &QAction::triggered, &w, [this, fn] { if (auto* c = ctrl()) fn(c); });
            if (toolbar) tb->addAction(a);
            return a;
        };
        edit->addSeparator();
        cmd("cut", QObject::tr("Cu&t annotation"), "scissors", QKeySequence::Cut, edit, [](AnnotController* c) { c->cutSelected(); });
        cmd("paste", QObject::tr("&Paste annotation"), "copy-plus", QKeySequence::Paste, edit, [](AnnotController* c) { c->paste(); });
        cmd("delete", QObject::tr("&Delete annotation"), "trash-2", QKeySequence(), edit, [](AnnotController* c) { c->deleteSelected(); }, true);
        cmd("front", QObject::tr("Bring to &front"), "bring-to-front", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketRight), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::ToFront); });
        cmd("forward", QObject::tr("Bring &forward"), "chevrons-up", QKeySequence(Qt::CTRL | Qt::Key_BracketRight), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::Forward); });
        cmd("backward", QObject::tr("Send &backward"), "chevrons-down", QKeySequence(Qt::CTRL | Qt::Key_BracketLeft), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::Backward); });
        cmd("back", QObject::tr("Send to bac&k"), "send-to-back", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketLeft), edit, [](AnnotController* c) { c->reorderSelected(ZOrder::ToBack); });
        cmd("rotate", QObject::tr("&Rotate annotation 90°"), "rotate-cw", QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_R), edit, [](AnnotController* c) { c->rotateSelected(); });
        cmd("selectall", QObject::tr("Select all annotations on page"), "", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), edit, [](AnnotController* c) { c->selectAll(c->view()->currentPage()); });
        tools->addSeparator();
        QAction* fl = cmd("flatten", QObject::tr("&Flatten annotations…"), "layers", QKeySequence(), tools, [this](AnnotController* c) { flatten(c); });
        Q_UNUSED(fl)
        cmd("exportflat", QObject::tr("Export a flattened &copy…"), "file-down", QKeySequence(), tools, [this](AnnotController* c) { exportFlat(c); });
        cmd("author", QObject::tr("Set annotation &author name…"), "user", QKeySequence(), tools, [this](AnnotController*) { askAuthor(); });
        QAction* list = w.addCommand("annotate.list", QObject::tr("Show annotations list"), "list", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_A), tools);
        QObject::connect(list, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) { p->setSidebarVisible(true); p->showSidebarTab("annotations"); } });
        tb->addSeparator();
        tb->addAction(w.action("annotate.flatten"));
        const std::pair<const char*, int> prio[] = {{"select", 9}, {"highlight", 9}, {"underline", 8}, {"strikeout", 8}, {"note", 8}, {"textbox", 8}, {"rect", 6}, {"ellipse", 5},
            {"line", 4}, {"arrow", 5}, {"polyline", 3}, {"squiggly", 3}, {"pen", 7}, {"marker", 5}, {"link", 6}, {"delete", 4}, {"flatten", 3}};
        for (const auto& pr : prio) if (QAction* a = w.action(QStringLiteral("annotate.") + QLatin1String(pr.first))) a->setProperty("labelPriority", pr.second);
        QObject::connect(&w, &MainWindow::currentChanged, &w, [this](DocumentPage*) { syncActions(); });
    }

    void documentOpened(DocumentPage& p) override {
        auto* c = new AnnotController(&p);
        p.setData("annotate", c);
        auto* t = new AnnotTool(c);
        p.view()->addOverlay(t);
        p.setData("annotate-tool", t);
        new TextEditors(c);
        auto* insp = new InspectorPane(c, t);
        p.addInspector("annotate", insp);
        auto* lst = new AnnotListPane(c);
        p.addSidebarTab("annotations", lst, icons::get("message-square"), QObject::tr("Annotations"));
        p.setData("annotate-list", lst);
        auto* mini = new MiniBar(c, t);
        Q_UNUSED(mini)
        DocumentPage* pg = &p;
        auto onMode = [pg, t](Mode m) {
            t->setActive(m == Mode::Annotate);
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
    AnnotTool* toolOf() const { auto* p = m_win ? m_win->current() : nullptr; return p ? qobject_cast<AnnotTool*>(p->view() ? findTool(p) : nullptr) : nullptr; }
    static QObject* findTool(DocumentPage* p) { for (Overlay* o : p->view()->overlays()) if (qobject_cast<AnnotTool*>(o)) return o; return nullptr; }

    void choose(Tool k) {
        if (!m_win->current()) return;
        if (m_win->mode() != Mode::Annotate) m_win->setMode(Mode::Annotate);
        if (auto* t = toolOf()) { t->setKind(k);  }
    }
    void syncActions() {
        auto* t = toolOf();
        for (auto it = m_actions.begin(); it != m_actions.end(); ++it) { QSignalBlocker b(it.value()); it.value()->setChecked(t && t->kind() == it.key()); }
    }
    void flatten(AnnotController* c) {
        if (QMessageBox::question(m_win, QObject::tr("Flatten annotations"),
                QObject::tr("Flatten all annotations into the page content? They will no longer be editable. You can undo this.")) != QMessageBox::Yes) return;
        try {
            int n = annot::flatten(*c->doc());
            m_win->toast(QObject::tr("%n annotation(s) flattened", nullptr, n), [c] { c->doc()->undo(); });
        } catch (const std::exception& e) { m_win->error(QObject::tr("Could not flatten annotations."), QString::fromUtf8(e.what())); }
    }
    void exportFlat(AnnotController* c) {
        QString base = c->doc()->path();
        QString def = base.isEmpty() ? QStringLiteral("flattened.pdf") : QFileInfo(base).completeBaseName() + QObject::tr("-flattened") + ".pdf";
        QString out = QFileDialog::getSaveFileName(m_win, QObject::tr("Export a flattened copy"), QFileInfo(base).dir().filePath(def), QObject::tr("PDF documents (*.pdf)"));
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
        QString a = QInputDialog::getText(m_win, QObject::tr("Annotation author"), QObject::tr("Name stored in new annotations:"), QLineEdit::Normal, author(), &ok);
        if (ok) settings::store().setValue("author", a.trimmed());
    }

    MainWindow* m_win = nullptr;
    QActionGroup* m_group = nullptr;
    QMap<Tool, QAction*> m_actions;
};
FOLIO_FEATURE(AnnotateFeature)
} // namespace folio::annot
