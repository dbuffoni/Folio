#include "core/edit_text.h"
#include "edit_fixtures.h"
#include <QtTest>
using namespace folio;
using namespace folio::edit;

class TestEditText : public QObject {
    Q_OBJECT
    std::unique_ptr<PdfDoc> make(int rotate = 0) {
        testpdf::PageSpec p; p.lines << "Hello World" << "Second line here" << "Third line"; p.rotate = rotate;
        testpdf::PageSpec q; q.lines << "Page two";
        return std::unique_ptr<PdfDoc>(testpdf::open(testpdf::build({p, q})));
    }
private slots:
    void runsHaveFontAndSize() { // FR-EDT-01
        auto d = make();
        auto runs = textRuns(*d, 0);
        QCOMPARE(runs.size(), 3);
        QCOMPARE(runs[0].text, QString("Hello World"));
        QVERIFY2(runs[0].fontName.contains("Helvetica") || runs[0].fontName.contains("Nimbus") || !runs[0].fontName.isEmpty(), qPrintable(runs[0].fontName));
        QVERIFY(qAbs(runs[0].size - 12) < 0.1);
        QVERIFY(runs[0].horizontal);
    }
    void reuseOriginalFont() { // FR-EDT-02a
        auto d = make();
        auto runs = textRuns(*d, 0);
        RunPlan pl = commitRun(*d, runs[0], "Hello Qt", {});
        QVERIFY(pl.reused);
        QString f = editfx::tmpPath("a.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString t = editfx::text(f);
        QVERIFY2(t.contains("Hello Qt"), qPrintable(t));
        QVERIFY2(!t.contains("Hello World"), qPrintable(t));
        QVERIFY(t.contains("Second line here"));
        QVERIFY(t.contains("Third line"));
        // undo restores
        d->undo();
        QCOMPARE(textRuns(*d, 0)[0].text, QString("Hello World"));
    }
    void substituteFont() { // FR-EDT-02b
        auto d = make();
        auto runs = textRuns(*d, 0);
        RunPlan pl = commitRun(*d, runs[1], QString::fromUtf8("Привет мир"), {});
        QVERIFY(!pl.reused);
        QVERIFY(pl.fontName.contains("Liberation"));
        QString f = editfx::tmpPath("b.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString t = editfx::text(f);
        QVERIFY2(t.contains(QString::fromUtf8("Привет мир")), qPrintable(t));
        QVERIFY(!t.contains("Second line here"));
    }
    void rotatedPage() { // page space on rotated pages
        for (int rot : {90, 180, 270}) {
            auto d = make(rot);
            auto runs = textRuns(*d, 0);
            QVERIFY(!runs.isEmpty());
            QVERIFY(runs[0].horizontal);
            commitRun(*d, runs[0], "Rotated ok", {});
            auto after = textRuns(*d, 0);
            bool found = false;
            for (auto& r : after) if (r.text == "Rotated ok") { found = true; QVERIFY(QLineF(r.origin, runs[0].origin).length() < 1.5); }
            QVERIFY2(found, qPrintable(QString::number(rot)));
            for (auto& r : after) QVERIFY(r.text != "Hello World");
        }
    }
    void overflowDetected() { // FR-EDT-04
        auto d = make();
        auto runs = textRuns(*d, 0);
        RunPlan pl = planRun(*d, runs[0], QString("x").repeated(200), {});
        QVERIFY(pl.overflow);
        QVERIFY(!planRun(*d, runs[0], "short", {}).overflow);
    }
    void addTextAndFreeText() { // FR-EDT-06
        auto d = make();
        addTextContent(*d, 1, QPointF(100, 200), "Added content", FontSpec{}, 14, Qt::blue);
        addFreeText(*d, 1, QRectF(100, 300, 200, 40), "Added annot", 12, Qt::red);
        QString f = editfx::tmpPath("c.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString t = editfx::text(f, 1);
        QVERIFY2(t.contains("Added content"), qPrintable(t));
        QVERIFY2(t.contains("Added annot"), qPrintable(t));
        QCOMPARE(d->historyPosition(), 2);
    }
    void whiteoutRemovesUnder() { // FR-EDT-05
        auto d = make();
        auto runs = textRuns(*d, 0);
        QColor c = samplePageColor(*d, 0, runs[2].box);
        QVERIFY(c.lightness() > 240);
        whiteout(*d, 0, runs[2].box, c, true);
        QString f = editfx::tmpPath("d.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString t = editfx::text(f);
        QVERIFY2(!t.contains("Third line"), qPrintable(t));
        QVERIFY(t.contains("Second line here"));
    }
    // Word-style page: every line is wrapped in `q <page> re W* n BT .. ET Q`, with an underline rectangle in between.
    static QByteArray wordStylePdf() {
        QByteArray cs = "q\n/Artifact BMC\n";
        for (int i = 0; i < 4; ++i) {
            QByteArray y = QByteArray::number(760 - i * 30);
            cs += "q\n0.000008879 0 595.88 841.88 re\nW* n\nBT\n/F1 12 Tf\n1 0 0 1 72 " + y + " Tm\n0 g\n(Line number " + QByteArray::number(i) + ") Tj\nET\nQ\n";
            cs += "q\n72 " + QByteArray::number(760 - i * 30 - 3) + " 200 0.8 re\n0 g\nf*\nQ\n";
        }
        cs += "EMC\nQ\n";
        QByteArray o;
        QList<int> off;
        auto obj = [&](const QByteArray& body) { off << o.size(); o += QByteArray::number(off.size()) + " 0 obj\n" + body + "\nendobj\n"; };
        o = "%PDF-1.7\n";
        obj("<< /Type /Catalog /Pages 2 0 R >>");
        obj("<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
        obj("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595.88 841.88] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>");
        obj("<< /Length " + QByteArray::number(cs.size()) + " >>\nstream\n" + cs + "endstream");
        obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
        int xr = o.size();
        o += "xref\n0 6\n0000000000 65535 f \n";
        for (int f : off) o += QString::asprintf("%010d 00000 n \n", f).toLatin1();
        o += "trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xr) + "\n%%EOF\n";
        return o;
    }
    static int darkPixels(PdfDoc& d) {
        RenderOptions ro; ro.scale = 1.0;
        QImage im = d.render(0, ro).convertToFormat(QImage::Format_RGB32);
        int n = 0;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 60) ++n;
        return n;
    }
    void wordClipsNoBlackRects() { // FR-EDT-02, card 323: a sanitize culler hoisted the clip `re`, pending paths were filled black
        std::unique_ptr<PdfDoc> d(testpdf::open(wordStylePdf()));
        QVERIFY(d);
        const int before = darkPixels(*d);
        auto runs = textRuns(*d, 0);
        QCOMPARE(runs.size(), 4);
        commitRun(*d, runs[1], "Line number 1 edited", {});
        QVERIFY2(darkPixels(*d) < before * 2, qPrintable(QString("dark %1 -> %2").arg(before).arg(darkPixels(*d))));
        QString f = editfx::tmpPath("word.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString png = editfx::tmpPath("word");
        editfx::run("pdftoppm", {"-r", "36", "-gray", "-png", f, png});   // independent oracle
        QImage im(png + "-1.png");
        QVERIFY(!im.isNull());
        int dark = 0;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 60) ++dark;
        QVERIFY2(dark < im.width() * im.height() / 20, qPrintable(QString("poppler dark %1 of %2").arg(dark).arg(im.width() * im.height())));
        QVERIFY(editfx::text(f).contains("Line number 1 edited"));
    }
    void wordCoverRemoveUnderNoBlackRects() { // FR-EDT-05, card 323: cover with remove-under on a Word-style page
        std::unique_ptr<PdfDoc> d(testpdf::open(wordStylePdf()));
        QVERIFY(d);
        const int before = darkPixels(*d);
        auto runs = textRuns(*d, 0);
        QCOMPARE(runs.size(), 4);
        whiteout(*d, 0, runs[1].box, Qt::white, true);
        QVERIFY2(darkPixels(*d) < before, qPrintable(QString("dark %1 -> %2").arg(before).arg(darkPixels(*d))));
        QString f = editfx::tmpPath("wordcover.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString png = editfx::tmpPath("wordcover");
        editfx::run("pdftoppm", {"-r", "36", "-gray", "-png", f, png});   // independent oracle
        QImage im(png + "-1.png");
        QVERIFY(!im.isNull());
        int dark = 0;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 60) ++dark;
        QVERIFY2(dark < im.width() * im.height() / 20, qPrintable(QString("poppler dark %1 of %2").arg(dark).arg(im.width() * im.height())));
        const QString t = editfx::text(f);
        QVERIFY(!t.contains("Line number 1"));
        QVERIFY(t.contains("Line number 2"));
    }
    void whiteoutRemovesCoveredImageOnly() { // FR-EDT-05: images are dropped through image_filter, not a culler
        auto d = make();
        d->edit("img", [&] {
            placeImage(*d, 0, editfx::png(40, 20, Qt::red), QRectF(100, 400, 120, 60));
            placeImage(*d, 0, editfx::png(40, 20, Qt::blue), QRectF(300, 400, 120, 60));
        }, {0});
        QCOMPARE(pageImages(*d, 0).size(), 2);
        whiteout(*d, 0, QRectF(90, 390, 150, 80), Qt::white, true);
        auto imgs = pageImages(*d, 0);
        QCOMPARE(imgs.size(), 1);
        QVERIFY(qAbs(imgs[0].box.x() - 300) < 0.5);
    }
    void watermarkAndHeaderFooter() { // FR-EDT-10
        auto d = make();
        WatermarkOpts w; w.text = "CONFIDENTIAL"; w.rotation = 0; addWatermark(*d, w);
        HeaderFooterOpts h; h.footerCenter = "Page {page} of {pages}"; h.headerLeft = "{name} {date}"; h.fileName = "doc.pdf"; h.date = QDate(2026, 1, 2);
        addHeaderFooter(*d, h);
        QString f = editfx::tmpPath("e.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString t = editfx::text(f, 1);
        QVERIFY2(t.contains("CONFIDENTIAL"), qPrintable(t));
        QVERIFY2(t.contains("Page 2 of 2"), qPrintable(t));
        QVERIFY2(t.contains("doc.pdf 2026-01-02"), qPrintable(t));
        QCOMPARE(expandTokens("{page}/{pages}", 2, 9, "n", QDate()), QString("3/9"));
    }
    void findReplace() { // FR-EDT-09
        auto d = make();
        auto hits = findReplacePreview(*d, "line", "row", false, false);
        QCOMPARE(hits.size(), 2);
        QVERIFY(!hits[0].needsFontChange);
        int n = applyReplace(*d, "line", "row", false, false, hits);
        QCOMPARE(n, 2);
        QString f = editfx::tmpPath("f.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QString t = editfx::text(f);
        QVERIFY2(t.contains("Second row here") && t.contains("Third row"), qPrintable(t));
        QCOMPARE(d->historyPosition(), 1);
    }
};
QTEST_GUILESS_MAIN(TestEditText)
#include "test_edit_text.moc"
