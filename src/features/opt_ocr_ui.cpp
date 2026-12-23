// OCR dialog, progress and the "this page is a scan" banner (FR-OCR-01..06, 09).
#include <QDir>
#include "features/opt_ocr_ui.h"
#include "core/edit_text.h"
#include "core/opt_ocr.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QEventLoop>
#include <QThread>
#include <atomic>
#include <memory>

namespace folio::opt {

bool runOcr(MainWindow& w, DocumentPage* page, const QList<int>& pages, const QStringList& langs, int dpi) {
    PdfDoc* doc = page->doc();
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    auto done = std::make_shared<std::atomic<int>>(0);
    auto result = std::make_shared<OcrResult>();
    auto err = std::make_shared<QString>();
    ProgressTask* task = w.beginProgress(QObject::tr("Recognising text…"), QObject::tr("%n page(s)", nullptr, pages.size()), true);
    task->setObjectName("ocr-progress");
    task->setValue(0);
    QObject::connect(task, &ProgressTask::cancelRequested, task, [cancel] { cancel->store(true); });
    QThread* th = QThread::create([=] {
        *result = recognizePages(*doc, pages, langs, dpi, [done](int d, int) { done->store(d); }, cancel.get(), err.get());
    });
    QEventLoop loop;
    QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
    const int total = std::max(1, int(pages.size()));
    QTimer tick; QObject::connect(&tick, &QTimer::timeout, task, [&] { task->setValue(double(done->load()) / total); task->setText(QObject::tr("Page %1 of %2").arg(std::min(done->load() + 1, total)).arg(total)); });
    tick.start(80);
    th->start();
    loop.exec();
    th->wait(); delete th;
    tick.stop();
    const bool wasCancelled = cancel->load();
    w.endProgress(task);
    if (wasCancelled) { w.toast(QObject::tr("OCR cancelled; the document was not changed.")); return false; }
    if (!err->isEmpty()) { w.error(QObject::tr("Text recognition failed."), *err); return false; }
    int words = 0; for (auto& v : *result) words += v.size();
    if (!words) { w.toast(QObject::tr("No text was recognised.")); return false; }
    try { addTextLayer(*doc, *result); }
    catch (const std::exception& e) { w.error(QObject::tr("The text layer could not be written."), QString::fromUtf8(e.what())); return false; }
    w.toast(QObject::tr("Recognised %n word(s)", nullptr, words), [doc] { doc->undo(); });
    return true;
}

// Runs detectLanguage on a worker thread behind an indeterminate progress card, so the window stays responsive.
static QString detectLanguageAsync(MainWindow& w, DocumentPage* page, const QStringList& installed) {
    if (installed.size() < 2) return installed.value(0);
    PdfDoc* doc = page->doc();
    const int pg = page->view()->currentPage();
    auto out = std::make_shared<QString>();
    ProgressTask* task = w.beginProgress(QObject::tr("Detecting the language…"), QString(), false);
    task->setObjectName("ocr-detect-progress");
    QThread* th = QThread::create([=] { *out = detectLanguage(*doc, pg, installed); });
    QEventLoop loop;
    QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
    th->start();
    loop.exec();
    th->wait(); delete th;
    w.endProgress(task);
    return *out;
}

void showOcr(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    if (!ocrAvailable()) { w.message(QObject::tr("Recognise text (OCR)"), QObject::tr("Text recognition is not available: no OCR engine or language data was found."), QMessageBox::Ok, QMessageBox::Ok, "info"); return; }
    const QStringList installed = ocrLanguages();
    // preselect the language the current page is written in (the person can still change it)
    QString guess = detectLanguageAsync(w, page, installed);
    if (guess.isEmpty()) guess = installed.contains("eng") ? "eng" : installed.value(0);
    QVariantList langs;
    for (const QString& l : installed)
        langs << QVariantMap{{"code", l}, {"label", l == "eng" ? QObject::tr("English") : l == "ita" ? QObject::tr("Italian") : l}, {"checked", l == guess}};
    const QVariantMap res = w.execDialog("app/AppOcrDialog", {{"languages", langs}, {"dataFolder", QDir::toNativeSeparators(userTessdataDir())}});
    if (!res.value("accepted").toBool()) return;
    const QStringList sel = res.value("langs").toStringList();
    const int scope = res.value("scope").toInt();             // 0 current page, 1 all pages, 2 pages without text
    const int dpi = res.value("dpi", 300).toInt();
    if (sel.isEmpty() || sel.size() > 3) return;
    QList<int> pages;
    PdfDoc* d = page->doc();
    if (scope == 0) pages << page->view()->currentPage();
    else for (int i = 0; i < d->pageCount(); ++i) if (scope == 1 || edit::looksScanned(*d, i)) pages << i;
    if (pages.isEmpty()) { w.toast(QObject::tr("No pages to process.")); return; }
    runOcr(w, page, pages, sel, dpi);
}

// ---- banner shown above the canvas while the current page is a scan
OcrBannerController::OcrBannerController(DocumentPage* p, MainWindow* w) : QObject(p), m_page(p), m_win(w) {
    setObjectName("ocr-banner");
    m_timer.setSingleShot(true); m_timer.setInterval(350);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
    connect(p->view(), &DocView::currentPageChanged, this, [this] { if (m_shown) { m_shown = false; emit shownChanged(); } m_timer.start(); });
    connect(p->doc(), &PdfDoc::changed, this, [this] { m_timer.start(); });
    m_timer.start();
}
void OcrBannerController::refresh() {
    const int pg = m_page->view()->currentPage();
    const bool scan = !m_dismissed.contains(pg) && ocrAvailable() && edit::looksScanned(*m_page->doc(), pg);
    if (scan == m_shown) return;
    m_shown = scan;
    emit shownChanged();
}
void OcrBannerController::run() { showOcr(*m_win); }
void OcrBannerController::dismiss() { m_dismissed.insert(m_page->view()->currentPage()); if (m_shown) { m_shown = false; emit shownChanged(); } }

class OcrFeature : public Feature {
public:
    const char* id() const override { return "ocr"; }
    void install(MainWindow& w) override {
        m_win = &w;
    }
    void documentOpened(DocumentPage& p) override {
        auto* c = new OcrBannerController(&p, m_win);
        p.addCanvasItem("ocr-banner", qmlUrl("app/AppOcrBanner"), c);
    }
private:
    MainWindow* m_win = nullptr;
};
FOLIO_FEATURE(OcrFeature)

} // namespace folio::opt
