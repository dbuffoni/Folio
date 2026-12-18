// Reduce file size (FR-OPT-01,07,09,11) and extract tables (FR-OPT-12).
#include "features/opt_feature.h"
#include "features/opt_ocr_ui.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QApplication>
#include <QClipboard>
#include <QEventLoop>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QThread>

namespace folio::opt {

static QString sizeText(qint64 b) { return QLocale().formattedDataSize(b); }

// ------------------------------------------------------------------ compress controller
CompressController::CompressController(const QByteArray& bytes, bool signedDoc, bool canReplace, QObject* parent)
    : QObject(parent), m_bytes(bytes), m_o(presetOptions(Preset::Balanced)), m_signed(signedDoc), m_canReplace(canReplace), m_estimating(true),
      m_estimate(tr("Estimating…")), m_cancel(std::make_shared<std::atomic<bool>>(false)) {
    setObjectName("compress");
    m_debounce.setSingleShot(true); m_debounce.setInterval(250);
    connect(&m_debounce, &QTimer::timeout, this, &CompressController::startEstimate);
    m_debounce.start(0);
}

CompressController::~CompressController() {
    ++m_serial;                                  // late estimates are ignored
    m_cancel->store(true);
    for (QThread* t : m_threads) { t->disconnect(this); t->wait(); delete t; }
}

QString CompressController::currentSize() const { return sizeText(m_bytes.size()); }

void CompressController::setPreset(int p) {
    if (p < 0 || p > 3 || p == m_preset) return;
    m_preset = p;
    if (p != int(Preset::Custom)) m_o = presetOptions(Preset(p));
    emit changed();
    m_estimating = true; m_estimate = tr("Estimating…"); emit estimateChanged();
    m_debounce.start();
}
void CompressController::custom() {
    m_preset = int(Preset::Custom);
    emit changed();
    m_estimating = true; m_estimate = tr("Estimating…"); emit estimateChanged();
    m_debounce.start();
}
void CompressController::setColour(int v) { v = std::clamp(v, 36, 600); if (v == m_o.colourDpi) return; m_o.colourDpi = v; custom(); }
void CompressController::setGrey(int v) { v = std::clamp(v, 36, 600); if (v == m_o.greyDpi) return; m_o.greyDpi = v; custom(); }
void CompressController::setQuality(int v) { v = std::clamp(v, 10, 95); if (v == m_o.jpegQuality) return; m_o.jpegQuality = v; custom(); }

void CompressController::startEstimate() {
    m_cancel->store(true);                       // stop the previous estimate
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    const int my = ++m_serial;
    m_estimating = true; m_estimate = tr("Estimating…"); emit estimateChanged();
    auto flag = m_cancel;
    auto res = std::make_shared<qint64>(0);
    const QByteArray bytes = m_bytes;
    const CompressOptions o = m_o;
    QThread* th = QThread::create([=] { *res = estimateSize(bytes, {}, o, flag.get()); });
    m_threads << th;
    connect(th, &QThread::finished, this, [this, th, my, res] {
        m_threads.removeOne(th);
        th->deleteLater();
        if (my != m_serial) return;
        m_estimating = false;
        m_estimate = *res > 0 ? tr("about %1 (%2% smaller)").arg(sizeText(*res)).arg(qMax<qint64>(0, 100 - 100 * *res / qMax<qint64>(1, m_bytes.size()))) : tr("no reduction expected");
        emit estimateChanged();
    });
    th->start();
}

// ------------------------------------------------------------------ compress flow
void showCompress(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    QString err;
    const QByteArray bytes = doc->toBytes({}, &err);
    if (bytes.isEmpty()) { w.error(QObject::tr("The document could not be read."), err); return; }
    const bool signedDoc = doc->info().hasSignatures;
    CompressController ctl(bytes, signedDoc, !signedDoc && !doc->path().isEmpty());
    const QFileInfo fi(doc->path());
    QString out;
    bool replace = false;
    for (;;) {
        const QVariantMap res = w.execDialog("app/AppCompressDialog", {}, &ctl);
        if (!res.value("accepted").toBool()) return;
        replace = res.value("mode").toString() == "replace";
        if (replace) {
            if (!w.confirm(QObject::tr("Replace original"), QObject::tr("Overwrite %1 with the compressed version?").arg(fi.fileName()), QObject::tr("Replace"))) continue;
            out = doc->path();
        } else {
            out = w.saveFileName(QObject::tr("Save compressed copy"), fi.dir().filePath(fi.completeBaseName() + QObject::tr("-compressed") + ".pdf"), QObject::tr("PDF documents (*.pdf)"));
            if (out.isEmpty()) continue;                // back to the dialog
        }
        break;
    }
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    auto prog = std::make_shared<std::atomic<int>>(0);
    auto result = std::make_shared<CompressResult>();
    const CompressOptions o = ctl.options();
    ProgressTask* task = w.beginProgress(QObject::tr("Reducing file size…"), QFileInfo(out).fileName(), true);
    task->setValue(0);
    QObject::connect(task, &ProgressTask::cancelRequested, task, [cancel] { cancel->store(true); });
    QThread* th = QThread::create([=] {
        *result = compressPdf(bytes, {}, o, [prog](int d, int t) { prog->store(t ? 100 * d / t : 0); }, cancel.get());
    });
    QEventLoop loop;
    QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
    QTimer tick; QObject::connect(&tick, &QTimer::timeout, task, [&] { task->setValue(prog->load() / 100.0); });
    tick.start(100);
    th->start();
    loop.exec();
    th->wait(); delete th;
    tick.stop();
    w.endProgress(task);
    if (result->cancelled) { w.toast(QObject::tr("Cancelled")); return; }
    if (result->notSmaller) { w.message(QObject::tr("Reduce file size"), QObject::tr("This document cannot be made smaller with these settings."), QMessageBox::Ok, QMessageBox::Ok, "info"); return; }
    if (!result->ok) { w.error(QObject::tr("The file could not be reduced."), result->error); return; }
    QSaveFile f(out);
    if (!f.open(QIODevice::WriteOnly) || f.write(result->data) != result->data.size() || !f.commit()) { w.error(QObject::tr("Could not write %1.").arg(out)); return; }
    w.toast(QObject::tr("%1 → %2 (%3% smaller)").arg(sizeText(result->before), sizeText(result->after)).arg(int(result->savedPercent())));
    if (replace) { const QString path = doc->path(); w.closeDocument(page, false); w.openFile(path, true); }
}

// ------------------------------------------------------------------ tables
TableController::TableController(MainWindow* w, const Rows& rows, bool ruled, QObject* parent)
    : QAbstractTableModel(parent), m_win(w), m_rows(square(rows)), m_ruled(ruled) { setObjectName("tables"); }

QVariant TableController::data(const QModelIndex& i, int role) const {
    if (!i.isValid() || i.row() >= m_rows.size() || i.column() >= m_rows[i.row()].size()) return {};
    return (role == Qt::DisplayRole || role == Qt::EditRole) ? QVariant(m_rows[i.row()][i.column()]) : QVariant();
}
bool TableController::setData(const QModelIndex& i, const QVariant& v, int role) {
    if (!i.isValid() || role != Qt::EditRole) return false;
    setCell(i.row(), i.column(), v.toString());
    return true;
}
void TableController::setCurrent(int row, int col) {
    if (row == m_row && col == m_col) return;
    m_row = row; m_col = col;
    emit currentChanged();
}
void TableController::setCell(int row, int col, const QString& text) {
    if (row < 0 || row >= m_rows.size() || col < 0 || col >= columnCount() || m_rows[row][col] == text) return;
    m_rows = opt::setCell(m_rows, row, col, text);
    emit dataChanged(index(row, col), index(row, col));
}
void TableController::reset(const Rows& r) {
    beginResetModel();
    m_rows = r;
    endResetModel();
    m_row = std::clamp(m_row, 0, std::max(0, rowCount() - 1));
    m_col = std::clamp(m_col, 0, std::max(0, columnCount() - 1));
    emit currentChanged();
}
void TableController::deleteRow() { if (m_row >= 0 && m_row < rowCount()) reset(opt::deleteRow(m_rows, m_row)); }
void TableController::deleteColumn() { if (m_col >= 0 && m_col < columnCount()) reset(opt::deleteColumn(m_rows, m_col)); }
void TableController::mergeColumns() { if (m_col >= 0 && m_col < columnCount()) reset(opt::mergeColumns(m_rows, m_col)); }
void TableController::splitColumn() { if (m_col >= 0 && m_col < columnCount()) reset(opt::splitColumn(m_rows, m_col)); }
void TableController::copyTsv() { QApplication::clipboard()->setText(toTsv(m_rows)); if (m_win) m_win->toast(tr("Table copied")); }
void TableController::copyCsv() { QApplication::clipboard()->setText(toCsv(m_rows)); if (m_win) m_win->toast(tr("Table copied")); }
void TableController::saveCsv() {
    if (!m_win) return;
    const QString f = m_win->saveFileName(tr("Save table"), QStringLiteral("table.csv"), tr("CSV files (*.csv)"));
    if (f.isEmpty()) return;
    QSaveFile o(f);
    if (!o.open(QIODevice::WriteOnly) || o.write(toCsv(m_rows, ',', true).toUtf8()) < 0 || !o.commit()) { m_win->error(tr("Could not write %1.").arg(f)); return; }
    m_win->toast(tr("Saved %1").arg(QFileInfo(f).fileName()));
}

void showTables(MainWindow& w, int pageIndex, const QRectF& area) {
    DocumentPage* page = w.current();
    if (!page) return;
    bool skipped = false;
    std::optional<TableResult> t;
    try { t = extractTable(*page->doc(), pageIndex, area, &skipped); }
    catch (const std::exception& e) { w.error(QObject::tr("The table could not be extracted."), QString::fromUtf8(e.what())); return; }
    if (!t || t->rows.isEmpty()) { w.toast(skipped ? QObject::tr("Rotated text was skipped; no table found.") : QObject::tr("No table found in that area.")); return; }
    TableController ctl(&w, t->rows, t->ruled);
    w.execDialog("app/AppTablesDialog", {{"note", t->ruled ? QObject::tr("Detected from ruling lines.") : QObject::tr("Detected from text alignment.")}}, &ctl);
}

class OptFeature : public Feature {
public:
    const char* id() const override { return "opt"; }
    void install(MainWindow& w) override {
        ActionList* t = w.menu("tools");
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
