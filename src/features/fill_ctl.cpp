// Per-document controller and process-wide data for Fill & Sign.
#include "features/fill_ctl.h"
#include "ui/settings.h"
#include <QAction>

namespace folio::fillsign {

sign::Db& db() {
    static std::unique_ptr<sign::Db> d;
    if (!d) d = std::make_unique<sign::Db>(settings::dataDir() + "/folio.db");
    return *d;
}
profile::Store& profiles() {
    static profile::Store s(db());
    return s;
}
static std::optional<profile::Profile> g_profile;
static bool g_profileValid = false;
std::optional<profile::Profile> defaultProfile() {
    if (!g_profileValid) { g_profile = profiles().defaultProfile(); g_profileValid = true; }
    return g_profile;
}
void invalidateProfile() { g_profileValid = false; }

FillController* controller(DocumentPage* p) { return p ? p->data<FillController>("fill") : nullptr; }

FillController::FillController(DocumentPage* p, MainWindow* w) : QObject(p), page(p), win(w) {
    DocView* v = p->view();
    form = new FormOverlay(p);
    cover = new CoverTool(p);
    author = new AuthorTool(p);
    place = new PlaceTool(p);
    for (Overlay* o : std::initializer_list<Overlay*>{form, cover, author, place}) v->addOverlay(o);
    p->addInspector("fill-props", author->panel());
    p->setData("fill", this);
    connect(p, &DocumentPage::modeChanged, this, [this](Mode m) {
        if (m != Mode::FillSign) { if (page->view()->tool() == cover || page->view()->tool() == place) stopTools(); }
        if (m != Mode::Edit) { if (page->view()->tool() == author) stopTools(); author->clearProposals(); form->setAuthoring(false); }
    });
}

void FillController::useTool(Overlay* t) {
    DocView* v = page->view();
    if (v->tool() == t) return;
    if (v->tool() == cover) cover->cancel();
    if (v->tool() == place) place->cancel();
    form->closeEditor(true);
    v->setTool(t);
    v->viewport()->update();
    for (const char* id : {"fill.cover.text", "fill.cover.check", "fill.cover.cross"}) if (QAction* a = win->action(id)) { QSignalBlocker b(a); a->setChecked(false); }
    if (t == cover) {
        const char* id = cover->mode() == CoverTool::Mode::Text ? "fill.cover.text" : cover->mode() == CoverTool::Mode::Check ? "fill.cover.check" : "fill.cover.cross";
        if (QAction* a = win->action(id)) { QSignalBlocker b(a); a->setChecked(true); }
    }
}
void FillController::stopTools() { useTool(nullptr); }

} // namespace folio::fillsign

namespace folio::fillsign {
double settings_percent() { return settings::store().value("fill/defaultSizePercent", 100).toDouble(); }
}
