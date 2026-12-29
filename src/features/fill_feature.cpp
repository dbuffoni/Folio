// Fill & Sign feature: registers the FillSign toolbar, the field-editor group on the Edit toolbar, commands and the
// per-document controller.
#include "features/fill_ctl.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include <QActionGroup>
#include <QFile>
#include <QJsonDocument>

namespace folio::fillsign {
class FillSignFeature : public Feature {
public:
    const char* id() const override { return "fill-sign"; }

    void install(MainWindow& w) override {
        ActionList* tools = w.menu("tools");
        ActionList* tb = w.toolbar(Mode::FillSign);
        auto ctl = [&w]() { return controller(w.current()); };
        auto cmd = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, const QString& tip, std::function<void(FillController*)> fn, bool checkable = false) {
            QAction* a = w.addCommand(id, text, icon, sc, tools);
            a->setToolTip(sc.isEmpty() ? tip : tip + " (" + sc.toString(QKeySequence::NativeText) + ")");
            a->setCheckable(checkable);
            QObject::connect(a, &QAction::triggered, &w, [ctl, fn] { if (auto* c = ctl()) fn(c); });
            return a;
        };
        auto tr = [](const char* s) { return QObject::tr(s); };
        auto ks = [](Qt::Key k) { return QKeySequence(Qt::CTRL | Qt::ALT | k); };

