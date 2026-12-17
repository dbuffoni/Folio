#include "core/organise_ops.h"
#include "organise_fixtures.h"
#include <QtTest>
using namespace folio;
using namespace folio::organise;

static std::unique_ptr<PdfDoc> mk(int n, const QString& tag = "P") { return std::unique_ptr<PdfDoc>(testpdf::open(orgfix::doc(tag, n))); }
static QString pageText(PdfDoc& d, int p) { return d.textInRect(p, QRectF(0, 0, 700, 900)); }

class TestOrganiseOps : public QObject {
    Q_OBJECT
private slots:
    void ranges_FR_MRG_01() {
        QList<int> r; QString e;
        QVERIFY(parseRanges("1-3,7,10-", 12, &r, &e));
        QCOMPARE(r, (QList<int>{0, 1, 2, 6, 9, 10, 11}));
        QVERIFY(parseRanges("", 4, &r)); QCOMPARE(r.size(), 4);
        QVERIFY(parseRanges("-2", 5, &r)); QCOMPARE(r, (QList<int>{0, 1}));
        QVERIFY(parseRanges("4-2", 5, &r)); QCOMPARE(r, (QList<int>{3, 2, 1}));
        QVERIFY(!parseRanges("9", 5, &r, &e)); QVERIFY(e.contains("beyond"));
        QVERIFY(!parseRanges("a-b", 5, &r, &e));
        QVERIFY(!parseRanges("0", 5, &r, &e));
        QCOMPARE(formatRanges({0, 1, 2, 6, 9, 10}), QString("1-3,7,10-11"));
        QCOMPARE(formatRanges({}), QString());
    }
    void selections_FR_ORG_02() {
        QCOMPARE(oddPages(5), (QList<int>{0, 2, 4}));
        QCOMPARE(evenPages(5), (QList<int>{1, 3}));
        QCOMPARE(afterSelection({1, 3}, 10), 4);
        QCOMPARE(afterSelection({}, 10), 10);
        QCOMPARE(beforeSelection({4, 2}), 2);
    }
    void blankSizes_FR_ORG_07() {
        QSizeF a4 = blankPageSize(PaperSize::A4, {}, false, {});
        QVERIFY(qAbs(a4.width() - 595.276) < .01 && a4.height() > a4.width());
        QSizeF l = blankPageSize(PaperSize::Letter, {}, true, {});
        QCOMPARE(l, QSizeF(792, 612));
        QCOMPARE(blankPageSize(PaperSize::SameAsNeighbour, {300, 200}, false, {}), QSizeF(300, 200));
        QCOMPARE(blankPageSize(PaperSize::Custom, {}, false, {100, 150}), QSizeF(100, 150));
    }
    void insertBlank_FR_ORG_07() {
        auto d = mk(3);
        insertBlankPages(*d, 1, 2, {300, 400});
        QCOMPARE(d->pageCount(), 5);
        QCOMPARE(d->pageSize(1), QSizeF(300, 400));
        QCOMPARE(d->pageSize(2), QSizeF(300, 400));
        QVERIFY(pageText(*d, 3).contains("page 2"));
        d->undo();
        QCOMPARE(d->pageCount(), 3);
    }
    void extract_FR_ORG_09() {
        auto d = mk(5);
        std::unique_ptr<PdfDoc> n(extractToNewDoc(*d, {3, 1}));
        QVERIFY(n);
        QCOMPARE(n->pageCount(), 2);
        QVERIFY(pageText(*n, 0).contains("page 2"));
        QVERIFY(pageText(*n, 1).contains("page 4"));
        QVERIFY(n->isDirty());
        QCOMPARE(d->pageCount(), 5);
        QString path = orgfix::tempDir() + "/ex.pdf", err;
        QVERIFY(extractToFile(*d, {0, 4}, path, &err));
        QVERIFY(orgfix::qpdfOk(path));
        QCOMPARE(orgfix::pageCountOf(path), 2);
        QVERIFY(orgfix::text(path).contains("page 5 of 5"));
    }
    void replace_FR_ORG_10() {
        auto d = mk(5, "A");
        auto s = mk(2, "B");
        replacePages(*d, {1, 2}, *s, {1, 0});
        QCOMPARE(d->pageCount(), 5);
        QVERIFY(pageText(*d, 0).contains("A page 1"));
        QVERIFY(pageText(*d, 1).contains("B page 2"));
        QVERIFY(pageText(*d, 2).contains("B page 1"));
        QVERIFY(pageText(*d, 3).contains("A page 4"));
        d->undo();
        QCOMPARE(d->pageCount(), 5);
        QVERIFY(pageText(*d, 1).contains("A page 2"));
        // different counts
        replacePages(*d, {0, 1, 2}, *s, {0});
        QCOMPARE(d->pageCount(), 3);
        QVERIFY(pageText(*d, 0).contains("B page 1"));
        QVERIFY(pageText(*d, 1).contains("A page 4"));
    }
    void reverse_FR_ORG_12() {
        auto d = mk(4);
        reversePages(*d);
        QVERIFY(pageText(*d, 0).contains("page 4"));
        QVERIFY(pageText(*d, 3).contains("page 1"));
        d->undo();
        reversePages(*d, {0, 1, 2});
        QVERIFY(pageText(*d, 0).contains("page 3"));
        QVERIFY(pageText(*d, 2).contains("page 1"));
        QVERIFY(pageText(*d, 3).contains("page 4"));
    }
    void interleave_FR_ORG_12() {
        auto f = mk(3, "F"), b = mk(3, "B");
        std::unique_ptr<PdfDoc> r(interleave(*f, *b, false));
        QVERIFY(r);
        QCOMPARE(r->pageCount(), 6);
        QVERIFY(pageText(*r, 0).contains("F page 1"));
        QVERIFY(pageText(*r, 1).contains("B page 1"));
        QVERIFY(pageText(*r, 5).contains("B page 3"));
        std::unique_ptr<PdfDoc> r2(interleave(*f, *b, true));
        QVERIFY(pageText(*r2, 1).contains("B page 3"));
        QVERIFY(pageText(*r2, 5).contains("B page 1"));
        auto b2 = mk(2, "B");
        QString err;
        QVERIFY(!interleave(*f, *b2, false, &err));
        QVERIFY(!err.isEmpty());
    }
    void crop_FR_ORG_11() {
        auto d = mk(3);
        QSizeF before = d->pageSize(0);
        cropPages(*d, {0, 2}, QMarginsF(10, 20, 30, 40));
        QCOMPARE(d->pageSize(0), QSizeF(before.width() - 40, before.height() - 60));
        QCOMPARE(d->pageSize(1), before);
        QCOMPARE(d->pageSize(2), d->pageSize(0));
        d->undo();
        QCOMPARE(d->pageSize(0), before);
        QVERIFY_EXCEPTION_THROWN(cropPages(*d, {0}, QMarginsF(400, 0, 400, 0)), PdfError);
        cropPages(*d, {1}, QMarginsF(5, 5, 5, 5));
        resetCrop(*d, {1});
        QCOMPARE(d->pageSize(1), before);
    }
    void cropRotatedPage_FR_ORG_11() {
        auto d = mk(1);
        d->rotatePages({0}, 90);
        QSizeF before = d->pageSize(0);       // landscape now
        QVERIFY(before.width() > before.height());
        // margins are in PAGE space (what the user sees): remove 50 pt from the left and 10 from the top
        cropPages(*d, {0}, QMarginsF(50, 10, 0, 0));
        QCOMPARE(d->pageSize(0), QSizeF(before.width() - 50, before.height() - 10));
        // the text "page 1" sits at the top-left of the unrotated page = top-right... just check the page still renders
        RenderOptions ro; ro.scale = 0.5;
        QVERIFY(!d->render(0, ro).isNull());
        QString path = orgfix::tempDir() + "/crop.pdf", err;
        QVERIFY(d->save(path, {}, &err));
        QVERIFY(orgfix::qpdfOk(path));
    }
    // PdfDoc::importPages / duplicatePages (MuPDF graft) drop annotations; the organise helpers keep them.
    void annotationsSurvive_FR_ORG_06_08_09() {
        auto countLinks = [](PdfDoc& d, int p) { return d.links(p).size(); };
        auto countAnnots = [](PdfDoc& d, int p) {
            int n = 0;
            PdfDoc::PageRef ref(d, p);
            pdf_page* pg = ref.pdfPage();
            for (pdf_annot* a = pdf_first_annot(d.ctx(), pg); a; a = pdf_next_annot(d.ctx(), a)) ++n;
            return n;
        };
        auto d = std::unique_ptr<PdfDoc>(testpdf::open(orgfix::docWithAnnots()));
        QCOMPARE(countLinks(*d, 0), 2);
        QCOMPARE(countAnnots(*d, 1), 1);
        duplicatePages(*d, {0, 1});
        QCOMPARE(d->pageCount(), 5);
        QCOMPARE(countLinks(*d, 1), 2);
        QCOMPARE(countAnnots(*d, 3), 1);
        d->undo();
        QCOMPARE(d->pageCount(), 3);
        // extract pages 1 and 3: the internal link to page 3 is re-targeted to the copy (now page 2)
        std::unique_ptr<PdfDoc> n(extractToNewDoc(*d, {0, 2}));
        auto links = n->links(0);
        QCOMPARE(links.size(), 2);
        int internal = 0;
        for (auto& l : links) if (!l.external()) { ++internal; QCOMPARE(l.page, 1); }
        QCOMPARE(internal, 1);
        // extract pages 1 only: the internal link has no target and is dropped, the URI link stays
        std::unique_ptr<PdfDoc> one(extractToNewDoc(*d, {0}));
        QCOMPARE(one->links(0).size(), 1);
        QVERIFY(one->links(0)[0].external());
        // import into another doc keeps annotations
        auto dst = mk(2);
        importPages(*dst, *d, {1}, 1);
        QCOMPARE(dst->pageCount(), 3);
        QCOMPARE(countAnnots(*dst, 1), 1);
        QString path = orgfix::tempDir() + "/annots.pdf", err;
        QVERIFY(dst->save(path, {}, &err));
        QVERIFY(orgfix::qpdfOk(path));
    }
};
QTEST_GUILESS_MAIN(TestOrganiseOps)
#include "test_organise_ops.moc"
