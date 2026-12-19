// FR-STM-11: signature library export/import round trip and merge rules.
#include "core/sign_library.h"
#include <QTemporaryDir>
#include <QtTest>
using namespace folio::sign;

class TestSignLibrary : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    static SignatureRec sig(const QString& name, const QString& kind, const QByteArray& png) {
        SignatureRec r; r.name = name; r.kind = kind; r.source = "drawn"; r.svg = "<svg/>"; r.png = png; r.width = 120; r.height = 40; return r;
    }
private slots:
    void roundTrip_FR_STM_11() {
        Db a(dir.filePath("a/folio.db")); QVERIFY(a.ok());
        a.addSignature(sig("Work", "signature", "PNG1"));
        a.addSignature(sig("JD", "initials", "PNG2"));
        StampRec st; st.name = "Approved"; st.kind = "text"; st.payload = QJsonObject{{"text", "OK"}}; st.png = "PNG3";
        a.addStamp(st);
        const QString file = dir.filePath("lib.folio-signatures.json");
        QVERIFY(exportLibrary(a, file));
        Db b(dir.filePath("b/folio.db")); QVERIFY(b.ok());
        LibraryCounts c;
        QString err;
        QVERIFY2(importLibrary(b, file, &c, &err), qPrintable(err));
        QCOMPARE(c.signatures, 2); QCOMPARE(c.stamps, 1); QCOMPARE(c.skipped, 0);
        QCOMPARE(b.signatures().size(), 2);
        QCOMPARE(b.signatures("initials").first().png, QByteArray("PNG2"));
        QCOMPARE(b.stamps().first().payload.value("text").toString(), QString("OK"));
        QVERIFY(b.defaultSignature("signature"));
        // importing again adds nothing
        QVERIFY(importLibrary(b, file, &c));
        QCOMPARE(c.signatures, 0); QCOMPARE(c.stamps, 0); QCOMPARE(c.skipped, 3);
        QCOMPARE(b.signatures().size(), 2);
    }
    void importKeepsOwnDefault() {
        Db a(dir.filePath("c/folio.db")); a.addSignature(sig("Theirs", "signature", "T"));
        const QString file = dir.filePath("c.json");
        QVERIFY(exportLibrary(a, file));
        Db b(dir.filePath("d/folio.db")); const QString mine = b.addSignature(sig("Mine", "signature", "M"));
        QVERIFY(importLibrary(b, file));
        QCOMPARE(b.signatures().size(), 2);
        QCOMPARE(b.defaultSignature("signature")->id, mine);
    }
    void rejectsOtherFiles() {
        Db b(dir.filePath("e/folio.db"));
        QFile f(dir.filePath("x.json")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{\"hello\":1}"); f.close();
        QString err;
        QVERIFY(!importLibrary(b, f.fileName(), nullptr, &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!importLibrary(b, dir.filePath("missing.json"), nullptr, &err));
        QCOMPARE(b.signatures().size(), 0);
    }
};
QTEST_GUILESS_MAIN(TestSignLibrary)
#include "test_sign_library.moc"
