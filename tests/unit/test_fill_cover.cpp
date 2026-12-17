#include "core/fill_cover.h"
#include "core/sign_place.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fill;

class TestFillCover : public QObject {
    Q_OBJECT
    static QRectF ink(const QImage& im) {
        int x0 = im.width(), y0 = im.height(), x1 = -1, y1 = -1;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x)
            if (qGray(im.pixel(x, y)) < 160) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
        return x1 < 0 ? QRectF() : QRectF(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    }
private slots:
    void boxSnapsToAreaOrLine_FR_FRM_06() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::flatFormPdf()));
        auto areas = detectPage(*d, 0);
        auto lines = d->textLines(0);
        // click inside the "Address" box
        QPointF inBox(250, 200);
        auto b = boxAt(inBox, areas, lines);
        QVERIFY(b.areaIndex >= 0);
        QVERIFY(qAbs(b.rect.width() - 250) < 1);
        // click on a text line outside any area: box takes the line height
        auto c = boxAt(QPointF(300, 300), {}, lines);
        QVERIFY(c.rect.height() >= 10);
        QCOMPARE(c.rect.left(), 300.0);
        // empty place: default box centred vertically on the click
        auto e = boxAt(QPointF(300, 700), {}, lines);
        QVERIFY(qAbs(e.rect.center().y() - 700) < 1);
        QVERIFY(fitFontSize("A very long value that will not fit", 100, 11) < 11);
        QVERIFY(fitFontSize("Ada", 100, 11) == 11);
    }
    void typedTextRendersAndPersists_FR_FRM_06() {
        for (int rot : {0, 90}) {
            testpdf::PageSpec ps; ps.rotate = rot; ps.lines << "Form";
            std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::build({ps})));
            QSizeF sz = d->pageSize(0);
            QRectF r(sz.width() * 0.3, sz.height() * 0.4, 160, 18);
            qint64 id = addCoverText(*d, 0, r, "Ada Lovelace", {});
            QVERIFY(id > 0);
            QCOMPARE(d->historyPosition(), 1);
            auto items = coverTexts(*d, 0);
            QCOMPARE(items.size(), 1);
            QCOMPARE(items[0].text, QString("Ada Lovelace"));
            RenderOptions ro; ro.scale = 3;
            QImage im = d->render(0, ro);
            QRectF in = ink(im.copy(QRect(int(r.x() * 3) - 30, int(r.y() * 3) - 30, int(r.width() * 3) + 60, int(r.height() * 3) + 60)));
            QVERIFY2(!in.isNull(), qPrintable(QString("rot %1").arg(rot)));
            QVERIFY2(in.width() > in.height() * 3, "text runs horizontally on screen");
            QString out = QDir::tempPath() + QString("/fill-cover-%1.pdf").arg(rot);
            QString err; QVERIFY(d->save(out, {}, &err));
            QProcess t; t.start("pdftotext", {out, "-"}); t.waitForFinished();
            QVERIFY2(t.readAllStandardOutput().contains("Ada Lovelace"), "text is extractable");
            QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
            QCOMPARE(q.exitCode(), 0);
            updateCoverText(*d, 0, id, "Changed", r, {});
            QCOMPARE(coverTexts(*d, 0)[0].text, QString("Changed"));
            deleteAnnotation(*d, 0, id);
            QVERIFY(coverTexts(*d, 0).isEmpty());
            d->undo(); d->undo();
            QCOMPARE(coverTexts(*d, 0).size(), 1);
            QCOMPARE(coverTexts(*d, 0)[0].text, QString("Ada Lovelace"));
        }
    }
    void multilineGrows_FR_FRM_06() {
        QRectF r(50, 50, 100, 14);
        QVERIFY(growToText(r, "short", 11).height() == 14);
        QVERIFY(growToText(r, "a very very long line of text that wraps several times in a box", 11).height() > 30);
    }
};
QTEST_GUILESS_MAIN(TestFillCover)
#include "test_fill_cover.moc"
