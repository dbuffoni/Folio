#include "features/organise_export_ui.h"
#include "core/organise_ops.h"
#include "features/organise_job.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/settings.h"
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>

namespace folio {

ExportController::ExportController(MainWindow* win, DocumentPage* page) : DialogCtl(win), m_page(page) {
    qRegisterMetaType<folio::exportimg::Result>();
    m_range = tr("1-%1").arg(page->doc()->pageCount());
    m_folder = settings::store().value("export/dir", QFileInfo(page->path()).absolutePath()).toString();
}

exportimg::Options ExportController::options(QString* err) const {
    exportimg::Options o;
    o.format = exportimg::Format(m_format);
    o.dpi = m_dpi;
    o.quality = m_quality;
    o.nameTemplate = m_template;
    QString e;
    if (!organise::parseRanges(m_range, m_page->doc()->pageCount(), &o.pages, &e) || o.pages.isEmpty()) {
        if (err) *err = e.isEmpty() ? tr("No pages selected.") : e;
    } else if (m_zip) {
        o.zipPath = m_zipPath.trimmed();
        if (o.zipPath.isEmpty() && err) *err = tr("Choose the zip archive.");
    } else {
        o.folder = m_folder.trimmed();
        if (o.folder.isEmpty() && err) *err = tr("Choose the output folder.");
    }
    return o;
}
QString ExportController::info() const { QString e; options(&e); return e; }

void ExportController::start(ProgressTask* task) {
    QString e;
    exportimg::Options o = options(&e);
    if (!e.isEmpty() || m_busy) return;
    if (o.zipPath.isEmpty()) { QDir().mkpath(o.folder); settings::store().setValue("export/dir", o.folder); }
    else if (!o.zipPath.endsWith(".zip", Qt::CaseInsensitive)) o.zipPath += ".zip";
    const QString base = QFileInfo(m_page->path()).completeBaseName().isEmpty() ? tr("page") : QFileInfo(m_page->path()).completeBaseName();
    // The worker renders from a private copy of the current state, so edits during the export cannot interfere.
    QString err;
    QByteArray bytes = m_page->doc()->toBytes({}, &err);
    std::shared_ptr<PdfDoc> copy(bytes.isEmpty() ? nullptr : PdfDoc::openData(bytes, QString(), &err));
    if (!copy) { m_win->error(tr("The document could not be read."), err); exportimg::Result r; r.error = err; emit finished(r); return; }
    m_busy = true;
    emit changed();
    QPointer<ExportController> self(this);
    organise::runJob<exportimg::Result>(task, nullptr, [copy, base, o](const std::atomic<bool>& c, const organise::ProgressFn& pr) { return exportimg::exportPages(*copy, base, o, &c, pr); },
        [self, w = m_win](exportimg::Result r) {
            if (r.cancelled) w->toast(QObject::tr("Export cancelled after %n image(s)", nullptr, r.written));
            else if (!r.error.isEmpty()) w->error(QObject::tr("The export failed."), r.error);
            else w->toast(QObject::tr("Exported %n image(s)", nullptr, r.written));
            if (self) { self->m_busy = false; emit self->changed(); emit self->finished(r); }
        });
}

void showExportImages(MainWindow& w, DocumentPage* source) {
    if (!source) source = w.current();
    if (!source) return;
    ExportController c(&w, source);
    while (true) {
        const QVariantMap res = w.execDialog("organise/ExportImagesDialog", {{"pageCount", source->doc()->pageCount()}}, &c);
        if (!res.value("accepted").toBool() || !c.canStart()) return;
        ProgressTask* t = w.beginProgress(QObject::tr("Exporting pages…"), {}, true);
        QEventLoop loop;
        bool ok = true;
        QObject::connect(&c, &ExportController::finished, &loop, [&](const exportimg::Result& r) { ok = r.error.isEmpty() && !r.cancelled; loop.quit(); });
        c.start(t);
        if (c.busy()) loop.exec();
        w.endProgress(t);
        if (ok) return;
    }
}

// ---- snapshot ----
void SnapshotTool::paintPage(QPainter& p, DocView&, int page) {
    if (!m_drag || page != m_page) return;
    QRectF r = QRectF(m_a, m_b).normalized();
    p.save();
    p.setBrush(QColor(0, 120, 215, 40));
    QPen pen(QColor(0, 120, 215), 0);
    pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.drawRect(r);
    p.restore();
}
bool SnapshotTool::mousePress(DocView& v, const PageHit& h, QMouseEvent* e) {
    if (v.tool() != this || e->button() != Qt::LeftButton || !h.valid()) return false;
    perf::LatencyMeter::instance().begin("snapshot");
    m_page = h.page; m_a = m_b = h.pt; m_drag = true;
    emit updateRequested();
    return true;
}
bool SnapshotTool::mouseMove(DocView& v, const PageHit&, QMouseEvent* e) {
    if (!m_drag) return false;
    perf::LatencyMeter::instance().begin("snapshot");
    PageHit h = v.hitTest(e->position(), true);
    if (h.page == m_page) m_b = h.pt;
    emit updateRequested();
    return true;
}
bool SnapshotTool::mouseRelease(DocView& v, const PageHit&, QMouseEvent* e) {
    if (!m_drag) return false;
    PageHit h = v.hitTest(e->position(), true);
    if (h.page == m_page) m_b = h.pt;
    m_drag = false;
    QRectF r = QRectF(m_a, m_b).normalized().intersected(QRectF(QPointF(0, 0), v.doc()->pageSize(m_page)));
    emit updateRequested();
    if (r.width() < 2 || r.height() < 2) return true;
    QImage img = exportimg::renderArea(*v.doc(), m_page, r, kDpi);
    if (!img.isNull()) { QApplication::clipboard()->setImage(img); emit captured(img); }
    return true;
}
bool SnapshotTool::keyPress(DocView& v, QKeyEvent* e) {
    if (e->key() != Qt::Key_Escape || v.tool() != this) return false;
    m_drag = false; emit updateRequested(); emit cancelled();
    return true;
}

class SnapshotFeature : public Feature {
public:
    const char* id() const override { return "organise-snapshot"; }
    void install(MainWindow& w) override {
        m_win = &w;
        m_act = w.addCommand("tools.snapshot", QObject::tr("Copy area as &image (Snapshot)"), "camera", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), w.menu("tools"));
        m_act->setCheckable(true);
        m_act->setToolTip(QObject::tr("Drag a rectangle on a page to copy it as an image (Ctrl+Shift+C)"));
        QObject::connect(m_act, &QAction::toggled, &w, [this](bool on) {
            auto* p = m_win->current();
            auto* t = p ? p->data<SnapshotTool>("snapshot-tool") : nullptr;
            if (!t) return;
            if (on) { if (m_win->mode() != Mode::View) m_win->setMode(Mode::View); p->view()->setTool(t); }
            else if (p->view()->tool() == t) p->view()->setTool(nullptr);
        });
    }
    void documentOpened(DocumentPage& p) override {
        auto* t = new SnapshotTool(p.view());
        p.view()->addOverlay(t);
        p.setData("snapshot-tool", t);
        MainWindow* w = p.window();
        QObject::connect(t, &SnapshotTool::captured, t, [this, w](const QImage&) {
            m_act->setChecked(false);
            w->toast(QObject::tr("Copied the selected area to the clipboard"));
        });
        QObject::connect(t, &SnapshotTool::cancelled, t, [this] { m_act->setChecked(false); });
    }
private:
    MainWindow* m_win = nullptr;
    QAction* m_act = nullptr;
};
FOLIO_FEATURE(SnapshotFeature)

} // namespace folio
