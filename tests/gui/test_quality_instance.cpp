// Single-instance forwarding and the packaging selftest, without a display server.
#include "testpdf.h"
#include "ui/singleinstance.h"
#include <QCoreApplication>
#include <QProcess>
#include <QSignalSpy>
#include <QThread>
#include <atomic>
#include <QtTest>
using namespace folio;

class TestQualityInstance : public QObject {
    Q_OBJECT
private slots:
    void secondLaunchForwardsFiles() {
        const QString key = QStringLiteral("t%1").arg(QCoreApplication::applicationPid());
        SingleInstance first(key);
        QVERIFY(first.listen());
        QSignalSpy spy(&first, &SingleInstance::openRequested);

        SingleInstance second(key);
        QVERIFY(!second.listen());                    // a running instance exists
        QStringList files{QStringLiteral("/tmp/a b.pdf"), QStringLiteral("/tmp/ü.pdf")};
        // forward() blocks until the primary acknowledges (like the second process does); the primary needs this
        // thread's event loop, so the sender runs in a worker thread
        std::atomic<int> r1{-1}, r2{-1};
        QThread* t1 = QThread::create([&] { r1 = second.forward(files, 3000) ? 1 : 0; });
        t1->start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
        QCOMPARE(spy.at(0).at(0).toStringList(), files);
        QTRY_VERIFY_WITH_TIMEOUT(r1.load() >= 0, 5000);
        QCOMPARE(r1.load(), 1);
        t1->wait(); delete t1;

        // an empty list is a plain "raise the window" request
        QThread* t2 = QThread::create([&] { r2 = second.forward({}, 3000) ? 1 : 0; });
        t2->start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(r2.load() >= 0, 5000);
        t2->wait(); delete t2;
        QVERIFY(spy.at(1).at(0).toStringList().isEmpty());
    }

    void differentKeysAreIndependent() {
        const QString k = QStringLiteral("i%1").arg(QCoreApplication::applicationPid());
        SingleInstance a(k + "a"), b(k + "b");
        QVERIFY(a.listen());
        QVERIFY(b.listen());
        QVERIFY(a.serverName() != b.serverName());
    }

    void staleSocketIsReplaced() {
        const QString key = QStringLiteral("s%1").arg(QCoreApplication::applicationPid());
        {
            SingleInstance gone(key);
            QVERIFY(gone.listen());
        }
        SingleInstance again(key);
        QVERIFY(again.listen());
    }

    void forwardWithoutServerFails() {
        SingleInstance nobody(QStringLiteral("none%1").arg(QCoreApplication::applicationPid()));
        QVERIFY(!nobody.forward({QStringLiteral("/x.pdf")}, 200));
    }

    // the hidden --selftest mode used by packaging/smoke.sh works in this build
    void selftestMode() {
        const QString bin = QCoreApplication::applicationDirPath() + QStringLiteral("/folio");
        if (!QFileInfo::exists(bin)) QSKIP("folio binary not next to the test");
        const QString pdf = testpdf::writeTemp(testpdf::simple(3, 5), QStringLiteral("selftest.pdf"));
        QProcess pr;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("QT_QPA_PLATFORM", "offscreen");
        if (env.value("FOLIO_DATA_DIR").isEmpty()) env.insert("FOLIO_DATA_DIR", "/tmp/folio-quality-data");
        pr.setProcessEnvironment(env);
        pr.start(bin, {QStringLiteral("--selftest"), pdf});
        QVERIFY(pr.waitForFinished(60000));
        const QString out = QString::fromLocal8Bit(pr.readAllStandardOutput());
        QCOMPARE(pr.exitCode(), 0);
        QVERIFY2(out.contains("SELFTEST OK"), qPrintable(out));
        pr.start(bin, {QStringLiteral("--selftest"), QStringLiteral("/nonexistent.pdf")});
        QVERIFY(pr.waitForFinished(60000));
        QVERIFY(pr.exitCode() != 0);
    }
};
QTEST_MAIN(TestQualityInstance)
#include "test_quality_instance.moc"
