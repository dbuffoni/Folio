// Thread-confined MuPDF helpers (RawDoc / rearrange): open states, round trips, page reordering, worker threads.
#include "core/organise_raw.h"
#include "organise_fixtures.h"
#include <QThread>
#include <QtTest>
using namespace folio;
using namespace folio::raw;

class TestOrganiseRaw : public QObject {
    Q_OBJECT
    static QString pageText(RawDoc& d, int p) {
        // render + compare is overkill: write to bytes and let PdfDoc extract the text
        QByteArray b = d.toBytes();
        std::unique_ptr<PdfDoc> pd(testpdf::open(b));
        return pd->textInRect(p, QRectF(0, 0, 700, 900));
    }
private slots:
    void openStates_FR_MRG_01() {
        RawDoc::Status st; QString err;
        auto ok = RawDoc::openData(orgfix::doc("A", 3), {}, &st, &err);
        QVERIFY(ok); QCOMPARE(st, RawDoc::Status::Ok);
        QCOMPARE(ok->pageCount(), 3);
        QSizeF s = ok->pageSize(0);
        QVERIFY(qAbs(s.width() - 595.276) < 0.5 && qAbs(s.height() - 841.89) < 0.5);
        QVERIFY(!RawDoc::openData("this is not a pdf", {}, &st, &err));
        QCOMPARE(st, RawDoc::Status::Invalid);
        QVERIFY(!err.isEmpty());
        QVERIFY(!RawDoc::openData({}, {}, &st));
        QCOMPARE(st, RawDoc::Status::Invalid);
        QVERIFY(!RawDoc::open(orgfix::tempDir() + "/missing.pdf", {}, &st, &err));
        QCOMPARE(st, RawDoc::Status::Invalid);
        QVERIFY(RawDoc::openData(orgfix::doc("A", 1), {}, nullptr, nullptr));    // null out-parameters are allowed
    }
    void passwords_FR_MRG_04() {
        QString f = orgfix::encrypted("enc.pdf", "Secret", 2, "hunter2");
        RawDoc::Status st;
        QVERIFY(!RawDoc::open(f, {}, &st));          QCOMPARE(st, RawDoc::Status::NeedPassword);
        QVERIFY(!RawDoc::open(f, "nope", &st));       QCOMPARE(st, RawDoc::Status::WrongPassword);
        auto d = RawDoc::open(f, "hunter2", &st);
        QVERIFY(d);                                   QCOMPARE(st, RawDoc::Status::Ok);
        QCOMPARE(d->pageCount(), 2);
        QVERIFY(!d->render(0, 0.3).isNull());          // authenticated: pages are readable
    }
    void createSaveRoundTrip_FR_MRG_02() {
        auto dst = RawDoc::create();
        QCOMPARE(dst->pageCount(), 0);
        auto src = RawDoc::openData(orgfix::doc("S", 3), {}, nullptr);
        {
            Grafter g(*dst);
            g.page(*src, 2); g.page(*src, 0); g.page(*src, 1, 0);       // append, append, insert at front
            g.finish(src->pdf()); g.release(src->pdf());
        }
        QCOMPARE(dst->pageCount(), 3);
        QVERIFY(pageText(*dst, 0).contains("S page 2 of 3"));
        QVERIFY(pageText(*dst, 1).contains("S page 3 of 3"));
        QVERIFY(pageText(*dst, 2).contains("S page 1 of 3"));
        QString path = orgfix::tempDir() + "/raw-out.pdf", err;
        QVERIFY2(dst->saveTo(path, &err), qPrintable(err));
        QVERIFY(orgfix::qpdfOk(path));
        QCOMPARE(orgfix::pageCountOf(path), 3);
        QVERIFY(!QFile::exists(path + ".folio-tmp"));                    // no temp file left behind
        QVERIFY(!dst->saveTo(orgfix::tempDir() + "/no/such/dir/x.pdf", &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(dst->toBytes(nullptr, false).size() >= dst->toBytes(nullptr, true).size());   // compression never grows the file much
    }
    void rearrange_FR_ORG_12() {
        auto d = RawDoc::openData(orgfix::doc("R", 4), {}, nullptr);
        rearrange(*d, {3, 1});                                          // subset + order: unlisted pages are dropped
        QCOMPARE(d->pageCount(), 2);
        QVERIFY(pageText(*d, 0).contains("R page 4 of 4"));
        QVERIFY(pageText(*d, 1).contains("R page 2 of 4"));
        auto e = RawDoc::openData(orgfix::doc("R", 3), {}, nullptr);
        rearrange(*e, {2, 1, 0});
        QVERIFY(pageText(*e, 0).contains("R page 3 of 3"));
        auto f = RawDoc::openData(orgfix::doc("R", 3), {}, nullptr);
        QVERIFY_EXCEPTION_THROWN(rearrange(*f, {0, 7}), PdfError);      // out-of-range index is an error, not memory damage
        QCOMPARE(f->pageCount(), 3);                                    // and the document stays usable
    }
    void renderAndThumbnail_FR_ORG_01() {
        auto d = RawDoc::openData(orgfix::doc("T", 1), {}, nullptr);
        QImage im = d->render(0, 0.5);
        QVERIFY(qAbs(im.width() - 298) <= 1 && qAbs(im.height() - 421) <= 1);
        QCOMPARE(im.pixel(1, 1), qRgb(255, 255, 255));                    // white paper
        bool ink = false;
        for (int y = 0; y < im.height() && !ink; ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 128) { ink = true; break; }
        QVERIFY(ink);
        QImage th = d->thumbnail(0, 100);
        QVERIFY(qMax(th.width(), th.height()) >= 99 && qMax(th.width(), th.height()) <= 101);
        QVERIFY_EXCEPTION_THROWN(d->render(5, 1.0), PdfError);            // missing page is reported
    }
    void threadConfined_FR_MRG_06() {
        // each worker thread gets its own context and documents; results must not interfere
        QByteArray data = orgfix::doc("W", 5);
        std::atomic<int> good{0};
        QList<QThread*> ts;
        for (int i = 0; i < 4; ++i) {
            ts << QThread::create([&] {
                for (int k = 0; k < 3; ++k) {
                    auto d = RawDoc::openData(data, {}, nullptr);
                    if (!d || d->pageCount() != 5) return;
                    rearrange(*d, {4, 0});
                    if (d->pageCount() != 2 || d->render(0, 0.2).isNull() || d->toBytes().isEmpty()) return;
                }
                ++good;
            });
            ts.last()->start();
        }
        for (auto* t : ts) { t->wait(); delete t; }
        QCOMPARE(good.load(), 4);
    }
};
QTEST_GUILESS_MAIN(TestOrganiseRaw)
#include "test_organise_raw.moc"
