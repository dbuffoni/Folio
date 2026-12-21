// Signing-certificate store and trust list (FR-SIG-01/05): import, secrets in the keyring only, trust list.
#include "core/secrets.h"
#include "core/sign_certs.h"
#include <QProcess>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <QtTest>
using namespace folio;
using namespace folio::sign;

namespace {
bool run(const QStringList& args, QByteArray* out = nullptr) {
    QProcess p; p.start("openssl", args);
    if (!p.waitForFinished(30000)) return false;
    if (out) *out = p.readAllStandardOutput();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
QByteArray readAll(const QString& p) { QFile f(p); f.open(QIODevice::ReadOnly); return f.readAll(); }
}

class TestSignCerts : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QByteArray p12A, p12B, derA, derB;
    QString path(const QString& n) { return dir.filePath(n); }
    bool identity(const QString& cn, const QString& base, QByteArray* p12, QByteArray* der) {
        if (!run({"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", path(base + ".key"), "-out", path(base + ".pem"), "-days", "30", "-subj", "/CN=" + cn})) return false;
        if (!run({"pkcs12", "-export", "-inkey", path(base + ".key"), "-in", path(base + ".pem"), "-out", path(base + ".p12"), "-passout", "pass:pw " + base})) return false;
        *p12 = readAll(path(base + ".p12"));
        return run({"x509", "-in", path(base + ".pem"), "-outform", "DER"}, der) && !der->isEmpty();
    }
private slots:
    void initTestCase() {
        QVERIFY(dir.isValid());
        secrets::setMemoryOnly(true);                            // never touch the real keyring
        QVERIFY(identity("Ada Tester", "a", &p12A, &derA));
        QVERIFY(identity("Bob Tester", "b", &p12B, &derB));
    }
    void importListRemove_FR_SIG_01() {
        Db db(path("one.db"));
        CertStore cs(db);
        QVERIFY(cs.certs().isEmpty());
        QString err; bool persisted = true;
        QString id = cs.import(p12A, "pw a", "", &err, &persisted);
        QVERIFY2(!id.isEmpty(), qPrintable(err));
        QVERIFY(!persisted);                                      // memory-only keyring says so
        auto r = cs.cert(id);
        QVERIFY(r);
        QCOMPARE(r->commonName, QString("Ada Tester"));
        QCOMPARE(r->name, QString("Ada Tester"));                 // an empty name defaults to the common name
        QVERIFY(r->selfSigned);
        QVERIFY(r->notAfter > QDateTime::currentDateTimeUtc());
        QVERIFY(r->fingerprint.contains(':'));
        QString id2 = cs.import(p12B, "pw b", "Work cert", &err);
        QVERIFY2(!id2.isEmpty(), qPrintable(err));
        QCOMPARE(cs.certs().size(), 2);
        QCOMPARE(cs.certs()[0].id, id);                           // creation order
        QCOMPARE(cs.cert(id2)->name, QString("Work cert"));
        cs.remove(id);
        QVERIFY(!cs.cert(id));
        QVERIFY(!cs.secret(id));                                   // the key leaves the keyring with the record
        QCOMPARE(cs.certs().size(), 1);
        QVERIFY(!cs.cert("no-such-id"));
        cs.remove("no-such-id");                                   // harmless
    }
    void importRejects_FR_SIG_01() {
        Db db(path("two.db"));
        CertStore cs(db);
        QString err;
        QVERIFY(cs.import(p12A, "wrong", "x", &err).isEmpty());
        QVERIFY(!err.isEmpty());
        QVERIFY(cs.import("not a p12", "", "x", &err).isEmpty());
        QVERIFY(cs.import({}, "", "x", &err).isEmpty());
        QVERIFY(cs.certs().isEmpty());                              // failures leave no record
        QVERIFY(!cs.import(p12A, "pw a", "first", &err).isEmpty());
        err.clear();
        QVERIFY(cs.import(p12A, "pw a", "again", &err).isEmpty());   // same certificate twice
        QVERIFY(!err.isEmpty());
        QCOMPARE(cs.certs().size(), 1);
    }
    void secretRoundTrip_FR_SIG_01() {
        Db db(path("three.db"));
        CertStore cs(db);
        QString id = cs.import(p12A, "pw a", "A", nullptr);
        QVERIFY(!id.isEmpty());
        auto s = cs.secret(id);
        QVERIFY(s);
        QCOMPARE(s->pkcs12, p12A);                                  // binary survives base64 + JSON
        QCOMPARE(s->password, QString("pw a"));
        // nothing secret in SQLite
        QSqlQuery q(db.handle());
        q.exec("SELECT * FROM signing_certs");
        while (q.next()) for (int i = 0; i < q.record().count(); ++i) {
            const QByteArray cell = q.value(i).toByteArray();
            QVERIFY(!cell.contains("pw a"));
            QVERIFY(!cell.contains(p12A.left(32).toBase64().left(24)));
        }
        QVERIFY(!cs.secret("missing"));
        secrets::store("folio-certificate", "broken", "{not json");   // a corrupt keyring entry is "no secret", not a crash
        QVERIFY(!cs.secret("broken"));
        secrets::store("folio-certificate", "other", "{\"x\":1}");
        QVERIFY(!cs.secret("other"));
    }
    void lastUsedAndPersistence_FR_SIG_05() {
        QString file = path("four.db"), id;
        {
            Db db(file); CertStore cs(db);
            QVERIFY(cs.lastUsed().isEmpty());
            id = cs.import(p12A, "pw a", "A", nullptr);
            cs.setLastUsed(id);
            cs.trust(derB, "");
        }
        Db db(file); CertStore cs(db);                              // reopened: tables are not recreated empty
        QCOMPARE(cs.lastUsed(), id);
        QCOMPARE(cs.certs().size(), 1);
        QCOMPARE(cs.trusted().size(), 1);
    }
    void trustList_FR_SIG_05() {
        Db db(path("five.db"));
        CertStore cs(db);
        QVERIFY(cs.trusted().isEmpty() && cs.trustedDer().isEmpty());
        cs.trust("garbage bytes");                                   // not a certificate: ignored
        cs.trust({});
        QVERIFY(cs.trusted().isEmpty());
        cs.trust(derA, "Zed CA");
        cs.trust(derB);
        const QString fpA = pades::certInfoFromDer(derA).fingerprint, fpB = pades::certInfoFromDer(derB).fingerprint;
        QVERIFY(!fpA.isEmpty() && fpA != fpB);
        QVERIFY(cs.isTrusted(fpA) && cs.isTrusted(fpB));
        QVERIFY(!cs.isTrusted("00:11"));
        auto t = cs.trusted();
        QCOMPARE(t.size(), 2);
        QCOMPARE(t[0].name, QString("Bob Tester"));                  // sorted by name; default is the common name
        QCOMPARE(t[1].name, QString("Zed CA"));
        cs.trust(derA, "Renamed");                                   // trusting again replaces, never duplicates
        QCOMPARE(cs.trusted().size(), 2);
        QVERIFY(cs.trustedDer().contains(derA) && cs.trustedDer().contains(derB));
        cs.untrust(fpA);
        QVERIFY(!cs.isTrusted(fpA));
        QCOMPARE(cs.trusted().size(), 1);
        cs.untrust("not there");
        QCOMPARE(cs.trusted().size(), 1);
        // a trusted certificate is independent of the signing-certificate list
        QVERIFY(cs.certs().isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestSignCerts)
#include "test_sign_certs.moc"
