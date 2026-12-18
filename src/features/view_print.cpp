#include "features/view_print.h"
#include "core/view_async.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QFileInfo>
#include <QPainter>
#include <QPointer>
#include <QPrintDialog>
#include <QThread>
#include <QTimer>
#include <cmath>

namespace folio::print {
namespace { std::function<bool(QPrinter&)> g_dialogHook; }
void setDialogHook(std::function<bool(QPrinter&)> f) { g_dialogHook = std::move(f); }

QList<int> pagesFor(const QPrinter& pr, int n) {
    QList<int> out;
    int from = 1, to = n;
    if (pr.printRange() == QPrinter::PageRange) { from = std::max(1, pr.fromPage()); to = pr.toPage() > 0 ? std::min(n, pr.toPage()) : n; }
    for (int i = from; i <= to; ++i) out << i - 1;
    return out;
}

bool printPages(const PdfDoc& doc, QPrinter& printer, const Request& req, const std::atomic<bool>& cancel,
                const std::function<void(int, int)>& progress, QString* error) {
    if (req.pages.isEmpty()) { if (error) *error = QObject::tr("There is nothing to print."); return false; }
    QPainter painter;
    const int copies = std::max(1, req.copies);
    // order of pages including software copies: collated = 1 2 3 1 2 3, otherwise 1 1 2 2 3 3
    QList<int> order;
    if (req.collate) for (int c = 0; c < copies; ++c) order += req.pages;
    else for (int p : req.pages) for (int c = 0; c < copies; ++c) order << p;
    // per-page orientation: the first page is set before begin()
    auto orient = [&](int page) { return doc.pageSize(page).width() > doc.pageSize(page).height() ? QPageLayout::Landscape : QPageLayout::Portrait; };
    printer.setPageOrientation(orient(order.first()));
    if (!painter.begin(&printer)) { if (error) *error = QObject::tr("The printer could not be opened."); return false; }
    bool first = true;
    int done = 0;
    for (int page : order) {
        if (cancel) { painter.end(); if (error) *error = QObject::tr("Printing was cancelled."); return false; }
        if (!first) {
            printer.setPageOrientation(orient(page));
            if (!printer.newPage()) { painter.end(); if (error) *error = QObject::tr("The printer rejected a page."); return false; }
        }
        first = false;
        const QSizeF ps = doc.pageSize(page);                                   // points
        const QRectF dev = printer.pageRect(QPrinter::DevicePixel);            // printable area in device pixels
        const double devDpi = std::max(1, printer.resolution());
        double fit = std::min(dev.width() / (ps.width() / 72.0 * devDpi), dev.height() / (ps.height() / 72.0 * devDpi));
        const double k = req.scale == Scale::FitToPage ? fit : 1.0;             // device px per page-space unit = devDpi/72 * k
        const double targetW = ps.width() / 72.0 * devDpi * k, targetH = ps.height() / 72.0 * devDpi * k;
        const double offX = std::max(0.0, (dev.width() - targetW) / 2), offY = req.scale == Scale::FitToPage ? std::max(0.0, (dev.height() - targetH) / 2) : 0.0;
        const double renderDpi = std::min<double>(devDpi, req.maxDpi);
        const double rs = renderDpi / 72.0 * k;                                 // render scale (px per point)
        const int pw = int(std::ceil(ps.width() * rs)), ph = int(std::ceil(ps.height() * rs));
        const double back = targetW / std::max(1, pw);                          // render px -> device px
        painter.save();
        painter.setClipRect(QRectF(0, 0, dev.width(), dev.height()));
        const int band = std::max(64, int(8e6 / std::max(1, pw)));             // ~32 MB of RGBA per band
        for (int y = 0; y < ph; y += band) {
            if (cancel) { painter.restore(); painter.end(); if (error) *error = QObject::tr("Printing was cancelled."); return false; }
            RenderOptions o; o.scale = rs; o.devRect = QRect(0, y, pw, std::min(band, ph - y));
            QImage img;
            try { img = doc.render(page, o); } catch (const std::exception& e) { painter.restore(); painter.end(); if (error) *error = QString::fromUtf8(e.what()); return false; }
            painter.drawImage(QRectF(offX, offY + y * back, img.width() * back, img.height() * back + 0.5), img);
        }
        painter.restore();
        ++done;
        if (progress) progress(done, int(order.size()));
    }
    painter.end();
    return true;
}

Job::Job(PdfDoc* doc, QPrinter* printer, Request req, QObject* parent) : QObject(parent), m_doc(doc), m_printer(printer), m_req(std::move(req)) {}
Job::~Job() { m_alive = false; m_cancel = true; while (m_running) QThread::msleep(5); delete m_printer; }

void Job::start() {
    m_running = true;
    QPointer<Job> self(this);
    view::runAsync([this, self] {
        QString err;
        bool ok = false;
        try { ok = printPages(*m_doc, *m_printer, m_req, m_cancel, [self, this](int d, int t) { QObject* o = m_alive ? self.data() : nullptr; if (o) QMetaObject::invokeMethod(o, [self, d, t] { if (self) emit self->progress(d, t); }, Qt::QueuedConnection); }, &err); }
        catch (const std::exception& e) { err = QString::fromUtf8(e.what()); }
        const bool alive = m_alive;
        m_running = false;                       // after this the Job may be destroyed: touch nothing but `self`
        QObject* o = alive ? self.data() : nullptr;
        if (o) QMetaObject::invokeMethod(o, [self, ok, err] { if (self) emit self->finished(ok, err); }, Qt::QueuedConnection);
    });
}
}

