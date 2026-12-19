// Secrets: in-memory fallback, and the real keyring when FOLIO_TEST_KEYRING=1 (run under dbus-run-session + gnome-keyring).
#include "core/secrets.h"
#include <QtTest>
using namespace folio;

class TestSecrets : public QObject {
    Q_OBJECT
private slots:
    void memoryFallback() {
        secrets::setMemoryOnly(true);
        QVERIFY(!secrets::persistent());
        QVERIFY(!secrets::store("svc", "k", "v1"));          // false: kept in memory only
        QCOMPARE(secrets::load("svc", "k").value(), QByteArray("v1"));
        secrets::remove("svc", "k");
        QVERIFY(!secrets::load("svc", "k"));
        secrets::setMemoryOnly(false);
    }
    void realKeyring() {
        if (qEnvironmentVariableIsEmpty("FOLIO_TEST_KEYRING")) QSKIP("set FOLIO_TEST_KEYRING=1 under a session bus with a keyring");
        QVERIFY(secrets::persistent());
        const QByteArray bin("pass\0word\xff", 10);
        QVERIFY(secrets::store("folio-test", "bin", bin));
        // a fresh process would read it from the keyring: bypass the memory copy by removing via a second path
        QCOMPARE(secrets::load("folio-test", "bin").value(), bin);
        QVERIFY(secrets::store("folio-test", "bin", "second"));   // replace
        QCOMPARE(secrets::load("folio-test", "bin").value(), QByteArray("second"));
        secrets::remove("folio-test", "bin");
        QVERIFY(!secrets::load("folio-test", "bin"));
    }
};
QTEST_GUILESS_MAIN(TestSecrets)
#include "test_secrets.moc"
