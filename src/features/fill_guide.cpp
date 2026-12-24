#include "features/fill_guide.h"
#include "core/fill_detect.h"
#include "core/opt_ocr.h"
#include "features/fill_ctl.h"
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

void GuideController::refresh() {
    const bool inMode = m_page->mode() == Mode::FillSign;
    const int pg = m_page->view()->currentPage();
    bool show = false;
    QString kind, text, action, secondary;
    if (inMode && !m_dismissed.contains(pg) && !m_page->locked()) {
        PdfDoc* d = m_page->doc();
        smartfill::DocKind dk = smartfill::classify(*d, pg);
        if (dk == smartfill::DocKind::Flat && fill::isPictureOnly(*d, pg)) dk = smartfill::DocKind::Scanned;   // a scan whose text was recognised is still a picture
        switch (dk) {
        case smartfill::DocKind::Fillable: {
            QSet<QString> names;
            for (const auto& f : fill::listFields(*d)) if (f.fillable()) names << f.name;
            kind = "fillable";
            text = tr("This form has %n field(s). Fill them from your profile?", "", int(names.size()));
            action = tr("Auto-fill with my data");
            break;
        }
        case smartfill::DocKind::Flat:
            kind = "flat";
            text = tr("This page has no form fields. Folio can find the boxes on it and fill them from your profile.");
            action = tr("Find boxes and auto-fill");
            secondary = tr("Detect fields");                   // leads into Edit form with the detection running
            break;
        case smartfill::DocKind::Scanned: {
            kind = "scanned";
            const bool hasText = !d->textLines(pg).isEmpty();
            if (!hasText && !m_skipped.contains(pg) && opt::ocrAvailable()) {
                text = tr("This page is a scan. Step 1 of 3: read its text, so Folio knows the printed labels and the page becomes searchable.");
                action = tr("Read the text");
                secondary = tr("Skip");
            } else if (!hasText && !opt::ocrAvailable()) {
                text = tr("This page is a scan and text recognition is not available here. Folio can still look for the lines to fill.");
                action = tr("Detect fields");
            } else {
                text = tr("This page is a scan. Step 2 of 3: detect the fields. You can move, resize, add or delete them in Edit form before filling.");
                action = tr("Detect fields");
            }
            break;
        }
        }
        show = true;
    }
    if (show == m_shown && kind == m_kind && text == m_text && action == m_action && secondary == m_secondary) return;
    m_shown = show; m_kind = kind; m_text = text; m_action = action; m_secondary = secondary;
    emit changed();
}

void GuideController::run() {
    FillController* c = controller(m_page);
    if (!c) return;
    if (m_kind == "scanned") {
        const int sp = m_page->view()->currentPage();
        const bool hasText = !m_page->doc()->textLines(sp).isEmpty();
        if (!hasText && !m_skipped.contains(sp) && opt::ocrAvailable()) {      // step 1: read the text
            QStringList langs = opt::ocrLanguages();
            QStringList pick;
            for (const char* l : {"eng", "ita"}) if (langs.contains(l)) pick << l;
            if (pick.isEmpty() && !langs.isEmpty()) pick << langs.first();
            if (pick.isEmpty() || !opt::runOcr(*m_win, m_page, {sp}, pick, 300)) return;
            refresh();                                                          // now step 2
            return;
        }
        m_dismissed << sp;                                                      // step 2: Edit form takes over
        m_shown = false;
        emit changed();
        m_win->triggerCommand("author.detect");
        return;
    }
    if (!defaultProfile()) {
        editProfilesDialog(*m_win);
        if (!defaultProfile()) return;
    }
    const int pg = m_page->view()->currentPage();
    if (m_kind == "scanned" && opt::ocrAvailable() && m_page->doc()->textLines(pg).isEmpty()) {
        QStringList langs = opt::ocrLanguages();
        QStringList pick;
        for (const char* l : {"eng", "ita"}) if (langs.contains(l)) pick << l;
        if (pick.isEmpty() && !langs.isEmpty()) pick << langs.first();
        if (pick.isEmpty() || !opt::runOcr(*m_win, m_page, {pg}, pick, 300)) return;
    }
    m_dismissed << pg;                      // the review panel takes over from here
    m_shown = false;
    emit changed();
    c->page->showInspector("fill-autofill");
    c->autofill->scan();
}

void GuideController::skip() {
    const int pg = m_page->view()->currentPage();
    if (m_kind == "flat") {                                     // "Detect fields": switch to Edit form, detection running
        m_dismissed << pg; m_shown = false; emit changed();
        m_win->triggerCommand("author.detect");
        return;
    }
    m_skipped << pg; refresh();
}

void GuideController::dismiss() { m_dismissed << m_page->view()->currentPage(); if (m_shown) { m_shown = false; emit changed(); } }

class FillGuideFeature : public Feature {
public:
    const char* id() const override { return "fill-guide"; }
    void install(MainWindow& w) override { m_win = &w; }
    void documentOpened(DocumentPage& p) override {
        auto* c = new GuideController(&p, m_win);
        p.setData("fill-guide", c);
        p.addCanvasItem("fill-guide", qmlUrl("fillsign/FillGuideBanner"), c, {int(Mode::FillSign)});
    }
private:
    MainWindow* m_win = nullptr;
};
FOLIO_FEATURE(FillGuideFeature)

} // namespace folio::fillsign