        // ---- form filling ----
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
            QString path = w.saveFileName(QObject::tr("Export field data"), QStringLiteral("form-data.json"), QObject::tr("JSON (*.json)"));
            if (path.isEmpty()) return;
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly)) { w.error(QObject::tr("The file could not be written."), f.errorString()); return; }
            f.write(QJsonDocument(fill::exportData(c->form->allFields())).toJson());
            w.toast(QObject::tr("Field data exported."));
        });
        QAction* imp = cmd("fill.import", tr("&Import field data\u2026"), "upload", QKeySequence(), tr("Fill the form from a JSON file"), [&w](FillController* c) {
            QString path = w.openFileName(QObject::tr("Import field data"), QObject::tr("JSON (*.json)"));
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
            c->cover->setMode(m); c->useTool(c->cover); c->syncToolActions();          // switching between the three keeps the tool: refresh the pressed buttons
        }; };
        QAction* ctext = cmd("fill.cover.text", tr("Add &text"), "text-cursor-input", ks(Qt::Key_T), tr("Click anywhere on a flat form to add text"), coverMode(CoverTool::Mode::Text), true);
        QAction* ccheck = cmd("fill.cover.check", tr("Check &mark"), "check", ks(Qt::Key_C), tr("Click to add a check mark"), coverMode(CoverTool::Mode::Check), true);
        // Cover and type (card 340): click a candidate area, a REAL text field is made on it and the caret is in it at once (one tool, two
        // entry points: here for quick jobs, and in Edit form inside field creation)
        QAction* csnap = cmd("fill.cover.snap", tr("Cover and &type"), "type", ks(Qt::Key_Y), tr("Click a fill-in line to add a text field that fits it and type at once (Shift+click keeps the tool)"), [&w](FillController* c) {
            if (w.mode() != Mode::FillSign) w.setMode(Mode::FillSign);
            if (w.mode() != Mode::FillSign) return;
            if (c->page->view()->tool() == c->author && c->author->op() == AuthorTool::Op::Snap) { c->stopTools(); return; }
            c->useTool(c->author);
            c->author->setSnapTool();
            c->syncToolActions();
        }, true);
        csnap->setIconText(tr("Cover and type"));
        QAction* ccross = cmd("fill.cover.cross", tr("C&ross mark"), "x", ks(Qt::Key_X), tr("Click to add a cross"), coverMode(CoverTool::Mode::Cross), true);

        // ---- the fallbacks (menu and palette only, no shortcut: they are reached from the notice of the step that failed) ----
        auto aiCmd = [&](const QString& id, AiStep step, const QString& icon, const QString& tip, std::function<void(FillController*)> fn) {
            QAction* a = w.addCommand(id, aiStepName(step) + QStringLiteral("\u2026"), icon, QKeySequence(), tools);
            a->setToolTip(tip);
            QObject::connect(a, &QAction::triggered, &w, [ctl, fn] { if (auto* c = ctl()) fn(c); });
            return a;
        };
        aiCmd("ai.readtext", AiStep::ReadText, "scan-text", tr("Read the text of the page with your AI service, when the local reading found little"), [&w](FillController* c) {
            c->ai->clearAll(); c->tryWithAi({AiStep::ReadText});
            (void)w;
        });
        aiCmd("ai.detect", AiStep::DetectFields, "wand-sparkles", tr("Find the fields of the page with your AI service, when the local detection found little"), [&w](FillController* c) {
            if (w.mode() != Mode::EditForm) w.setMode(Mode::EditForm);
            if (w.mode() != Mode::EditForm) return;
            c->author->findWithAi();
        });
        aiCmd("ai.autofill", AiStep::MatchValues, "sparkles", tr("Match your profile to the fields with your AI service, when the local match found little"), [](FillController* c) {
            c->page->showInspector("fill-autofill");
            c->autofill->smartScan();
        });

        // ---- the Fill & Sign toolbar: Auto-fill | Add text, Check mark, Cross mark | Sign, Date, Stamps | Form ----
        installProfileActions(w);                              // defines profile.autofill (and Profiles in the menus)
        QAction* af = w.action("profile.autofill");
        tb->addAction(af);
        tb->addSeparator();
        for (QAction* a : {csnap, ctext, ccheck, ccross}) tb->addAction(a);
        tb->addSeparator();
        ActionList* signMenu = tb->addMenu(QObject::tr("Sign"), "signature");
        ActionList* dateMenu = tb->addMenu(QObject::tr("Date"), "calendar-days");
        ActionList* stampsMenu = tb->addMenu(QObject::tr("Stamps"), "stamp");
        installSignActions(w, signMenu, dateMenu, stampsMenu);
        tb->addSeparator();
        // labels go first from the right; Auto-fill and Sign keep theirs longest
        for (QAction* a : {af}) a->setProperty("labelPriority", 9);
        csnap->setProperty("labelPriority", 7);
        ctext->setProperty("labelPriority", 7); ccheck->setProperty("labelPriority", 6); ccross->setProperty("labelPriority", 5);
        signMenu->setProperty("labelPriority", 8); dateMenu->setProperty("labelPriority", 4); stampsMenu->setProperty("labelPriority", 3);
        ActionList* formMenu = tb->addMenu(QObject::tr("Form"), "form-input");
        formMenu->setProperty("labelPriority", 2);
        for (QAction* a : {clear, reset, imp, exp}) formMenu->addAction(a);       // Flatten form is on the Edit form toolbar
                // the fields list is also useful while filling
        QAction* fl = cmd("fill.fieldslist", tr("Form fields &list"), "list", ks(Qt::Key_I), tr("Show the list of form fields"), [](FillController* c) {
            c->page->activeInspector() == "fill-props" ? c->page->hideInspector() : c->page->showInspector("fill-props");
        });
        (void)fl;

        // ---- field authoring: the Edit form mode (its toolbar, its panel) ----
        ActionList* ftb = w.toolbar(Mode::EditForm);
        auto* grp = new QActionGroup(&w);
        auto toolAct = [&](const QString& id, const QString& text, const QString& shortText, const QString& icon, std::optional<fill::Tool> t) {
            QAction* a = w.addCommand(id, text, icon, QKeySequence(), tools);
            a->setCheckable(true); grp->addAction(a);
            a->setIconText(shortText);
            a->setToolTip(t ? QObject::tr("Add a field: %1").arg(text) : QObject::tr("Select, move and resize fields"));
            QObject::connect(a, &QAction::triggered, &w, [ctl, &w, t] {
                if (w.mode() != Mode::EditForm) w.setMode(Mode::EditForm);       // from the palette or a shortcut: go to the mode first
                auto* c = ctl(); if (!c || w.mode() != Mode::EditForm) return;
                c->useTool(c->author);
                if (t) c->author->setFieldTool(*t); else c->author->setOp(AuthorTool::Op::Select);
            });
            return a;
        };
        QAction* sel = toolAct("author.select", tr("Select field"), tr("Select"), "mouse-pointer-2", std::nullopt);
        sel->setChecked(true);
        QList<QAction*> toolActs = {
            sel,
            toolAct("author.text", tr("Text field"), tr("Text"), "text-cursor-input", fill::Tool::Text),
            toolAct("author.multiline", tr("Multi-line text"), tr("Multi-line"), "rows-3", fill::Tool::Multiline),
            toolAct("author.checkbox", tr("Check box"), tr("Check box"), "square-check", fill::Tool::Checkbox),
            toolAct("author.radio", tr("Radio button"), tr("Radio"), "circle-dot", fill::Tool::Radio),
            toolAct("author.dropdown", tr("Dropdown"), tr("Dropdown"), "chevrons-up-down", fill::Tool::Dropdown),
            toolAct("author.listbox", tr("List box"), tr("List box"), "list", fill::Tool::Listbox),
            toolAct("author.button", tr("Button"), tr("Button"), "toggle-left", fill::Tool::Button),
            toolAct("author.signature", tr("Signature field"), tr("Signature"), "signature", fill::Tool::Signature)};
        QAction* snap = w.addCommand("author.snap", tr("Cover and type"), "type", QKeySequence(), tools);
        snap->setCheckable(true); grp->addAction(snap);
        snap->setIconText(tr("Cover and type"));
        snap->setToolTip(tr("Click a fill-in line to add a text field that fits it (Shift+click: keep the tool)"));
        QObject::connect(snap, &QAction::triggered, &w, [ctl, &w] {
            if (w.mode() != Mode::EditForm) w.setMode(Mode::EditForm);
            auto* c = ctl(); if (!c || w.mode() != Mode::EditForm) return;
            c->useTool(c->author);
            c->author->setSnapTool();
        });
        QAction* det = cmd("author.detect", tr("Detect fields"), "wand-sparkles", ks(Qt::Key_D), tr("Suggest fields for this page"), [&w](FillController* c) {
            if (w.mode() != Mode::EditForm) w.setMode(Mode::EditForm);           // from Fill & Sign: switch, with the detection running
            if (w.mode() != Mode::EditForm) return;
            c->author->detect();
        });
        QAction* del = cmd("author.delete", tr("Delete field"), "trash-2", QKeySequence(), tr("Delete the selected field (Delete)"), [](FillController* c) { c->author->deleteSelected(); });
        del->setIconText(QObject::tr("Delete"));
        flat->setIconText(QObject::tr("Flatten form"));
        (void)det;                                             // Detect fields lives in the right panel; the command stays for the palette, the D key and the banner
        for (QAction* a : toolActs) ftb->addAction(a);
        ftb->addSeparator();
        ftb->addAction(snap);
        ftb->addSeparator();
        ftb->addAction(flat);                                  // Delete field lives in the right panel (and the Delete key); the command stays in the palette

        w.addHomeTile("fill-sign", QObject::tr("Fill && sign"), "signature", [&w] {
            if (auto* a = w.action("file.open")) a->trigger();
            if (w.current()) w.setMode(Mode::FillSign);
        });
    }

    void documentOpened(DocumentPage& p) override { new FillController(&p, p.window()); }
};
FOLIO_FEATURE(FillSignFeature)

} // namespace folio::fillsign
