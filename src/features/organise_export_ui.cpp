#include "features/organise_export_ui.h"
#include "core/organise_ops.h"
#include "features/organise_dialogs.h"
#include "features/organise_job.h"
#include "features/organise_tools.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/settings.h"
#include <QApplication>
#include <QPointer>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace folio {

ExportImagesDialog::ExportImagesDialog(MainWindow* win, DocumentPage* page) : QDialog(win), m_win(win), m_page(page) {
    setObjectName("export-images");
    setWindowTitle(tr("Export pages as images"));
    auto* root = new QVBoxLayout(this);
    auto* f = new QFormLayout;
    root->addLayout(f);
    m_range = new QLineEdit(tr("1-%1").arg(page->doc()->pageCount()));
    m_range->setObjectName("export-range");
    m_range->setAccessibleName(tr("Pages to export"));
    m_range->setToolTip(tr("Pages such as 1-3,7,10-"));
    f->addRow(tr("&Pages"), m_range);
    m_format = new QComboBox;
    m_format->setAccessibleName(tr("Image format"));
    m_format->addItem(tr("PNG"), int(exportimg::Format::Png));
    m_format->addItem(tr("JPEG"), int(exportimg::Format::Jpeg));
    m_format->addItem(tr("WebP"), int(exportimg::Format::WebP));
    f->addRow(tr("&Format"), m_format);
    m_dpi = new QSpinBox; m_dpi->setRange(72, 600); m_dpi->setValue(150); m_dpi->setSuffix(tr(" dpi"));
    m_dpi->setAccessibleName(tr("Resolution"));
    f->addRow(tr("&Resolution"), m_dpi);
    m_quality = new QSpinBox; m_quality->setRange(1, 100); m_quality->setValue(90);
    m_quality->setAccessibleName(tr("Quality"));
    f->addRow(tr("&Quality"), m_quality);
    m_template = new QLineEdit(QStringLiteral("{name}_{n}"));
    m_template->setAccessibleName(tr("File name template"));
    m_template->setToolTip(tr("{name} is the document name, {n} the page number"));
    f->addRow(tr("File &names"), m_template);
    m_asFolder = new QRadioButton(tr("Save in a &folder")); m_asFolder->setChecked(true);
    m_asZip = new QRadioButton(tr("Save as a &zip archive"));
    root->addWidget(m_asFolder);
    m_folder = new FilePicker(tr("Choose the output folder"), QString());
    m_folder->setAccessibleName(tr("Output folder"));
    root->addWidget(m_folder);
    root->addWidget(m_asZip);
    m_zip = new FilePicker(tr("Zip archive"), tr("Zip archives (*.zip)"));
    m_zip->setAccessibleName(tr("Zip archive"));
    root->addWidget(m_zip);
    m_info = new QLabel; root->addWidget(m_info);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close);
    m_start = bb->addButton(tr("&Export"), QDialogButtonBox::AcceptRole);
    m_start->setDefault(true);
    root->addWidget(bb);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_start, &QPushButton::clicked, this, [this] { start(); });
    const QString dir = settings::store().value("export/dir", QFileInfo(page->path()).absolutePath()).toString();
    m_folder->setPath(dir);
    auto upd = [this] { QString e; options(&e); m_info->setText(e); m_start->setEnabled(canStart()); };
    connect(m_range, &QLineEdit::textChanged, this, upd);
    connect(m_folder, &FilePicker::pathChanged, this, upd);
    connect(m_zip, &FilePicker::pathChanged, this, upd);
    connect(m_asZip, &QRadioButton::toggled, this, upd);
    connect(m_format, &QComboBox::currentIndexChanged, this, [this, upd](int) {
        m_quality->setEnabled(m_format->currentData().toInt() != int(exportimg::Format::Png)); upd(); });
    m_quality->setEnabled(false);
    upd();
}
void ExportImagesDialog::setRange(const QString& r) { m_range->setText(r); }
void ExportImagesDialog::setFormat(exportimg::Format f) { m_format->setCurrentIndex(m_format->findData(int(f))); }
void ExportImagesDialog::setDpi(int d) { m_dpi->setValue(d); }
void ExportImagesDialog::setFolder(const QString& f) { m_folder->setPath(f); }
void ExportImagesDialog::setZip(bool on, const QString& z) { m_asZip->setChecked(on); if (!z.isEmpty()) m_zip->setPath(z); }

