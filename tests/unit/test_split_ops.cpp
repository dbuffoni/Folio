#include "core/split_ops.h"
#include "organise_fixtures.h"
#include <QtTest>
using namespace folio;
using namespace folio::split;

class TestSplitOps : public QObject {
    Q_OBJECT
private slots:
    void plan_FR_MRG_04() {
        QList<Part> p; QString e;
        QVERIFY(planParts(10, Mode::EveryN, {}, 3, &p));
        QCOMPARE(p.size(), 4);
        QCOMPARE(p[3].pages, (QList<int>{9}));
        QCOMPARE(p[1].from, 4); QCOMPARE(p[1].to, 6);
        QVERIFY(planParts(4, Mode::Single, {}, 1, &p));
        QCOMPARE(p.size(), 4);
        QVERIFY(planParts(10, Mode::Ranges, {"1-3", "", "5,7-8"}, 1, &p));
        QCOMPARE(p.size(), 2);
        QCOMPARE(p[1].pages, (QList<int>{4, 6, 7}));
        QCOMPARE(p[1].n, 2);
        QVERIFY(!planParts(10, Mode::Ranges, {"1-30"}, 1, &p, &e));
        QVERIFY(e.contains("beyond"));
        QVERIFY(!planParts(10, Mode::Ranges, {"", " "}, 1, &p, &e));
        QVERIFY(!planParts(10, Mode::EveryN, {}, 0, &p, &e));
    }
    void template_FR_MRG_05() {
        Part part; part.n = 3; part.from = 5; part.to = 9; part.pages = {4};
        QString n, e;
        QVERIFY(expandTemplate("{name}_{n}_{from}-{to}", "report", part, 12, &n));
        QCOMPARE(n, QString("report_03_5-9.pdf"));
        QVERIFY(expandTemplate("a/b:c", "x", part, 1, &n));
        QCOMPARE(n, QString("a_b_c.pdf"));
        QVERIFY(expandTemplate("", "doc", part, 9, &n));
        QCOMPARE(n, QString("doc_3.pdf"));
        QVERIFY(expandTemplate("keep.PDF", "x", part, 1, &n));
        QCOMPARE(n, QString("keep.PDF"));
        QVERIFY(!expandTemplate("{page}", "x", part, 1, &n, &e));
        QVERIFY(e.contains("{page}"));
    }
    void conflicts_FR_MRG_05() {
        QDir dir(orgfix::tempDir() + "/conf");
        dir.mkpath(".");
        QFile f(dir.filePath("doc_1.pdf")); f.open(QIODevice::WriteOnly); f.write("x"); f.close();
        QList<Part> parts; planParts(3, Mode::Single, {}, 1, &parts);
        QList<PlannedFile> out;
        QVERIFY(planFiles(parts, "{name}_{n}", "doc", dir, Conflict::Ask, &out));
        QVERIFY(out[0].conflict); QVERIFY(!out[1].conflict);
        QCOMPARE(out[0].name, QString("doc_1.pdf"));
        QVERIFY(planFiles(parts, "{name}_{n}", "doc", dir, Conflict::AutoNumber, &out));
        QCOMPARE(out[0].name, QString("doc_1 (2).pdf"));
        QVERIFY(!out[0].conflict);
        // template that maps two parts to one name: always numbered
        QVERIFY(planFiles(parts, "same", "doc", dir, Conflict::Overwrite, &out));
        QCOMPARE(out[0].name, QString("same.pdf"));
        QCOMPARE(out[1].name, QString("same (2).pdf"));
        QCOMPARE(out[2].name, QString("same (3).pdf"));
    }
    void execute_FR_MRG_04_06() {
        QByteArray data = orgfix::doc("S", 7);
        QDir dir(orgfix::tempDir() + "/out1");
        QList<Part> parts; planParts(7, Mode::Ranges, {"1-2", "3,7", "4-6"}, 1, &parts);
        QList<PlannedFile> files; QVERIFY(planFiles(parts, "{name}_{from}-{to}", "src", dir, Conflict::AutoNumber, &files));
        int steps = 0;
        Result r = execute(data, {}, files, dir, false, nullptr, [&](int, int t) { ++steps; QCOMPARE(t, 3); });
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.written.size(), 3);
        QCOMPARE(steps, 3);
        QCOMPARE(r.written[1], QString("src_3-7.pdf"));
        for (auto& n : r.written) QVERIFY(orgfix::qpdfOk(dir.filePath(n)));
        QCOMPARE(orgfix::pageCountOf(dir.filePath("src_3-7.pdf")), 2);
        QString t = orgfix::text(dir.filePath("src_3-7.pdf"));
        QVERIFY(t.contains("S page 3 of 7") && t.contains("S page 7 of 7") && !t.contains("page 4"));
        // overwrite handling: re-run with Ask semantics (conflicts flagged) and overwrite=false skips them
        QVERIFY(planFiles(parts, "{name}_{from}-{to}", "src", dir, Conflict::Ask, &files));
        QVERIFY(files[0].conflict);
        r = execute(data, {}, files, dir, false);
        QCOMPARE(r.written.size(), 0);
        QCOMPARE(r.skipped.size(), 3);
        r = execute(data, {}, files, dir, true);
        QCOMPARE(r.written.size(), 3);
    }
    void cancel_FR_MRG_06() {
        QByteArray data = orgfix::doc("S", 20);
        QDir dir(orgfix::tempDir() + "/out2");
        QList<Part> parts; planParts(20, Mode::Single, {}, 1, &parts);
        QList<PlannedFile> files; planFiles(parts, "{name}_{n}", "c", dir, Conflict::AutoNumber, &files);
        std::atomic<bool> cancel{false};
        Result r = execute(data, {}, files, dir, false, &cancel, [&](int d, int) { if (d == 5) cancel = true; });
        QVERIFY(r.cancelled);
        QCOMPARE(r.written.size(), 5);
        QCOMPARE(dir.entryList({"*.pdf"}).size(), 5);
    }
    void encryptedSource_FR_MRG_04() {
        QString enc = orgfix::encrypted("splitenc.pdf", "E", 3, "pw");
        QFile f(enc); f.open(QIODevice::ReadOnly); QByteArray data = f.readAll();
        QDir dir(orgfix::tempDir() + "/out3");
        QList<Part> parts; planParts(3, Mode::Single, {}, 1, &parts);
        QList<PlannedFile> files; planFiles(parts, "{name}_{n}", "e", dir, Conflict::AutoNumber, &files);
        QVERIFY(!execute(data, {}, files, dir, false).error.isEmpty());
        Result r = execute(data, "pw", files, dir, false);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.written.size(), 3);
    }
};
QTEST_GUILESS_MAIN(TestSplitOps)
#include "test_split_ops.moc"
