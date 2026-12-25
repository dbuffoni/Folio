// Per-document controller and process-wide data for Fill & Sign.
#include "features/fill_ctl.h"
#include "features/annotate_tools.h"
#include <algorithm>
#include "ui/settings.h"
#include "ui/themestate.h"
#include <QAction>
#include <QBuffer>
#include <QCoreApplication>
#include <QTimer>

namespace folio::fillsign {

static std::unique_ptr<sign::Db> g_db;
static std::unique_ptr<profile::Store> g_store;
sign::Db& db() {
    if (!g_db) {
        g_db = std::make_unique<sign::Db>(settings::dataDir() + "/folio.db");
        // close the SQL connection before the application object (and the SQL driver machinery) goes away
        qAddPostRoutine([] { g_store.reset(); g_db.reset(); });
    }
    return *g_db;
}
profile::Store& profiles() {
    if (!g_store) g_store = std::make_unique<profile::Store>(db());
    return *g_store;
}
static std::optional<profile::Profile> g_profile;
static bool g_profileValid = false;
std::optional<profile::Profile> defaultProfile() {
    if (!g_profileValid) { g_profile = profiles().defaultProfile(); g_profileValid = true; }
    return g_profile;
}
void invalidateProfile() { g_profileValid = false; }

QColor accentColor() { return ThemeState::instance().dark() ? QColor(0x6b, 0x9b, 0xff) : QColor(0x25, 0x63, 0xeb); }

QString imageDataUrl(const QImage& im) {
    if (im.isNull()) return {};
    QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(b.toBase64());
}

static QHash<QString, QPointer<QObject>> g_dialogs;
void setActiveDialog(const QString& key, QObject* o) { g_dialogs[key] = o; }
QObject* activeDialog(const QString& key) { return g_dialogs.value(key); }

FillController* controller(DocumentPage* p) { return p ? p->data<FillController>("fill") : nullptr; }

FillController::FillController(DocumentPage* p, MainWindow* w) : QObject(p), page(p), win(w) {
    DocView* v = p->view();
    form = new FormOverlay(p);
    cover = new CoverTool(p);
    author = new AuthorTool(p);
    place = new PlaceTool(p);
    autofill = new AutofillCtl(this);
    for (Overlay* o : std::initializer_list<Overlay*>{form, cover, author, place}) v->addOverlay(o);
    // Form fields must win over text selection and other generic overlays added by features installed after us.
    QTimer::singleShot(0, p, [v, f = QPointer<FormOverlay>(form)] { if (f) { v->removeOverlay(f); v->addOverlay(f); } });
    p->addCanvasItem("fillsign", qmlUrl("fillsign/FillCanvas"), this);
    p->addInspector("fill-props", tr("Form fields"), qmlUrl("fillsign/FillFieldsPanel"), this);
    p->addInspector("fill-autofill", tr("Auto-fill"), qmlUrl("fillsign/FillAutofillPanel"), autofill);
    p->setData("fill", this);
    connect(form, &FormOverlay::authoringChanged, this, &FillController::authoringChanged);
    connect(p, &DocumentPage::modeChanged, this, [this](Mode m) { syncMode(m); });
    connect(author, &AuthorTool::toolChanged, this, [this] {
        // keep the pressed button of the Edit form toolbar in step with the tool (the panel and the keyboard also change it)
        static const char* ids[] = {"author.select", "author.text", "author.multiline", "author.checkbox", "author.radio", "author.dropdown", "author.listbox", "author.button", "author.signature"};
        const int i = author->fieldToolInt() + 1;
        if (QAction* a = win->action(ids[std::clamp(i, 0, 8)])) { QSignalBlocker b(a); a->setChecked(true); }
    });
    QTimer::singleShot(0, this, [this] { syncMode(page->mode()); });          // a document opened while Edit form is the mode
}

// Field authoring (draw, select, edit, detect) belongs to the Edit form mode and to nothing else: Fill & Sign only fills.
void FillController::syncMode(Mode m) {
    if (m != Mode::FillSign && (page->view()->tool() == cover || page->view()->tool() == place)) stopTools();
    if (m == Mode::EditForm) {
        if (!form->authoring()) {
            useTool(author);
            form->setAuthoring(true);
            form->refreshNow();
            page->showInspector("fill-props");
            author->refreshPanel();
            emit authoringChanged();
        }
    } else if (form->authoring()) {
        if (page->view()->tool() == author) stopTools();
        form->setAuthoring(false);
        author->clearProposals();                                // leaving the mode drops the proposals; the field edits stay in the undo history
        if (page->activeInspector() == "fill-props") page->hideInspector();
        emit authoringChanged();
    }
    emit modeChanged();
}

Overlay* FillController::pointerTool() const {
    if (page->mode() != Mode::FillSign) return nullptr;
    return page->data<annot::AnnotTool>("annotate-tool");
}
void FillController::syncToolActions() {
    for (const char* id : {"fill.cover.text", "fill.cover.check", "fill.cover.cross"}) if (QAction* a = win->action(id)) { QSignalBlocker b(a); a->setChecked(false); }
    if (page->view()->tool() == cover) {
        const char* id = cover->mode() == CoverTool::Mode::Text ? "fill.cover.text" : cover->mode() == CoverTool::Mode::Check ? "fill.cover.check" : "fill.cover.cross";
        if (QAction* a = win->action(id)) { QSignalBlocker b(a); a->setChecked(true); }
    }
}
void FillController::useTool(Overlay* t) {
    DocView* v = page->view();
    Overlay* target = t ? t : pointerTool();
    if (v->tool() == target) return;
    if (v->tool() == cover) cover->cancel();
    if (v->tool() == place) place->cancel();
    form->closeEditor(true);
    v->setTool(target);
    v->update();
    syncToolActions();
    if (t == cover) cover->toolActivated();
    emit author->activeChanged();
}
void FillController::goToField(qint64 id) {
    if (form->authoring()) {
        author->select(id);
        if (auto f = fill::findField(*page->doc(), id)) page->view()->ensureVisible(f->page, f->rect, 60);
    } else form->focusField(id);
}
void FillController::stopTools() { useTool(nullptr); }

double settings_percent() { return settings::store().value("fill/defaultSizePercent", 100).toDouble(); }

} // namespace folio::fillsign
