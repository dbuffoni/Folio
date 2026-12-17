// Core logic of the view/app areas: search, fuzzy matching, tones, recovery files, thumbnails cache, properties.
#include "core/app_recovery.h"
#include "core/app_thumbs.h"
#include "core/view_docprops.h"
#include "core/view_fuzzy.h"
#include "core/view_reading.h"
#include "core/view_search.h"
#include "testpdf.h"
#include "view_fixtures.h"
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
using namespace folio;

class TestViewCore : public QObject {
    Q_OBJECT
    static std::unique_ptr<PdfDoc> doc(const QByteArray& b, const QString& pw = {}) { QString e; return std::unique_ptr<PdfDoc>(PdfDoc::openData(b, pw, &e)); }
private slots:
    void searchPageCaseAndWord_FR_VIEW_04() {
        auto d = doc(viewfx::linked());
        QVERIFY(d);
        view::SearchOptions o; o.needle = "alpha";
        auto h = view::searchPage(*d, 0, o);
        QCOMPARE(h.size(), 3);                      // alpha, Alpha, alphabet
        QVERIFY(h[0].snippet().contains("alpha beta"));
        QCOMPARE(h[0].match, QString("alpha"));
        o.caseSensitive = true;
        QCOMPARE(view::searchPage(*d, 0, o).size(), 2);
        o.caseSensitive = false; o.wholeWord = true;
        QCOMPARE(view::searchPage(*d, 0, o).size(), 2);   // not "alphabet"
        QCOMPARE(view::searchPage(*d, 2, o).size(), 2);
        QVERIFY(view::searchPage(*d, 3, o).isEmpty());
        // hit rectangles are in page space on a rotated page too
        view::SearchOptions b; b.needle = "beta only";
        auto r = view::searchPage(*d, 1, b);
        QCOMPARE(r.size(), 1);
        QSizeF sz = d->pageSize(1);
        QVERIFY(r[0].rect.left() >= 0 && r[0].rect.right() <= sz.width() && r[0].rect.bottom() <= sz.height());
        QVERIFY(r[0].rect.width() < 30 && r[0].rect.height() > 20);   // the line runs vertically on a page rotated by 90
        QVERIFY(view::searchPage(*d, 0, view::SearchOptions{"", false, false}).isEmpty());
    }
    void runnerIsIncrementalAndOrdered_FR_VIEW_04() {
        auto d = doc(viewfx::needles(120, 10));
        view::SearchRunner run(d.get());
        QList<int> pages; int fin = -1; bool cancelled = true;
        connect(&run, &view::SearchRunner::pageHits, this, [&](int, const QVector<view::SearchHit>& h) { pages << h[0].page; });
        connect(&run, &view::SearchRunner::finished, this, [&](int, bool c) { fin = 1; cancelled = c; });
        run.start({"needle", false, false}, 55);
        QTRY_VERIFY_WITH_TIMEOUT(fin == 1, 15000);
        QVERIFY(!cancelled);
        QCOMPARE(pages.size(), 12);
        QCOMPARE(pages.first(), 60);               // starts at the current page, wraps around
        QCOMPARE(pages.last(), 50);
    }
    void runnerCancelAndRestart() {
        auto d = doc(viewfx::needles(300, 1));
        view::SearchRunner run(d.get());
        int total = 0, finished = 0;
        connect(&run, &view::SearchRunner::pageHits, this, [&](int, const QVector<view::SearchHit>& h) { total += int(h.size()); });
        connect(&run, &view::SearchRunner::finished, this, [&](int, bool) { ++finished; });
        run.start({"haystack", false, false}, 0);
        run.start({"needle", false, false}, 0);       // supersedes the first
        QTRY_VERIFY_WITH_TIMEOUT(finished >= 1 && !run.running(), 20000);
        QTest::qWait(100);
        QCOMPARE(finished, 1);
        QCOMPARE(total, 300);
        // destruction while running must not crash or hang
        { view::SearchRunner r2(d.get()); r2.start({"needle", false, false}, 0); }
    }
    void runnerSearchesUnsavedAndEncrypted() {
        auto d = doc(viewfx::linked());
        d->deletePages({0});                        // dirty -> snapshot route
        view::SearchRunner run(d.get());
        int total = 0; bool fin = false;
        connect(&run, &view::SearchRunner::pageHits, this, [&](int, const QVector<view::SearchHit>& h) { total += int(h.size()); });
        connect(&run, &view::SearchRunner::finished, this, [&](int, bool) { fin = true; });
        run.start({"alpha", false, false}, 0);
        QTRY_VERIFY_WITH_TIMEOUT(fin, 10000);
        QCOMPARE(total, 2);                         // page 1 (with 3 hits) was deleted
        auto e = doc(viewfx::encrypted("secret"), "secret");
        QVERIFY(e);
        view::SearchRunner r2(e.get()); total = 0; fin = false;
        connect(&r2, &view::SearchRunner::pageHits, this, [&](int, const QVector<view::SearchHit>& h) { total += int(h.size()); });
        connect(&r2, &view::SearchRunner::finished, this, [&](int, bool) { fin = true; });
        r2.start({"alpha", false, false}, 0);
        QTRY_VERIFY_WITH_TIMEOUT(fin, 10000);
        QCOMPARE(total, 5);
    }
    void fuzzy_FR_APP_09() {
        using view::fuzzyMatch;
        QVERIFY(fuzzyMatch("sav", "Save as…").matched);
        QVERIFY(!fuzzyMatch("xyz", "Save as…").matched);
        QVERIFY(fuzzyMatch("rp", "Rotate pages").matched);
        QVERIFY(fuzzyMatch("sa", "Save").score > fuzzyMatch("sa", "Insert blank page").score);
        QVERIFY(fuzzyMatch("rot pag", "Rotate pages").matched);       // each word separately
        QVERIFY(fuzzyMatch("", "anything").matched);
        QVERIFY(fuzzyMatch("save", "Save").score > fuzzyMatch("save", "Select all and save everything").score);
        QCOMPARE(fuzzyMatch("sav", "Save").positions, (QVector<int>{0, 1, 2}));
    }
    void tones_FR_VIEW_07() {
        QImage im(2, 1, QImage::Format_RGB32);
        im.setPixel(0, 0, qRgb(255, 255, 255)); im.setPixel(1, 0, qRgb(120, 120, 120));
        QImage s = im; view::applyTone(s, view::ToneSepia);
        QVERIFY(qRed(s.pixel(0, 0)) > qBlue(s.pixel(0, 0)) + 20);     // warm paper
        QVERIFY(qRed(s.pixel(0, 0)) > 230);
        QImage hc = im; view::applyTone(hc, view::ToneHighContrast);
        QCOMPARE(qRed(hc.pixel(0, 0)), 255);
        QCOMPARE(qRed(hc.pixel(1, 0)), (120 - 80) * 255 / 95);
        QImage n = im; view::applyTone(n, view::ToneNone);
        QCOMPARE(n, im);
        // through the renderer
        auto d = doc(testpdf::simple(1, 3));
        RenderOptions o; o.scale = 0.5;
        QImage plain = d->render(0, o); o.tone = view::ToneSepia; QImage sep = d->render(0, o);
        QVERIFY(qBlue(sep.pixel(2, 2)) < qBlue(plain.pixel(2, 2)));
    }
    void recoveryFiles_FR_APP_06() {
        QTemporaryDir t; const QString dir = recovery::dirFor(t.path());
        const QString id = recovery::newId();
        QVERIFY(recovery::write(dir, id, QByteArray("%PDF-1.4 fake"), "/tmp/a.pdf", "a.pdf"));
        QVERIFY(recovery::write(dir, id, QByteArray("%PDF-1.4 fake2"), "/tmp/a.pdf", "a.pdf"));   // overwrite is atomic
        QVERIFY(recovery::write(dir, "second", QByteArray("%PDF"), "", "Untitled"));
        auto l = recovery::list(dir);
        QCOMPARE(l.size(), 2);
        for (const auto& e : l) if (e.id == id) { QCOMPARE(e.originalPath, QString("/tmp/a.pdf")); QCOMPARE(recovery::read(e), QByteArray("%PDF-1.4 fake2")); }
        QFile::remove(dir + "/second.pdf");           // half-written entry is dropped
        QCOMPARE(recovery::list(dir).size(), 1);
        recovery::remove(dir, id);
        QVERIFY(recovery::list(dir).isEmpty());
        QVERIFY(!recovery::write(dir, id, {}, "", ""));
    }
    void thumbnailCache() {
        QTemporaryDir t;
        QString p = testpdf::writeTemp(testpdf::simple(2), "thumb.pdf");
        QImage a = thumbs::firstPage(p, t.path() + "/c", 80);
        QVERIFY(!a.isNull());
        QCOMPARE(std::max(a.width(), a.height()), 80);
        QCOMPARE(QDir(t.path() + "/c").entryList({"*.png"}).size(), 1);
        QImage b = thumbs::firstPage(p, t.path() + "/c", 80);       // from cache
        QCOMPARE(b.size(), a.size());
        QVERIFY(thumbs::firstPage("/nonexistent.pdf", t.path()).isNull());
    }
    void properties_FR_VIEW_11() {
        QString path = testpdf::writeTemp(viewfx::linked(), "props.pdf");
        auto d = doc(viewfx::linked());
        auto p = view::gatherProps(*d, path);
        QCOMPARE(p.pages, 4);
        QCOMPARE(p.info.title, QString("Fixture doc"));
        QCOMPARE(p.info.author, QString("Test Author"));
        QCOMPARE(p.fileSize, QFileInfo(path).size());
        QVERIFY(p.info.version.contains("1.7"));
        QCOMPARE(p.created.left(10), QString("2024-01-31"));
        QVERIFY(p.encryption.isEmpty());
        QCOMPARE(p.sizes.size(), 3);                                 // A4 portrait (2 pages), A4 landscape (rotated page), Letter
        QCOMPARE(p.fonts.size(), 1);
        QCOMPARE(p.fonts[0].name, QString("Helvetica"));
        QVERIFY(!p.fonts[0].embedded);
        QVERIFY(view::formatSize({595.276, 841.89}, "mm").contains("210 × 297 mm (A4)"));
        QVERIFY(view::formatSize({612, 792}, "in").contains("8.50 × 11.00 in (Letter)"));
        auto e = doc(viewfx::encrypted("pw"), "pw");
        auto pe = view::gatherProps(*e, {});
        QVERIFY(pe.info.encrypted);
        QVERIFY(pe.encryption.contains("AES"));
        QVERIFY(pe.fileSize < 0);
    }
};
QTEST_GUILESS_MAIN(TestViewCore)
#include "test_view_core.moc"
