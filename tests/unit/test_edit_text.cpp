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
