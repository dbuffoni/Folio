// Fill & Sign feature: registers the FillSign toolbar, the field-editor group on the Edit toolbar, commands and the
// per-document controller.
#include "features/fill_ctl.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include <QActionGroup>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QMessageBox>
#include <QToolBar>
#include <QToolButton>

namespace folio::fillsign {
void installSignActions(MainWindow& w, QToolBar* tb);
void installProfileActions(MainWindow& w, QToolBar* tb);

class FillSignFeature : public Feature {
public:
    const char* id() const override { return "fill-sign"; }

    void install(MainWindow& w) override {
        QMenu* tools = w.menu("tools");
        QToolBar* tb = w.toolbar(Mode::FillSign);
        auto ctl = [&w]() { return controller(w.current()); };
        auto cmd = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, const QString& tip, std::function<void(FillController*)> fn, bool checkable = false) {
            QAction* a = w.addCommand(id, text, icon, sc, tools);
            a->setToolTip(sc.isEmpty() ? tip : tip + " (" + sc.toString(QKeySequence::NativeText) + ")");
            a->setCheckable(checkable);
            QObject::connect(a, &QAction::triggered, &w, [ctl, fn] { if (auto* c = ctl()) fn(c); });
            return a;
        };
        auto tr = [](const char* s) { return QObject::tr(s); };
        auto ks = [](Qt::Key k) { return QKeySequence(Qt::ALT | Qt::SHIFT | k); };