namespace folio {
class ViewPrint : public Feature {
public:
    const char* id() const override { return "view-print"; }
    void install(MainWindow& w) override {
        auto* a = w.addCommand("file.print", QObject::tr("&Print…"), "printer", QKeySequence::Print, w.menu("file"));
        QObject::connect(a, &QAction::triggered, &w, [&w] { run(w); });
    }
    /// Two steps: our own options (page scaling), then the system print dialog (printer, range, copies).
    static void run(MainWindow& w) {
        DocumentPage* p = w.current();
        if (!p) return;
        const QString scale = settings::store().value("print/scale", "fit").toString();
        const QVariantMap opt = w.execDialog("view/ViewPrintDialog", {{"scaling", scale}});
        if (!opt.value("accepted").toBool()) return;
        const QString chosen = opt.value("scale").toString() == "actual" ? "actual" : "fit";
        settings::store().setValue("print/scale", chosen);
        auto printer = std::make_unique<QPrinter>(QPrinter::HighResolution);
        printer->setFullPage(false);
        printer->setDocName(QFileInfo(p->path()).fileName());
        printer->setFromTo(1, p->doc()->pageCount());
        if (print::g_dialogHook) {
            if (!print::g_dialogHook(*printer)) return;
        } else {
            QPrintDialog dlg(printer.get(), nullptr);
            dlg.setOption(QAbstractPrintDialog::PrintPageRange);
            dlg.setOption(QAbstractPrintDialog::PrintCollateCopies);
            dlg.setMinMax(1, p->doc()->pageCount());
            dlg.setWindowTitle(QObject::tr("Print"));
            if (dlg.exec() != QDialog::Accepted) return;
        }
        print::Request req;
        req.pages = print::pagesFor(*printer, p->doc()->pageCount());
        req.scale = chosen == "actual" ? print::Scale::ActualSize : print::Scale::FitToPage;
        req.collate = printer->collateCopies();
        req.copies = printer->supportsMultipleCopies() ? 1 : printer->copyCount();
        start(w, p, printer.release(), req);
    }
    static print::Job* start(MainWindow& w, DocumentPage* p, QPrinter* printer, const print::Request& req) {
        auto* job = new print::Job(p->doc(), printer, req, p);
        const QString title = QObject::tr("Printing %1…").arg(p->title());
        auto task = QSharedPointer<QPointer<ProgressTask>>::create();
        // the progress dialog only appears when printing takes a while
        QTimer::singleShot(400, job, [&w, job, task, title] {
            if (!job->running()) return;
            ProgressTask* t = w.beginProgress(title, {}, true);
            *task = t;
            QObject::connect(t, &ProgressTask::cancelRequested, job, &print::Job::cancel);
        });
        QObject::connect(job, &print::Job::progress, job, [task](int d, int total) {
            if (ProgressTask* t = task->data()) { t->setValue(total > 0 ? double(d) / total : -1); t->setText(QObject::tr("Page %1 of %2").arg(d).arg(total)); }
        });
        QObject::connect(job, &print::Job::finished, &w, [&w, job, task](bool ok, const QString& err) {
            if (ProgressTask* t = task->data()) w.endProgress(t);
            if (ok) w.toast(QObject::tr("Sent to the printer."));
            else if (!err.contains("cancel", Qt::CaseInsensitive)) w.error(QObject::tr("Folio could not print the document."), err);
            job->deleteLater();
        });
        job->start();
        return job;
    }
};
FOLIO_FEATURE(ViewPrint)
} // namespace folio
