#include "core/merge_ops.h"
#include "core/organise_ops.h"
#include "organise_fixtures.h"
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::merge;

static QString save(const Result& r, const QString& name) {
    QString p = orgfix::tempDir() + "/" + name;
    QFile f(p); f.open(QIODevice::WriteOnly); f.write(r.bytes);
    return p;
}
static Source src(const QString& path, const QString& range = {}, const QString& pw = {}) { Source s; s.path = path; s.range = range; s.password = pw; return s; }

class TestMergeOps : public QObject {
    Q_OBJECT
private slots:
    void mergeOrderAndRanges_FR_MRG_01() {
        QString a = orgfix::writePdf("ma.pdf", orgfix::doc("A", 3)), b = orgfix::writePdf("mb.pdf", orgfix::doc("B", 4));
        Options o; o.bookmarks = false;
        Result r = mergeSources({src(a, "1,3"), src(b, "2-")}, o);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.pages, 5);
        QString p = save(r, "m1.pdf");
        QVERIFY(orgfix::qpdfOk(p));
        QCOMPARE(orgfix::pageCountOf(p), 5);
        QString t = orgfix::text(p);
        QVERIFY(t.indexOf("A page 1") < t.indexOf("A page 3"));
        QVERIFY(t.indexOf("A page 3") < t.indexOf("B page 2"));
        QVERIFY(!t.contains("A page 2 of"));
        QVERIFY(!t.contains("B page 1 of"));
        QVERIFY(t.contains("B page 4"));
    }
    void bookmarks_FR_MRG_02() {
        QString a = orgfix::writePdf("oa.pdf", orgfix::doc("A", 2, true)), b = orgfix::writePdf("ob.pdf", orgfix::doc("B", 3, true));
        Result r = mergeSources({src(a), src(b, "2-3")}, Options{});
        QVERIFY2(r.ok(), qPrintable(r.error));
        QString p = save(r, "m2.pdf");
        QVERIFY(orgfix::qpdfOk(p));
        std::unique_ptr<PdfDoc> d(PdfDoc::open(p, {}, nullptr));
        QVERIFY(d);
        auto ol = d->outline();
        QCOMPARE(ol.size(), 2);
        QCOMPARE(ol[0].title, QString("oa"));
        QCOMPARE(ol[0].page, 0);
        QCOMPARE(ol[1].title, QString("ob"));
        QCOMPARE(ol[1].page, 2);
        // nested outline of file A: chapter 1 -> page 0, chapter 2 -> page 1
        QCOMPARE(ol[0].children.size(), 2);
        QCOMPARE(ol[0].children[1].page, 1);
        // file B: chapters for pages 2-3 only (chapter 1 dropped), at merged pages 2, 3
        QCOMPARE(ol[1].children.size(), 2);
        QVERIFY(ol[1].children[0].title.contains("chapter 2"));
        QCOMPARE(ol[1].children[0].page, 2);
        QCOMPARE(ol[1].children[1].page, 3);
        // without bookmarks: none
        Options o; o.bookmarks = false;
        Result r2 = mergeSources({src(a), src(b)}, o);
        std::unique_ptr<PdfDoc> d2(PdfDoc::openData(r2.bytes, {}, nullptr));
        QVERIFY(d2->outline().isEmpty());
    }
    void formFieldCollision_FR_MRG_02() {
        QString a = orgfix::writePdf("fa.pdf", orgfix::doc("A", 1, false, "name")), b = orgfix::writePdf("fb.pdf", orgfix::doc("B", 1, false, "name"));
        Result r = mergeSources({src(a), src(b)}, Options{});
        QVERIFY2(r.ok(), qPrintable(r.error));
        QString p = save(r, "m3.pdf");
        QVERIFY(orgfix::qpdfOk(p));
        QProcess q; q.start("qpdf", {"--json", p}); q.waitForFinished();
        QByteArray js = q.readAllStandardOutput();
        QVERIFY2(js.contains("\"name\"") || js.contains("name"), "field present");
        QVERIFY2(js.contains("name_2"), "colliding field renamed");
        auto mu = [&](const QString& path) {
            QProcess m; m.start("mutool", {"show", p, path}); m.waitForFinished();
            return QString(m.readAllStandardOutput());
        };
        QRegularExpression re("(\\d+) 0 R");
        QStringList names;
        for (auto it = re.globalMatch(mu("trailer/Root/AcroForm/Fields")); it.hasNext();) {
            QString obj = mu(it.next().captured(1));
            QRegularExpressionMatch m = QRegularExpression("/T \\((\\w+)\\)").match(obj);
            names << m.captured(1);
        }
        QCOMPARE(names, (QStringList{"name", "name_2"}));
        // both widgets sit on their own page
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(r.bytes, {}, nullptr));
        QVERIFY(d->info().hasForm);
    }
    void bakeFormFields_FR_MRG_02() {
        QString a = orgfix::writePdf("ba.pdf", orgfix::doc("A", 1, false, "name"));
        Options o; o.keepFormFields = false;
        Result r = mergeSources({src(a)}, o);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QString p = save(r, "m4.pdf");
        QVERIFY(orgfix::qpdfOk(p));
        QVERIFY(orgfix::text(p).contains("A-value"));      // appearance now in the page content
        QProcess m; m.start("mutool", {"show", p, "trailer/Root/AcroForm"}); m.waitForFinished();
        QVERIFY(!QString(m.readAllStandardOutput()).contains("/Fields"));
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(r.bytes, {}, nullptr));
        QVERIFY(!d->info().hasForm);
    }
    void unifyPageSize_FR_MRG_02() {
        QString a = orgfix::writePdf("ua.pdf", orgfix::mixedSizes());
        Options o; o.unifyPageSize = true; o.bookmarks = false;
        Result r = mergeSources({src(a)}, o);
        QVERIFY2(r.ok(), qPrintable(r.error));
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(r.bytes, {}, nullptr));
        for (int i = 0; i < 3; ++i) { QVERIFY(qAbs(d->pageSize(i).width() - 595.276) < 0.1); QVERIFY(qAbs(d->pageSize(i).height() - 841.89) < 0.1); }
        QVERIFY(d->textInRect(1, QRectF(0, 0, 700, 900)).contains("mixed 2"));
        // default: sizes preserved
        Options o2; o2.bookmarks = false;
        std::unique_ptr<PdfDoc> d2(PdfDoc::openData(mergeSources({src(a)}, o2).bytes, {}, nullptr));
        QVERIFY(qAbs(d2->pageSize(1).width() - 792) < 0.1);
        // the unified rotated-landscape page still shows its text inside the page
        auto words = d->search(1, "mixed", false);
        QCOMPARE(words.size(), 1);
        QVERIFY(QRectF(0, 0, 595.3, 841.9).contains(words[0]));
    }
    void images_FR_MRG_03() {
        QString png = orgfix::image("i1.png", 400, 200), jpg = orgfix::image("i2.jpg", 100, 300, Qt::blue), webp = orgfix::image("i3.webp", 64, 64, Qt::green),
                tif = orgfix::image("i4.tif", 50, 80, Qt::yellow);
        Options o; o.bookmarks = false;
        o.image.pageSize = PageSize::A4; o.image.fit = Fit::Fit; o.image.margin = 36;
        Result r = mergeSources({src(png), src(jpg), src(webp), src(tif)}, o);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.pages, 4);
        QString p = save(r, "m5.pdf");
        QVERIFY(orgfix::qpdfOk(p));
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(r.bytes, {}, nullptr));
        QVERIFY(d->pageSize(0).width() > d->pageSize(0).height());      // wide image -> landscape (auto)
        QVERIFY(d->pageSize(1).width() < d->pageSize(1).height());
        // rendered page: blue image inside margins, white margin outside
        RenderOptions ro; ro.scale = 1;
        QImage im = d->render(1, ro);
        QColor centre = im.pixelColor(im.width() / 2, im.height() / 2 + 20);
        QVERIFY2(centre.blue() > 200 && centre.red() < 60, qPrintable(centre.name()));
        QCOMPARE(im.pixelColor(5, 5), QColor(Qt::white));
        QImage g = d->render(2, ro);
        QColor gc = g.pixelColor(g.width() / 2, g.height() / 2 + 10);
        QVERIFY2(gc.green() > 150 && gc.red() < 80, qPrintable(gc.name()));
    }
    void imageLayout_FR_MRG_03() {
        ImagePageOptions o; o.pageSize = PageSize::A4; o.margin = 0; o.fit = Fit::Fit;
        auto L = layoutImagePage({100, 100}, o);
        QCOMPARE(L.page, QSizeF(595.276, 841.89));
        QVERIFY(qAbs(L.rect.width() - 595.276) < 0.01 && qAbs(L.rect.height() - 595.276) < 0.01);
        QVERIFY(qAbs(L.rect.center().y() - 841.89 / 2) < 0.01);
        o.fit = Fit::Fill;
        L = layoutImagePage({100, 100}, o);
        QVERIFY(qAbs(L.rect.height() - 841.89) < 0.01);        // covers the page, clipped by the frame
        o.fit = Fit::Original; o.dpi = 72;
        L = layoutImagePage({100, 100}, o);
        QCOMPARE(L.rect.size(), QSizeF(100, 100));
        o.pageSize = PageSize::Image; o.margin = 10; o.dpi = 72;
        L = layoutImagePage({200, 100}, o);
        QCOMPARE(L.page, QSizeF(220, 120));
        o.pageSize = PageSize::Letter; o.orientation = Orientation::Landscape; o.margin = 36;
        L = layoutImagePage({10, 100}, o);
        QCOMPARE(L.page, QSizeF(792, 612));
        QVERIFY(L.clip.left() == 36 && qAbs(L.clip.width() - 720) < 0.01);
    }
    void inspectAndProblems_FR_MRG_01() {
        QString good = orgfix::writePdf("ia.pdf", orgfix::doc("A", 6));
        auto i = inspect(src(good, "2-4"));
        QCOMPARE(i.totalPages, 6); QCOMPARE(i.pageCount, 3);
        QVERIFY(!i.thumbnail.isNull() && i.thumbnail.width() <= 96);
        QCOMPARE(inspect(src(good, "9")).problem, SourceInfo::Problem::BadRange);
        QString enc = orgfix::encrypted("enc.pdf", "E", 2, "secret");
        QCOMPARE(inspect(src(enc)).problem, SourceInfo::Problem::PasswordRequired);
        QCOMPARE(inspect(src(enc, {}, "nope")).problem, SourceInfo::Problem::WrongPassword);
        auto ok = inspect(src(enc, {}, "secret"));
        QCOMPARE(ok.problem, SourceInfo::Problem::None);
        QCOMPARE(ok.totalPages, 2);
        QString junk = orgfix::writePdf("junk.pdf", "not a pdf");
        QCOMPARE(inspect(src(junk)).problem, SourceInfo::Problem::Invalid);
        auto im = inspect(src(orgfix::image("ii.png", 30, 20)));
        QVERIFY(im.isImage); QCOMPARE(im.pageCount, 1);
        // encrypted merge needs the password
        Options o; o.bookmarks = false;
        QVERIFY(!mergeSources({src(enc)}, o).ok());
        Result r = mergeSources({src(enc, {}, "secret"), src(good, "1")}, o);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.pages, 3);
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(r.bytes, {}, nullptr));
        QVERIFY(!d->info().encrypted);
    }
    void sorting_FR_MRG_01() {
        QList<Source> l;
        for (auto n : {"file10.pdf", "File2.pdf", "file1.pdf"}) { Source s; s.path = QString("/x/") + n; s.modified = (n[4] == '2') ? 1 : 5; l << s; }
        sortSources(l, false);
        QCOMPARE(QFileInfo(l[0].path).fileName(), QString("file1.pdf"));
        QCOMPARE(QFileInfo(l[1].path).fileName(), QString("File2.pdf"));
        QCOMPARE(QFileInfo(l[2].path).fileName(), QString("file10.pdf"));
        sortSources(l, true);
        QCOMPARE(QFileInfo(l[0].path).fileName(), QString("File2.pdf"));
    }
    void cancelAndProgress_FR_MRG_06() {
        QString a = orgfix::writePdf("ca.pdf", orgfix::doc("A", 30));
        std::atomic<bool> cancel{false};
        int calls = 0;
        QList<Source> many; for (int i = 0; i < 5; ++i) many << src(a);
        Result r = mergeSources(many, Options{}, &cancel, [&](int d, int t) { ++calls; QCOMPARE(t, 5); if (d == 2) cancel = true; });
        QVERIFY(r.cancelled);
        QVERIFY(calls >= 2 && calls < 5);
        cancel = false;
        calls = 0;
        r = mergeSources(many, Options{}, &cancel, [&](int, int) { ++calls; });
        QVERIFY(r.ok());
        QCOMPARE(calls, 5);
        QCOMPARE(r.pages, 150);
    }
};
QTEST_GUILESS_MAIN(TestMergeOps)
#include "test_merge_ops.moc"
