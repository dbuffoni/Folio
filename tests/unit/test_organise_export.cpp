#include "core/organise_export.h"
#include "organise_fixtures.h"
#include <QProcess>
#include <QImageReader>
#include <QtTest>
using namespace folio;
using namespace folio::exportimg;

class TestExport : public QObject {
    Q_OBJECT
private slots:
    void names_FR_OPT_02() {
        Options o; o.format = Format::Jpeg;
        QCOMPARE(fileName(o, "doc", 2, 12), QString("doc_03.jpg"));
        o.nameTemplate = "p{n}"; o.format = Format::WebP;
        QCOMPARE(fileName(o, "doc", 0, 5), QString("p1.webp"));
    }
    void folderPng_FR_OPT_02() {
        std::unique_ptr<PdfDoc> d(testpdf::open(orgfix::doc("X", 4)));
        Options o; o.dpi = 144; o.pages = {0, 2}; o.folder = orgfix::tempDir() + "/img1";
        int steps = 0;
        Result r = exportPages(*d, "doc", o, nullptr, [&](int, int) { ++steps; });
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.written, 2); QCOMPARE(steps, 2);
        QImage im(o.folder + "/doc_1.png");
        QVERIFY(!im.isNull());
        QVERIFY(qAbs(im.width() - 595.276 * 2) <= 2);         // 144 dpi = 2 px per point
        QVERIFY(QFile::exists(o.folder + "/doc_3.png"));
        // oracle: pdftoppm at the same resolution gives the same size
        QString pdf = orgfix::writePdf("exp.pdf", orgfix::doc("X", 4));
        QProcess p; p.start("pdftoppm", {"-png", "-r", "144", "-f", "1", "-l", "1", pdf, orgfix::tempDir() + "/oracle"}); p.waitForFinished();
        QImage ref(orgfix::tempDir() + "/oracle-1.png");
        QVERIFY(!ref.isNull());
        QVERIFY(qAbs(ref.width() - im.width()) <= 2 && qAbs(ref.height() - im.height()) <= 2);
    }
    void formats_FR_OPT_02() {
        std::unique_ptr<PdfDoc> d(testpdf::open(orgfix::doc("X", 1)));
        for (Format f : {Format::Png, Format::Jpeg, Format::WebP}) {
            Options o; o.format = f; o.dpi = 72; o.pages = {0}; o.folder = orgfix::tempDir() + "/img2";
            Result r = exportPages(*d, "f", o);
            QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
            QImage im(o.folder + "/" + r.files[0]);
            QVERIFY2(!im.isNull(), qPrintable(r.files[0]));
            QVERIFY(qAbs(im.width() - 595) <= 1);
        }
        // 600 dpi works too
        Options o; o.dpi = 600; o.pages = {0}; o.folder = orgfix::tempDir() + "/img3";
        QVERIFY(exportPages(*d, "big", o).error.isEmpty());
        QImageReader rd(o.folder + "/big_1.png"); QCOMPARE(rd.size().width(), 4961);
    }
    void zip_FR_OPT_02() {
        std::unique_ptr<PdfDoc> d(testpdf::open(orgfix::doc("X", 3)));
        Options o; o.dpi = 72; o.pages = {0, 1, 2}; o.zipPath = orgfix::tempDir() + "/pages.zip";
        Result r = exportPages(*d, "z", o);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.written, 3);
        QProcess u; u.start("unzip", {"-t", o.zipPath}); u.waitForFinished();
        QString out = u.readAllStandardOutput();
        QVERIFY2(u.exitCode() == 0 && out.contains("No errors"), qPrintable(out));
        QProcess l; l.start("unzip", {"-l", o.zipPath}); l.waitForFinished();
        QString lst = l.readAllStandardOutput();
        QVERIFY(lst.contains("z_1.png") && lst.contains("z_3.png"));
        // extract one and compare dimensions
        QProcess x; x.start("unzip", {"-p", o.zipPath, "z_2.png"}); x.waitForFinished();
        QImage im; im.loadFromData(x.readAllStandardOutput());
        QVERIFY(!im.isNull() && qAbs(im.width() - 595) <= 1);
    }
    void cancel_FR_OPT_02() {
        std::unique_ptr<PdfDoc> d(testpdf::open(orgfix::doc("X", 10)));
        Options o; o.dpi = 72; o.pages = {0, 1, 2, 3, 4, 5}; o.folder = orgfix::tempDir() + "/img4";
        std::atomic<bool> cancel{false};
        Result r = exportPages(*d, "c", o, &cancel, [&](int n, int) { if (n == 2) cancel = true; });
        QVERIFY(r.cancelled);
        QCOMPARE(r.written, 2);
    }
    void area_FR_OPT_04() {
        std::unique_ptr<PdfDoc> d(testpdf::open(orgfix::doc("X", 1)));
        QImage im = renderArea(*d, 0, QRectF(50, 50, 200, 100), 144);
        QVERIFY(qAbs(im.width() - 400) <= 2 && qAbs(im.height() - 200) <= 2);
        // the text line "X page 1 of 1" lies at y = 72..90: the area must contain dark pixels
        bool dark = false;
        for (int y = 0; y < im.height() && !dark; ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 100) { dark = true; break; }
        QVERIFY(dark);
        // rotated page: area in page space still shows the text
        d->rotatePages({0}, 90);
        QImage r = renderArea(*d, 0, QRectF(0, 0, 842, 200), 72);
        QVERIFY(qAbs(r.width() - 842) <= 1);
    }
};
QTEST_GUILESS_MAIN(TestExport)
#include "test_organise_export.moc"