        // ---- form filling ----
        QAction* hi = cmd("fill.highlight", tr("Highlight &fields"), "scan-search", ks(Qt::Key_H), tr("Tint the form fields"),
                          [](FillController* c) { c->form->setHighlight(!c->form->highlight()); }, true);
        hi->setChecked(true);
        QObject::disconnect(hi, &QAction::triggered, nullptr, nullptr);
        QObject::connect(hi, &QAction::toggled, &w, [ctl](bool on) { if (auto* c = ctl()) c->form->setHighlight(on); });
        QAction* prev = cmd("fill.prevfield", tr("&Previous field"), "chevron-up", QKeySequence(Qt::SHIFT | Qt::Key_F6), tr("Previous form field (Shift+Tab)"), [](FillController* c) { c->form->focusStop(-1); });
        QAction* next = cmd("fill.nextfield", tr("&Next field"), "chevron-down", QKeySequence(Qt::Key_F6), tr("Next form field (Tab)"), [](FillController* c) { c->form->focusStop(1); });
        QAction* clear = cmd("fill.clearfield", tr("&Clear field"), "eraser", ks(Qt::Key_Delete), tr("Clear the selected field"), [&w](FillController* c) {
            for (const auto& f : c->form->allFields()) if (f.id == c->form->focusId()) { fill::clearField(*c->page->doc(), f); c->form->refreshNow(); return; }
            w.toast(QObject::tr("Click or Tab to a field first."));
        });
        QAction* reset = cmd("fill.reset", tr("&Reset form"), "rotate-ccw", ks(Qt::Key_Z), tr("Empty every field"), [&w](FillController* c) {
            PdfDoc* d = c->page->doc();
            fill::resetForm(*d); c->form->refreshNow();
            w.toast(QObject::tr("Form reset."), [d] { d->undo(); });
        });
        QAction* flat = cmd("fill.flatten", tr("Fl&atten form"), "layers", QKeySequence(), tr("Burn the field values into the page and remove the fields"), [&w](FillController* c) {
            PdfDoc* d = c->page->doc();
            try { fill::flatten(*d); } catch (const std::exception& e) { w.error(QObject::tr("The form could not be flattened."), e.what()); return; }
            c->form->refreshNow();
            w.toast(QObject::tr("Form flattened."), [d] { d->undo(); });
        });
        QAction* exp = cmd("fill.export", tr("E&xport field data\u2026"), "download", QKeySequence(), tr("Save the field values as a JSON file"), [&w](FillController* c) {
            QString path = QFileDialog::getSaveFileName(&w, QObject::tr("Export field data"), QString(), QObject::tr("JSON (*.json)"));
            if (path.isEmpty()) return;
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly)) { w.error(QObject::tr("The file could not be written."), f.errorString()); return; }
            f.write(QJsonDocument(fill::exportData(c->form->allFields())).toJson());
            w.toast(QObject::tr("Field data exported."));
        });
        QAction* imp = cmd("fill.import", tr("&Import field data\u2026"), "upload", QKeySequence(), tr("Fill the form from a JSON file"), [&w](FillController* c) {
            QString path = QFileDialog::getOpenFileName(&w, QObject::tr("Import field data"), QString(), QObject::tr("JSON (*.json)"));
            if (path.isEmpty()) return;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) { w.error(QObject::tr("The file could not be read."), f.errorString()); return; }
            auto r = fill::importData(*c->page->doc(), QJsonDocument::fromJson(f.readAll()).object());
            c->form->refreshNow();
            if (!r.ok) { w.error(r.error); return; }
            w.toast(QObject::tr("%n field(s) filled, %1 skipped.", "", r.applied).arg(r.skipped.size()), [d = c->page->doc()] { d->undo(); });
        });

        // ---- cover & type ----
        auto coverMode = [](CoverTool::Mode m) { return [m](FillController* c) {
            if (c->page->view()->tool() == c->cover && c->cover->mode() == m) { c->stopTools(); return; }
            c->cover->setMode(m); c->useTool(c->cover);
        }; };
        QAction* ctext = cmd("fill.cover.text", tr("&Type text"), "text-cursor-input", ks(Qt::Key_T), tr("Click anywhere on a flat form to type"), coverMode(CoverTool::Mode::Text), true);
        QAction* ccheck = cmd("fill.cover.check", tr("Check &mark"), "check", ks(Qt::Key_C), tr("Click to add a check mark"), coverMode(CoverTool::Mode::Check), true);
        QAction* ccross = cmd("fill.cover.cross", tr("C&ross mark"), "x", ks(Qt::Key_X), tr("Click to add a cross"), coverMode(CoverTool::Mode::Cross), true);
        QAction* cstop = new QAction(&w); cstop->setObjectName("fill.cover.stop");
        (void)cstop;
        QAction* areas = cmd("fill.areas", tr("Show fillable &areas"), "square-dashed", ks(Qt::Key_A), tr("Suggest fillable areas on flat pages"), [](FillController* c) {
            bool on = !c->cover->showAreas();
            if (on && c->page->view()->tool() != c->cover) { c->cover->setMode(CoverTool::Mode::Text); c->useTool(c->cover); }
            c->cover->setShowAreas(on);
        }, true);
        QObject::disconnect(areas, &QAction::triggered, nullptr, nullptr);
        QObject::connect(areas, &QAction::triggered, &w, [ctl, areas] {
            auto* c = ctl(); if (!c) return;
            bool on = areas->isChecked();
            if (on && c->page->view()->tool() != c->cover) { c->cover->setMode(CoverTool::Mode::Text); c->useTool(c->cover); }
            c->cover->setShowAreas(on);
            if (!on && c->page->view()->tool() == c->cover) c->stopTools();
        });

        tb->addAction(hi); tb->addAction(prev); tb->addAction(next);
        tb->addSeparator();
        tb->addAction(ctext); tb->addAction(ccheck); tb->addAction(ccross); tb->addAction(areas);
        tb->addSeparator();
        installSignActions(w, tb);
        tb->addSeparator();
        installProfileActions(w, tb);
        tb->addSeparator();
        auto* formBtn = new QToolButton;
        formBtn->setText(QObject::tr("Form")); formBtn->setIcon(icons::get("form-input"));
        formBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); formBtn->setPopupMode(QToolButton::InstantPopup);
        formBtn->setToolTip(QObject::tr("Clear, reset, flatten, import and export the form")); formBtn->setAccessibleName(QObject::tr("Form"));
        auto* formMenu = new QMenu(formBtn);
        for (QAction* a : {clear, reset, flat, imp, exp}) formMenu->addAction(a);
        formBtn->setMenu(formMenu);
        tb->addWidget(formBtn);
        // compact toolbar: secondary buttons show their icon only (the tooltip names them)
        for (QAction* a : {hi, prev, next, ccheck, ccross, areas, w.action("sign.initials"), w.action("sign.date"), w.action("profile.edit")})
            if (a) if (auto* b = qobject_cast<QToolButton*>(tb->widgetForAction(a))) b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        for (const QString& id : {QString("sign.initials"), QString("sign.date")})
            if (QAction* a = w.action(id)) for (auto* b : tb->findChildren<QToolButton*>()) if (b->defaultAction() == a) b->setToolButtonStyle(Qt::ToolButtonIconOnly);

        // ---- field authoring on the Edit toolbar (own group only) ----
        QToolBar* eb = w.toolbar(Mode::Edit);
        eb->addSeparator();
        QAction* toggle = cmd("author.toggle", tr("Create or edit &fields"), "form-input", ks(Qt::Key_F), tr("Create or edit form fields (Fill form to go back)"), [](FillController* c) {}, true);
        QObject::disconnect(toggle, &QAction::triggered, nullptr, nullptr);
        QObject::connect(toggle, &QAction::toggled, &w, [ctl, &w](bool on) {
            auto* c = ctl(); if (!c) return;
            if (on) { w.setMode(Mode::Edit); c->useTool(c->author); c->form->setAuthoring(true); c->form->refreshNow(); c->page->showInspector("fill-props"); c->author->refreshPanel(); }
            else { c->stopTools(); c->form->setAuthoring(false); c->author->clearProposals(); c->page->hideInspector(); }
            if (QAction* a = w.action("author.toggle")) a->setText(on ? QObject::tr("Fill form") : QObject::tr("Create or edit &fields"));
        });
        auto* grp = new QActionGroup(&w);
        auto toolAct = [&](const QString& id, const QString& text, const QString& icon, std::optional<fill::Tool> t) {
            QAction* a = w.addCommand(id, text, icon, QKeySequence(), tools);
            a->setCheckable(true); grp->addAction(a);
            a->setToolTip(QObject::tr("Add a field: %1").arg(text));
            QObject::connect(a, &QAction::triggered, &w, [ctl, toggle, t] {
                auto* c = ctl(); if (!c) return;
                if (!toggle->isChecked()) toggle->setChecked(true);
                if (t) c->author->setFieldTool(*t); else c->author->setOp(AuthorTool::Op::Select);
            });
            return a;
        };
        QAction* sel = toolAct("author.select", tr("Select"), "mouse-pointer-2", std::nullopt);
        sel->setChecked(true);
        QList<QAction*> toolActs = {
            toolAct("author.text", tr("Text field"), "text-cursor-input", fill::Tool::Text),
            toolAct("author.multiline", tr("Multi-line text"), "rows-3", fill::Tool::Multiline),
            toolAct("author.checkbox", tr("Check box"), "square-check", fill::Tool::Checkbox),
            toolAct("author.radio", tr("Radio button"), "circle-dot", fill::Tool::Radio),
            toolAct("author.dropdown", tr("Dropdown"), "chevrons-up-down", fill::Tool::Dropdown),
            toolAct("author.listbox", tr("List box"), "list", fill::Tool::Listbox),
            toolAct("author.button", tr("Button"), "toggle-left", fill::Tool::Button),
            toolAct("author.signature", tr("Signature field"), "signature", fill::Tool::Signature)};
        QAction* det = cmd("author.detect", tr("Detect fields"), "wand-sparkles", ks(Qt::Key_D), tr("Suggest fields for this page"), [toggle](FillController* c) {
            if (!toggle->isChecked()) toggle->setChecked(true);
            c->author->detect();
        });
        auto* menuBtn = new QToolButton;
        menuBtn->setText(QObject::tr("Add field"));
        menuBtn->setIcon(icons::get("plus"));
        menuBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        menuBtn->setPopupMode(QToolButton::InstantPopup);
        menuBtn->setToolTip(QObject::tr("Choose a field type to draw"));
        auto* m = new QMenu(menuBtn);
        m->addAction(sel);
        m->addSeparator();
        for (auto* a : toolActs) m->addAction(a);
        menuBtn->setMenu(m);
        eb->addAction(toggle);
        eb->addWidget(menuBtn);
        eb->addAction(det);
        QAction* del = cmd("author.delete", tr("Delete field"), "trash-2", QKeySequence(), tr("Delete the selected field (Delete)"), [](FillController* c) { c->author->deleteSelected(); });
        eb->addAction(del);

        w.addHomeTile("fill-sign", QObject::tr("Fill & sign"), "signature", [&w] {
            if (auto* a = w.action("file.open")) a->trigger();
            if (w.current()) w.setMode(Mode::FillSign);
        });
        (void)exp;
    }

    void documentOpened(DocumentPage& p) override { new FillController(&p, p.window()); }
};
FOLIO_FEATURE(FillSignFeature)

} // namespace folio::fillsign