exportimg::Options ExportImagesDialog::options(QString* err) const {
    exportimg::Options o;
    o.format = exportimg::Format(m_format->currentData().toInt());
    o.dpi = m_dpi->value();
    o.quality = m_quality->value();
    o.nameTemplate = m_template->text();
    QString e;
    if (!organise::parseRanges(m_range->text(), m_page->doc()->pageCount(), &o.pages, &e) || o.pages.isEmpty()) {
        if (err) *err = e.isEmpty() ? tr("No pages selected.") : e;
    } else if (m_asZip->isChecked()) {
        o.zipPath = m_zip->path();
        if (o.zipPath.isEmpty() && err) *err = tr("Choose the zip archive.");
    } else {
        o.folder = m_folder->path();
        if (o.folder.isEmpty() && err) *err = tr("Choose the output folder.");
    }
    return o;
}
bool ExportImagesDialog::canStart() const {
    QString e;
    options(&e);
    return e.isEmpty() && !m_busy;
}
void ExportImagesDialog::start() {
    QString e;
    exportimg::Options o = options(&e);
    if (!e.isEmpty() || m_busy) return;
    if (o.zipPath.isEmpty()) { QDir().mkpath(o.folder); settings::store().setValue("export/dir", o.folder); }
    else if (!o.zipPath.endsWith(".zip", Qt::CaseInsensitive)) o.zipPath += ".zip";
    m_busy = true;
    m_start->setEnabled(false);
    const QString base = QFileInfo(m_page->path()).completeBaseName().isEmpty() ? tr("page") : QFileInfo(m_page->path()).completeBaseName();
    // The worker renders from a private copy of the current state, so edits during the export cannot interfere.
    QString err;
    QByteArray bytes = m_page->doc()->toBytes({}, &err);
    if (bytes.isEmpty()) { m_busy = false; m_win->error(tr("The document could not be read."), err); return; }
    std::shared_ptr<PdfDoc> copy(PdfDoc::openData(bytes, QString(), &err));
    if (!copy) { m_busy = false; m_win->error(tr("The document could not be read."), err); return; }
    QPointer<ExportImagesDialog> self(this);
    organise::runJob<exportimg::Result>(m_win, tr("Exporting pages…"),
        [copy, base, o](const std::atomic<bool>& c, const organise::ProgressFn& pr) { return exportimg::exportPages(*copy, base, o, &c, pr); },
        [self, w = m_win](exportimg::Result r) {
            if (self) { self->m_busy = false; self->m_start->setEnabled(self->canStart()); }
            if (r.cancelled) w->toast(QObject::tr("Export cancelled after %n image(s)", nullptr, r.written));
            else if (!r.error.isEmpty()) w->error(QObject::tr("The export failed."), r.error);
            else w->toast(QObject::tr("Exported %n image(s)", nullptr, r.written));
            if (self) emit self->finished(r);
        });
}

void showExportImages(MainWindow& w, DocumentPage* source) {
    if (!source) source = w.current();
    if (!source) return;
    auto* d = new ExportImagesDialog(&w, source);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->open();
}

// ---- snapshot ----
void SnapshotTool::paintPage(QPainter& p, DocView&, int page) {
    if (!m_drag || page != m_page) return;
    QRectF r = QRectF(m_a, m_b).normalized();
    p.save();
    p.setBrush(QColor(0, 120, 215, 40));
    QPen pen(QApplication::palette().highlight().color(), 0);
    pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.drawRect(r);
    p.restore();
}
bool SnapshotTool::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || !h.valid()) return false;
    perf::LatencyMeter::instance().begin("snapshot");
    m_page = h.page; m_a = m_b = h.pt; m_drag = true;
    emit updateRequested();
    return true;
}
bool SnapshotTool::mouseMove(DocView& v, const PageHit&, QMouseEvent* e) {
    if (!m_drag) return false;
    perf::LatencyMeter::instance().begin("snapshot");
    PageHit h = v.hitTest(e->pos(), true);
    if (h.page == m_page) m_b = h.pt;
    emit updateRequested();
    return true;
}
bool SnapshotTool::mouseRelease(DocView& v, const PageHit&, QMouseEvent* e) {
    if (!m_drag) return false;
    PageHit h = v.hitTest(e->pos(), true);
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
        QObject::connect(t, &QObject::destroyed, t, [] {});
    }
private:
    MainWindow* m_win = nullptr;
    QAction* m_act = nullptr;
};
FOLIO_FEATURE(SnapshotFeature)

} // namespace folio
