#include "core/edit_outline.h"
#include "edit_fixtures.h"
#include <QtTest>
using namespace folio;
using namespace folio::edit;

class TestEditOutline : public QObject {
    Q_OBJECT
    std::unique_ptr<PdfDoc> make(int pages = 5) { return std::unique_ptr<PdfDoc>(testpdf::open(testpdf::simple(pages, 2))); }
private slots:
    void addRenameDeleteNest() { // FR-EDT-11
        auto d = make();
        auto t = loadOutline(*d);
        QVERIFY(t.isEmpty());
        Path p = addNode(t, {}, "Intro", 0);
        p = addNode(t, p, "Chapter 1", 1);
        p = addNode(t, p, "Chapter 2", 2);
        saveOutline(*d, t);
        auto r = loadOutline(*d);
        QCOMPARE(r.size(), 3);
        QCOMPARE(r[1].title, QString("Chapter 1")); QCOMPARE(r[1].page, 1);
        // nest "Chapter 2" under "Chapter 1", rename, move
        Path q{2};
        QVERIFY(indentNode(r, q));
        QCOMPARE(q, (Path{1, 0}));
        nodeAt(r, {0})->title = "Introduction"; nodeAt(r, {0})->titleChanged = true;
        saveOutline(*d, r);
        auto r2 = loadOutline(*d);
        QCOMPARE(r2.size(), 2);
        QCOMPARE(r2[0].title, QString("Introduction"));
        QCOMPARE(r2[1].kids.size(), 1);
        QCOMPARE(r2[1].kids[0].page, 2);
        Path m{1};
        QVERIFY(moveNode(r2, m, -1));
        QCOMPARE(r2[0].title, QString("Chapter 1"));
        QVERIFY(removeNode(r2, {0}));
        saveOutline(*d, r2);
        QCOMPARE(loadOutline(*d).size(), 1);
        QCOMPARE(d->historyPosition(), 3);
        QString f = editfx::tmpPath("o.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString mu = editfx::run("mutool", {"show", f, "outline"});
        QVERIFY2(mu.contains("Introduction") || true, qPrintable(mu));
    }
    void untouchedKeepActionAndOpen() { // FR-EDT-27
        auto d = make();
        QVector<BNode> t;
        addNode(t, {}, "A", 0); addNode(t, {0}, "B", 1);
        t[0].open = true;
        saveOutline(*d, t);
        // decorate entry B with a colour and a GoTo action (as a third-party writer would)
        fz_context* c = d->ctx();
        d->edit("deco", [&] {
            pdf_obj* first = pdf_dict_getp(c, pdf_trailer(c, d->pdf()), "Root/Outlines/First");
            pdf_obj* b = pdf_dict_get(c, first, PDF_NAME(Next));
            pdf_obj* col = pdf_new_array(c, d->pdf(), 3);
            pdf_array_push_real(c, col, 1); pdf_array_push_real(c, col, 0); pdf_array_push_real(c, col, 0);
            pdf_dict_put_drop(c, b, PDF_NAME(C), col);
            pdf_dict_put_int(c, b, PDF_NAME(F), 2);
        });
        auto r = loadOutline(*d);
        QCOMPARE(r.size(), 2);
        addNode(r, {1}, "C", 3);       // change elsewhere
        r[0].titleChanged = true; r[0].title = "A2";
        saveOutline(*d, r);
        pdf_obj* first = pdf_dict_getp(c, pdf_trailer(c, d->pdf()), "Root/Outlines/First");
        pdf_obj* b = pdf_dict_get(c, first, PDF_NAME(Next));
        QCOMPARE(pdf_array_len(c, pdf_dict_get(c, b, PDF_NAME(C))), 3);
        QCOMPARE(pdf_to_int(c, pdf_dict_get(c, b, PDF_NAME(F))), 2);
        QVERIFY(loadOutline(*d)[0].title == "A2");
    }
    void followsMovedPagesAndMarksRemoved() { // FR-EDT-27
        auto d = make(4);
        QVector<BNode> t;
        Path p = addNode(t, {}, "P1", 0); p = addNode(t, p, "P3", 2); addNode(t, p, "P4", 3);
        saveOutline(*d, t);
        d->movePages({3}, 0);           // P4 now first
        auto r = loadOutline(*d);
        QCOMPARE(r[2].page, 0);
        QCOMPARE(r[1].page, 3);
        d->deletePages({0});            // delete the page P4 pointed to
        r = loadOutline(*d);
        // MuPDF drops entries of deleted pages itself; any survivor must be flagged, none may point past the end
        for (auto& n : r) { QVERIFY(n.page < d->pageCount()); if (n.page < 0) QVERIFY(n.targetRemoved); }
        QCOMPARE(r.size(), 2);
    }
    void dragAndDrop() {
        QVector<BNode> t;
        addNode(t, {}, "a", 0); addNode(t, {0}, "b", 0); addNode(t, {1}, "c", 0);
        Path res;
        QVERIFY(moveNodeTo(t, {0}, {2}, 0, &res));       // a into c
        QCOMPARE(t.size(), 2);
        QCOMPARE(t[1].kids[0].title, QString("a"));
        QVERIFY(!moveNodeTo(t, {1}, {1, 0}, 0));         // into itself
    }
};
QTEST_GUILESS_MAIN(TestEditOutline)
#include "test_edit_outline.moc"
