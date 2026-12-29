#include "features/fill_guide.h"
#include "core/fill_detect.h"
#include "core/opt_ocr.h"
#include "features/fill_ctl.h"
#include "core/edit_text.h"
#include "features/opt_ocr_ui.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QSet>

namespace folio::fillsign {
void editProfilesDialog(MainWindow& w);

GuideController::GuideController(DocumentPage* p, MainWindow* w) : QObject(p), m_page(p), m_win(w) {
    setObjectName("fill-guide");
    m_timer.setSingleShot(true); m_timer.setInterval(350);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
    connect(p, &DocumentPage::modeChanged, this, [this] { m_timer.start(); });
    connect(p->view(), &DocView::currentPageChanged, this, [this] { if (m_shown) { m_shown = false; emit changed(); } m_timer.start(); });
    connect(p->doc(), &PdfDoc::changed, this, [this] { m_timer.start(); });
    m_timer.start();
}

QObject* GuideController::offerObj() const { auto* c = controller(m_page); return c ? static_cast<QObject*>(c->ai) : nullptr; }

QString GuideController::stateKey(int pg) const {
    // the page state that matters for the banner: its text (a scan read by OCR is another state). Making fields on the page (Cover and
    // type, Create) is the person's own work and does not bring a dismissed banner back.
    return QString::number(m_page->doc()->textLines(pg).isEmpty() ? 0 : 1);
}

void GuideController::refresh() {
    const Mode mode = m_page->mode();
    const int pg = m_page->view()->currentPage();
    PdfDoc* d = m_page->doc();
    FillController* fc = controller(m_page);
    bool show = false;
    QString kind, state, text, action, secondary, secondary2;
    if (!m_page->locked()) {
        if (mode == Mode::FillSign && fc) {
            const bool hasText = !d->textLines(pg).isEmpty();
            smartfill::DocKind dk = smartfill::classify(*d, pg);
            if (dk == smartfill::DocKind::Flat && fill::isPictureOnly(*d, pg)) dk = smartfill::DocKind::Scanned;   // a scan whose text was recognised is still a picture
            const QString key = stateKey(pg);
            const bool dismissed = m_dismissed.contains(pg) && m_dismissed.value(pg) == key;
            const bool acted = m_acted.contains(pg) && m_acted.value(pg) == (hasText ? 1 : 0);
            if (fc->form->xfa()) {                                              // a blocking problem outranks everything
                show = !dismissed; kind = "blocked"; state = pipeStateName(PipeState::Fillable);
                text = tr("This dynamic XFA form can't be edited.");
            } else if (fc->ai->active() && fc->ai->page() == pg && acted && !dismissed) {   // after a poor local step: ONE notice, a tick per failed step
                show = true; kind = "ai"; state = pipeStateName(fc->pipeState());
                text = fc->ai->text();
                action = tr("Try with AI");
            } else if (!dismissed && !acted) {
                show = true;
                switch (dk) {
                case smartfill::DocKind::Fillable: {
                    kind = "fillable"; state = pipeStateName(PipeState::Fillable);
                    text = tr("Form with %n field(s). Auto-fill fills them from your profile.", "", fill::fieldCount(fill::listFields(*d)));   // the field count is part of this one banner
                    action = tr("Auto-fill");
                    break;
                }
                case smartfill::DocKind::Flat:
                    kind = "flat"; state = pipeStateName(PipeState::Flat);
                    text = tr("This page has no form fields. Auto-fill finds the boxes on it and fills them from your profile.");
                    action = tr("Auto-fill");
                    secondary = tr("Detect fields");                            // detect and review the fields, without filling
                    break;
                case smartfill::DocKind::Scanned:
                    kind = "scanned";
                    if (!hasText && !fc->autofill->ocrSkipped(pg) && opt::ocrAvailable()) {
                        state = pipeStateName(PipeState::ScanNoText);
                        text = tr("This page is a scan. Auto-fill reads its text, finds the fields and matches your data in one step.");
                        action = tr("Auto-fill");
                        secondary = tr("Skip reading"); secondary2 = tr("Detect fields");
                    } else if (!hasText && !opt::ocrAvailable()) {
                        state = pipeStateName(PipeState::ScanNoText);
                        text = tr("This page is a scan and text reading is not available here. Auto-fill can still look for the lines to fill.");
                        action = tr("Auto-fill"); secondary = tr("Detect fields");
                    } else {
                        state = pipeStateName(PipeState::ScanText);
                        text = tr("This page is a scan. Auto-fill finds the fields and matches your data.");
                        action = tr("Auto-fill"); secondary = tr("Detect fields");
                    }
                    break;
                }
            }
        } else if (mode != Mode::FillSign && opt::ocrAvailable() && edit::looksScanned(*d, pg) && !m_dismissed.contains(pg)) {
            show = true; kind = "scan"; state = pipeStateName(PipeState::ScanNoText);          // other modes: the one OCR action, same component and rules
            text = tr("This page is a scan: its text cannot be searched or selected.");
            action = tr("Read text (OCR)");
        }
    }
    if (show == m_shown && kind == m_kind && state == m_state && text == m_text && action == m_action && secondary == m_secondary && secondary2 == m_secondary2) return;
    m_shown = show; m_kind = kind; m_state = state; m_text = text; m_action = action; m_secondary = secondary; m_secondary2 = secondary2;
    emit changed();
}

bool GuideController::d_hasText(int pg) const { return !m_page->doc()->textLines(pg).isEmpty(); }

void GuideController::run() {
    FillController* c = controller(m_page);
    const int pg = m_page->view()->currentPage();
    if (m_kind == "scan") { opt::showOcr(*m_win); return; }
    if (!c) return;
    if (m_kind == "ai") { c->ai->run(); m_timer.start(); return; }
    if (m_kind == "blocked") return;
    if (!defaultProfile()) {
        editProfilesDialog(*m_win);
        if (!defaultProfile()) return;
    }
    m_acted[pg] = 0;                       // the review panel takes over from here; the banner returns for the AI offer or when the page text changes
    m_dismissed.remove(pg);
    m_shown = false; emit changed();
    c->page->showInspector("fill-autofill");
    c->autofill->run();
    m_acted[pg] = d_hasText(pg) ? 1 : 0;                                  // the banner comes back for the AI offer, or when the page text changes
    refresh();
}

void GuideController::detectOnly() {
    FillController* c = controller(m_page);
    const int pg = m_page->view()->currentPage();
    m_dismissed[pg] = stateKey(pg); m_shown = false; emit changed();
    if (c && !c->autofill->ocrSkipped(pg)) c->autofill->readIfScan({pg});          // scans: the text first, OCR is never skipped on this path
    m_win->triggerCommand("author.detect");
}

void GuideController::skip() {
    FillController* c = controller(m_page);
    const int pg = m_page->view()->currentPage();
    if (m_secondary == tr("Skip reading")) { if (c) c->autofill->skipOcr(pg); refresh(); return; }
    detectOnly();
}
void GuideController::secondary2() { detectOnly(); }

void GuideController::dismiss() {
    const int pg = m_page->view()->currentPage();
    m_dismissed[pg] = stateKey(pg);
    if (m_kind == "ai") if (auto* c = controller(m_page)) c->ai->clearAll();
    if (m_shown) { m_shown = false; emit changed(); }
}

class FillGuideFeature : public Feature {
public:
    const char* id() const override { return "fill-guide"; }
    void install(MainWindow& w) override { m_win = &w; }
    void documentOpened(DocumentPage& p) override {
        auto* c = new GuideController(&p, m_win);
        p.setData("fill-guide", c);
        // the banner follows the AI offer as it changes (the controller of the document is created by its own feature)
        QTimer::singleShot(0, c, [c, pg = &p] { if (auto* fc = controller(pg)) QObject::connect(fc->ai, &AiOffer::changed, c, [c] { c->refresh(); }); c->refresh(); });
        p.addCanvasItem("fill-guide", qmlUrl("fillsign/FillGuideBanner"), c);                         // every mode: the one banner
    }
private:
    MainWindow* m_win = nullptr;
};
FOLIO_FEATURE(FillGuideFeature)

} // namespace folio::fillsign
