#include "testpdf.h"
#include <QtTest>
using namespace folio;

class TestPdfDoc : public QObject {
    Q_OBJECT
private slots:
    void opens() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(3)));
        QVERIFY(d);
        QCOMPARE(d->pageCount(), 3);
        QVERIFY(qAbs(d->pageSize(0).width() - 595.276) < 0.01);
    }
    void renders() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1)));
        RenderOptions o; o.scale = 1.0;
        QImage im = d->render(0, o);
        QVERIFY(qAbs(im.width() - 595) <= 1);
        bool dark = false;
        for (int y = 0; y < im.height() && !dark; ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 100) { dark = true; break; }
        QVERIFY2(dark, "page should contain dark text pixels");
    }
    void textAndSearch() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(2)));
        auto hits = d->search(1, "page 2", false);
        QCOMPARE(hits.size(), 1);
        QVERIFY(d->search(1, "page 2", true).isEmpty());
        QVERIFY(d->textInRect(0, QRectF(0, 0, 600, 842)).contains("Page 1 of 2"));
    }
    void undoRedoPages() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(4)));
        QVERIFY(!d->isDirty());
        d->deletePages({1});
        QCOMPARE(d->pageCount(), 3);
        QVERIFY(d->isDirty());
        d->rotatePages({0}, 90);
        QCOMPARE(d->pageRotation(0), 90);
        d->undo(); d->undo();
        QCOMPARE(d->pageCount(), 4);
        QVERIFY(!d->isDirty());
        d->redo();
        QCOMPARE(d->pageCount(), 3);
    }
    void moveAndDuplicate() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(4)));
        d->movePages({0}, 3);   // page 1 goes before original index 3
        QVERIFY(d->textInRect(2, QRectF(0, 0, 600, 842)).contains("Page 1 of"));
        d->duplicatePages({0});
        QCOMPARE(d->pageCount(), 5);
        d->insertBlank(1, {200, 300});
        QCOMPARE(d->pageCount(), 6);
        QCOMPARE(d->pageSize(1).width(), 200.0);
    }
    void saveRoundTrip() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(3)));
        d->deletePages({0});
        QString out = testpdf::writeTemp({}, "out.pdf");
        QString err;
        QVERIFY2(d->save(out, {}, &err), qPrintable(err));
        std::unique_ptr<PdfDoc> r(PdfDoc::open(out, {}, &err));
        QVERIFY(r);
        QCOMPARE(r->pageCount(), 2);
        QByteArray b = d->toBytes();
        QVERIFY(b.startsWith("%PDF"));
    }
};
QTEST_GUILESS_MAIN(TestPdfDoc)
#include "test_pdfdoc.moc"
