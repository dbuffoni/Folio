#include "ui/selftest.h"
#include "core/pdfdoc.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include <QApplication>
#include <QQuickWindow>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QPixmap>
#include <QSqlDatabase>
#include <QTemporaryDir>
#include <QThread>
#include <QTextStream>

namespace folio::selftest {

static int fail(const QString& why) {
    QTextStream(stderr) << "SELFTEST FAIL: " << why << Qt::endl;
    return 1;
}

int run(const QString& pdfPath) {
    QTextStream out(stdout);
    if (!QFileInfo::exists(pdfPath)) return fail(QStringLiteral("no such file: ") + pdfPath);

    // 1. engine: open, render page 1, save a copy and reopen it
    QString err;
    bool needPw = false;
    std::unique_ptr<PdfDoc> doc(PdfDoc::open(pdfPath, {}, &err, &needPw));
    if (!doc) return fail(needPw ? QStringLiteral("password required") : QStringLiteral("open: ") + err);
    if (doc->pageCount() < 1) return fail(QStringLiteral("document has no pages"));
    RenderOptions ro;
    ro.scale = 1.0;
    const QImage img = doc->render(0, ro);
    if (img.isNull() || img.width() < 10 || img.height() < 10) return fail(QStringLiteral("page 1 did not render"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return fail(QStringLiteral("no temporary directory"));
    const QString copy = tmp.filePath(QStringLiteral("selftest-copy.pdf"));
    if (!doc->save(copy, {}, &err)) return fail(QStringLiteral("save: ") + err);
    std::unique_ptr<PdfDoc> again(PdfDoc::open(copy, {}, &err));
    if (!again || again->pageCount() != doc->pageCount()) return fail(QStringLiteral("saved copy does not reopen"));
    const int pageCount = doc->pageCount();
    doc.reset();
    again.reset();

    // 2. packaged Qt plugins: SVG icons and image formats, SQLite driver
    if (icons::get(QStringLiteral("eye")).pixmap(16, 16).isNull()) return fail(QStringLiteral("SVG icon plugin missing"));
    const auto formats = QImageReader::supportedImageFormats();
    if (!formats.contains("png") || !formats.contains("svg")) return fail(QStringLiteral("image format plugins missing"));
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) return fail(QStringLiteral("QSQLITE driver missing"));

    // 3. the real main window: opens the file, shows page 1 and paints it
    MainWindow w;
    w.show();
    DocumentPage* p = w.openFile(pdfPath, true);
    if (!p) return fail(QStringLiteral("main window could not open the file"));
    for (int i = 0; i < 100 && p->view()->pendingTiles() > 0; ++i) { QApplication::processEvents(); QThread::msleep(20); }
    const QImage shot = w.window()->grabWindow();
    if (shot.isNull() || shot.width() < 200) return fail(QStringLiteral("window did not paint"));
    const QString platform = QGuiApplication::platformName();
    w.closeDocument(p, false);

    out << "SELFTEST OK pages=" << pageCount << " page1=" << img.width() << "x" << img.height() << " platform=" << platform
        << " qt=" << qVersion() << Qt::endl;
    return 0;
}

} // namespace folio::selftest
