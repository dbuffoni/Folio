// Reduce file size (FR-OPT-01,07,09,11) and extract tables (FR-OPT-12).
#include "core/opt_compress.h"
#include "core/opt_tables.h"
#include "features/edit_ui.h"
#include "ui/feature.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QTableWidget>
#include <QThread>
#include <QVBoxLayout>
#include <atomic>
#include <memory>

namespace folio::opt {

static QString sizeText(qint64 b) { return QLocale().formattedDataSize(b); }

void showCompress(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    QString err;
    const QByteArray bytes = doc->toBytes({}, &err);
    if (bytes.isEmpty()) { w.error(QObject::tr("The document could not be read."), err); return; }
    const bool signedDoc = doc->info().hasSignatures;
    QDialog dlg(&w);
    dlg.setObjectName("opt-compress");
    dlg.setWindowTitle(QObject::tr("Reduce file size"));
    auto* form = new QFormLayout(&dlg);
    auto* preset = new QComboBox; preset->setAccessibleName(QObject::tr("Preset"));
    preset->addItem(QObject::tr("Light (200 dpi)"), int(Preset::Light));
    preset->addItem(QObject::tr("Balanced (150 dpi)"), int(Preset::Balanced));
    preset->addItem(QObject::tr("Strong (96 dpi)"), int(Preset::Strong));
    preset->addItem(QObject::tr("Custom"), int(Preset::Custom));
    preset->setCurrentIndex(1);
    auto* colour = new QSpinBox; colour->setRange(36, 600); colour->setSuffix(QObject::tr(" dpi")); colour->setAccessibleName(QObject::tr("Colour image resolution"));
    auto* grey = new QSpinBox; grey->setRange(36, 600); grey->setSuffix(QObject::tr(" dpi")); grey->setAccessibleName(QObject::tr("Greyscale image resolution"));
    auto* quality = new QSpinBox; quality->setRange(10, 95); quality->setSuffix(" %"); quality->setAccessibleName(QObject::tr("JPEG quality"));
    auto setFrom = [=](CompressOptions o) { colour->setValue(o.colourDpi); grey->setValue(o.greyDpi); quality->setValue(o.jpegQuality); };
    setFrom(presetOptions(Preset::Balanced));
    form->addRow(QObject::tr("&Preset"), preset);
    form->addRow(QObject::tr("Colour images"), colour);
    form->addRow(QObject::tr("Greyscale images"), grey);
    form->addRow(QObject::tr("JPEG quality"), quality);
    form->addRow(QObject::tr("Current size"), new QLabel(sizeText(bytes.size())));
    auto* est = new QLabel(QObject::tr("Estimating…")); est->setObjectName("opt-estimate");
    form->addRow(QObject::tr("Estimated size"), est);
    form->addRow(new QLabel(QObject::tr("Text and vector graphics are never rasterised; only images are resampled.")));
    if (signedDoc) form->addRow(new QLabel(QObject::tr("This document is signed: it cannot be overwritten, only saved as a copy (the signature will not stay valid).")));
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* copyBtn = bb->addButton(QObject::tr("Save compressed &copy…"), QDialogButtonBox::AcceptRole);
    auto* replBtn = bb->addButton(QObject::tr("&Replace original"), QDialogButtonBox::ActionRole);
    replBtn->setEnabled(!signedDoc && !doc->path().isEmpty());
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto current = [=] {
        CompressOptions o; o.colourDpi = colour->value(); o.greyDpi = grey->value(); o.jpegQuality = quality->value(); return o;
    };
    auto cancelEst = std::make_shared<std::atomic<bool>>(false);
    auto serial = std::make_shared<int>(0);
    auto estimate = [=, &dlg] {
        cancelEst->store(true);
        auto flag = std::make_shared<std::atomic<bool>>(false);
        *cancelEst = false;
        const int my = ++*serial;
        est->setText(QObject::tr("Estimating…"));
        CompressOptions o = current();
        auto res = std::make_shared<qint64>(0);
        QThread* th = QThread::create([=] { *res = estimateSize(bytes, {}, o, flag.get()); });
        QObject::connect(th, &QThread::finished, &dlg, [=] {
            th->deleteLater();
            if (my != *serial) return;
            est->setText(*res > 0 ? QObject::tr("about %1 (%2% smaller)").arg(sizeText(*res)).arg(qMax<qint64>(0, 100 - 100 * *res / bytes.size())) : QObject::tr("no reduction expected"));
        });
        th->start();
    };
    QObject::connect(preset, &QComboBox::currentIndexChanged, &dlg, [=](int i) {
        auto p = Preset(preset->itemData(i).toInt());
        if (p != Preset::Custom) { QSignalBlocker b1(colour), b2(grey), b3(quality); setFrom(presetOptions(p)); }
        estimate();
    });
    auto custom = [=] { QSignalBlocker b(preset); preset->setCurrentIndex(3); estimate(); };
    QObject::connect(colour, &QSpinBox::editingFinished, &dlg, custom);
    QObject::connect(grey, &QSpinBox::editingFinished, &dlg, custom);
    QObject::connect(quality, &QSpinBox::editingFinished, &dlg, custom);

    auto run = [&](bool replace) {
        QString out;
        if (replace) {
            if (QMessageBox::question(&dlg, QObject::tr("Replace original"), QObject::tr("Overwrite %1 with the compressed version?").arg(QFileInfo(doc->path()).fileName())) != QMessageBox::Yes) return;
            out = doc->path();
        } else {
            out = QFileDialog::getSaveFileName(&dlg, QObject::tr("Save compressed copy"), QFileInfo(doc->path()).dir().filePath(QFileInfo(doc->path()).completeBaseName() + QObject::tr("-compressed") + ".pdf"), QObject::tr("PDF documents (*.pdf)"));
            if (out.isEmpty()) return;
        }
        auto cancel = std::make_shared<std::atomic<bool>>(false);
        auto prog = std::make_shared<std::atomic<int>>(0);
        auto result = std::make_shared<CompressResult>();
        CompressOptions o = current();
        QProgressDialog pd(QObject::tr("Reducing file size…"), QObject::tr("Cancel"), 0, 100, &dlg);
        pd.setWindowModality(Qt::WindowModal); pd.setMinimumDuration(0); pd.setValue(0);
        QObject::connect(&pd, &QProgressDialog::canceled, &dlg, [cancel] { cancel->store(true); });
        QThread* th = QThread::create([=] {
            *result = compressPdf(bytes, {}, o, [prog](int d, int t) { prog->store(t ? 100 * d / t : 0); }, cancel.get());
        });
        QEventLoop loop;
        QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
        QTimer tick; QObject::connect(&tick, &QTimer::timeout, &pd, [&] { pd.setValue(prog->load()); });
        tick.start(100);
        th->start();
        loop.exec();
        th->deleteLater();
        tick.stop(); pd.close();
        if (result->cancelled) { w.toast(QObject::tr("Cancelled")); return; }
        if (result->notSmaller) { QMessageBox::information(&dlg, QObject::tr("Reduce file size"), QObject::tr("This document cannot be made smaller with these settings.")); return; }
        if (!result->ok) { w.error(QObject::tr("The file could not be reduced."), result->error); return; }
        QSaveFile f(out);
        if (!f.open(QIODevice::WriteOnly) || f.write(result->data) != result->data.size() || !f.commit()) { w.error(QObject::tr("Could not write %1.").arg(out)); return; }
        w.toast(QObject::tr("%1 → %2 (%3% smaller)").arg(sizeText(result->before), sizeText(result->after)).arg(int(result->savedPercent())));
        dlg.accept();
        if (replace) { QString path = doc->path(); w.closeDocument(page, false); w.openFile(path, true); }
    };
    QObject::connect(copyBtn, &QPushButton::clicked, &dlg, [=, &run] { run(false); });
    QObject::connect(replBtn, &QPushButton::clicked, &dlg, [=, &run] { run(true); });
    estimate();
    dlg.exec();
    *serial += 1000;   // ignore late estimates
}

// ------------------------------------------------------------------ tables
void showTables(MainWindow& w, int pageIndex, const QRectF& area) {
    DocumentPage* page = w.current();
    if (!page) return;
    bool skipped = false;
    std::optional<TableResult> t;
    try { t = extractTable(*page->doc(), pageIndex, area, &skipped); }
    catch (const std::exception& e) { w.error(QObject::tr("The table could not be extracted."), QString::fromUtf8(e.what())); return; }
    if (!t || t->rows.isEmpty()) { w.toast(skipped ? QObject::tr("Rotated text was skipped; no table found.") : QObject::tr("No table found in that area.")); return; }
    auto rows = std::make_shared<Rows>(square(t->rows));
    QDialog dlg(&w);
    dlg.setObjectName("opt-tables");
    dlg.setWindowTitle(QObject::tr("Extracted table"));
    dlg.resize(700, 460);
    auto* lay = new QVBoxLayout(&dlg);
    auto* grid = new QTableWidget;
    grid->setObjectName("opt-table-grid");
    grid->setAccessibleName(QObject::tr("Table cells"));
    auto fill = [grid, rows] {
        QSignalBlocker b(grid);
        grid->setRowCount(rows->size()); grid->setColumnCount(rows->isEmpty() ? 0 : (*rows)[0].size());
        for (int r = 0; r < rows->size(); ++r) for (int c = 0; c < (*rows)[r].size(); ++c) grid->setItem(r, c, new QTableWidgetItem((*rows)[r][c]));
    };
    fill();
    QObject::connect(grid, &QTableWidget::cellChanged, &dlg, [grid, rows](int r, int c) { *rows = setCell(*rows, r, c, grid->item(r, c)->text()); });
    lay->addWidget(new QLabel(t->ruled ? QObject::tr("Detected from ruling lines.") : QObject::tr("Detected from text alignment.")));
    lay->addWidget(grid, 1);
    auto* row = new QHBoxLayout;
    auto btn = [&](const QString& text, std::function<void()> fn) { auto* b = new QPushButton(text); b->setAccessibleName(text); QObject::connect(b, &QPushButton::clicked, &dlg, [fn] { fn(); }); row->addWidget(b); return b; };
    btn(QObject::tr("Delete row"), [=] { int r = grid->currentRow(); if (r >= 0) { *rows = deleteRow(*rows, r); fill(); } });
    btn(QObject::tr("Delete column"), [=] { int c = grid->currentColumn(); if (c >= 0) { *rows = deleteColumn(*rows, c); fill(); } });
    btn(QObject::tr("Merge with next column"), [=] { int c = grid->currentColumn(); if (c >= 0) { *rows = mergeColumns(*rows, c); fill(); } });
    btn(QObject::tr("Split column"), [=] { int c = grid->currentColumn(); if (c >= 0) { *rows = splitColumn(*rows, c); fill(); } });
    row->addStretch();
    lay->addLayout(row);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* tsv = bb->addButton(QObject::tr("Copy &TSV"), QDialogButtonBox::ActionRole);
    auto* csv = bb->addButton(QObject::tr("Copy &CSV"), QDialogButtonBox::ActionRole);
    auto* save = bb->addButton(QObject::tr("&Save CSV…"), QDialogButtonBox::ActionRole);
    lay->addWidget(bb);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(tsv, &QPushButton::clicked, &dlg, [rows, &w] { QApplication::clipboard()->setText(toTsv(*rows)); w.toast(QObject::tr("Table copied")); });
    QObject::connect(csv, &QPushButton::clicked, &dlg, [rows, &w] { QApplication::clipboard()->setText(toCsv(*rows)); w.toast(QObject::tr("Table copied")); });
    QObject::connect(save, &QPushButton::clicked, &dlg, [rows, &w, &dlg] {
        QString f = QFileDialog::getSaveFileName(&dlg, QObject::tr("Save table"), QStringLiteral("table.csv"), QObject::tr("CSV files (*.csv)"));
        if (f.isEmpty()) return;
        QSaveFile o(f);
        if (!o.open(QIODevice::WriteOnly) || o.write(toCsv(*rows, ',', true).toUtf8()) < 0 || !o.commit()) { w.error(QObject::tr("Could not write %1.").arg(f)); return; }
        w.toast(QObject::tr("Saved %1").arg(QFileInfo(f).fileName()));
    });
    dlg.exec();
}

class OptFeature : public Feature {
public:
    const char* id() const override { return "opt"; }
    void install(MainWindow& w) override {
        QMenu* t = w.menu("tools");
        QAction* c = w.addCommand("opt.compress", QObject::tr("&Reduce file size…"), "shrink", QKeySequence(), t);
        QObject::connect(c, &QAction::triggered, &w, [&w] { showCompress(w); });
        QAction* tb = w.addCommand("opt.tables", QObject::tr("Extract &table from current page…"), "table-2", QKeySequence(), t);
        QObject::connect(tb, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) showTables(w, p->view()->currentPage(), QRectF()); });
        QAction* o = w.addCommand("ocr.run", QObject::tr("Recognise text (&OCR)…"), "scan-text", QKeySequence(), t);
        QObject::connect(o, &QAction::triggered, &w, [&w] { showOcr(w); });
    }
};
FOLIO_FEATURE(OptFeature)

} // namespace folio::opt
