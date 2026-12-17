// OCR dialog, progress and the "this page is a scan" banner (FR-OCR-01..06, 09).
#include "core/edit_text.h"
#include "core/opt_ocr.h"
#include "features/edit_ui.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <memory>

namespace folio::opt {

/// Runs OCR on `pages` in a worker thread (progress + cancel), then writes the text layer as one undo step.
bool runOcr(MainWindow& w, DocumentPage* page, const QList<int>& pages, const QStringList& langs, int dpi) {
    PdfDoc* doc = page->doc();
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    auto done = std::make_shared<std::atomic<int>>(0);
    auto result = std::make_shared<OcrResult>();
    auto err = std::make_shared<QString>();
    QProgressDialog pd(QObject::tr("Recognising text…"), QObject::tr("Cancel"), 0, pages.size(), &w);
    pd.setObjectName("ocr-progress");
    pd.setWindowModality(Qt::WindowModal); pd.setMinimumDuration(0); pd.setValue(0);
    QObject::connect(&pd, &QProgressDialog::canceled, &pd, [cancel] { cancel->store(true); });
    QThread* th = QThread::create([=] {
        *result = recognizePages(*doc, pages, langs, dpi, [done](int d, int) { done->store(d); }, cancel.get(), err.get());
    });
    QEventLoop loop;
    QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
    QTimer tick; QObject::connect(&tick, &QTimer::timeout, &pd, [&] { pd.setValue(done->load()); });
    tick.start(80);
    th->start();
    loop.exec();
    th->deleteLater();
    tick.stop();
    const bool wasCancelled = cancel->load();
    QObject::disconnect(&pd, nullptr, nullptr, nullptr);
    pd.close();
    if (wasCancelled) { w.toast(QObject::tr("OCR cancelled; the document was not changed.")); return false; }
    if (!err->isEmpty()) { w.error(QObject::tr("Text recognition failed."), *err); return false; }
    int words = 0; for (auto& v : *result) words += v.size();
    if (!words) { w.toast(QObject::tr("No text was recognised.")); return false; }
    try { addTextLayer(*doc, *result); }
    catch (const std::exception& e) { w.error(QObject::tr("The text layer could not be written."), QString::fromUtf8(e.what())); return false; }
    w.toast(QObject::tr("Recognised %n word(s)", nullptr, words), [doc] { doc->undo(); });
    return true;
}

void showOcr(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    if (!ocrAvailable()) { QMessageBox::information(&w, QObject::tr("Recognise text (OCR)"), QObject::tr("Text recognition is not available: no OCR engine or language data was found.")); return; }
    const QStringList langs = ocrLanguages();
    QDialog dlg(&w);
    dlg.setObjectName("ocr-dialog");
    dlg.setWindowTitle(QObject::tr("Recognise text (OCR)"));
    auto* form = new QFormLayout(&dlg);
    form->addRow(new QLabel(QObject::tr("Adds an invisible text layer so the pages become searchable and selectable. The page images are not changed.")));
    QList<QCheckBox*> boxes;
    for (const QString& l : langs) {
        QString label = l == "eng" ? QObject::tr("English") : l == "ita" ? QObject::tr("Italian") : l;
        auto* c = new QCheckBox(label); c->setProperty("code", l); c->setChecked(l == "eng"); c->setAccessibleName(label);
        form->addRow(c); boxes << c;
    }
    auto* hint = new QLabel(QObject::tr("Select up to three languages.")); form->addRow(hint);
    auto* scope = new QComboBox; scope->setAccessibleName(QObject::tr("Pages"));
    scope->addItem(QObject::tr("Current page")); scope->addItem(QObject::tr("All pages")); scope->addItem(QObject::tr("Pages without text"));
    scope->setCurrentIndex(0);
    auto* dpi = new QComboBox; dpi->setAccessibleName(QObject::tr("Resolution")); dpi->addItem("200 dpi", 200); dpi->addItem("300 dpi", 300); dpi->setCurrentIndex(1);
    form->addRow(QObject::tr("Pages"), scope); form->addRow(QObject::tr("Resolution"), dpi);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* ok = bb->addButton(QObject::tr("&Recognise"), QDialogButtonBox::AcceptRole);
    form->addRow(bb);
    auto check = [=] {
        int n = 0; for (auto* c : boxes) n += c->isChecked();
        ok->setEnabled(n >= 1 && n <= 3);
    };
    for (auto* c : boxes) QObject::connect(c, &QCheckBox::toggled, &dlg, check);
    check();
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    QStringList sel; for (auto* c : boxes) if (c->isChecked()) sel << c->property("code").toString();
    QList<int> pages;
    PdfDoc* d = page->doc();
    if (scope->currentIndex() == 0) pages << page->view()->currentPage();
    else for (int i = 0; i < d->pageCount(); ++i) if (scope->currentIndex() == 1 || edit::looksScanned(*d, i)) pages << i;
    if (pages.isEmpty()) { w.toast(QObject::tr("No pages to process.")); return; }
    runOcr(w, page, pages, sel, dpi->currentData().toInt());
}

// banner shown above the canvas while the current page is a scan
class OcrBanner : public QFrame {
public:
    OcrBanner(DocumentPage* p) : QFrame(p->view()->viewport()), m_page(p) {
        setObjectName("ocr-banner");
        setFrameShape(QFrame::StyledPanel);
        setAutoFillBackground(true);
        auto* l = new QHBoxLayout(this);
        l->addWidget(new QLabel(tr("This page is a scan: its text cannot be searched or selected.")));
        auto* run = new QPushButton(icons::get("scan-text"), tr("Recognise text…")); run->setAccessibleName(tr("Recognise text"));
        auto* close = new QPushButton(tr("Dismiss")); close->setAccessibleName(tr("Dismiss"));
        l->addWidget(run); l->addWidget(close);
        connect(run, &QPushButton::clicked, this, [this] { showOcr(*m_page->window()); });
        connect(close, &QPushButton::clicked, this, [this] { m_dismissed.insert(m_page->view()->currentPage()); hide(); });
        hide();
        m_timer.setSingleShot(true); m_timer.setInterval(350);
        connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
        connect(p->view(), &DocView::currentPageChanged, this, [this] { hide(); m_timer.start(); });
        connect(p->doc(), &PdfDoc::changed, this, [this] { m_timer.start(); });
        m_timer.start();
    }
    void refresh() {
        const int pg = m_page->view()->currentPage();
        bool scan = !m_dismissed.contains(pg) && ocrAvailable() && edit::looksScanned(*m_page->doc(), pg);
        setVisible(scan);
        if (scan) { adjustSize(); move(8, 8); resize(m_page->view()->viewport()->width() - 16, sizeHint().height()); raise(); }
    }
private:
    DocumentPage* m_page; QTimer m_timer; QSet<int> m_dismissed;
};

class OcrFeature : public Feature {
public:
    const char* id() const override { return "ocr"; }
    void documentOpened(DocumentPage& p) override { new OcrBanner(&p); }
};
FOLIO_FEATURE(OcrFeature)

} // namespace folio::opt
