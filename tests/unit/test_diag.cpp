// Diagnostics (card 321): the log never holds a key; a crash leaves a report with a backtrace and the last log lines. FR-AIF-02.
#include "core/diag.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
using namespace folio;

static QString readAll(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }

class TestDiag : public QObject {
    Q_OBJECT
private slots:
    void redactsKeys_FR_AIF_02() {
        QVERIFY(!diag::redact("Authorization: Bearer abcdef123456").contains("abcdef123456"));
        QVERIFY(!diag::redact("key sk-or-v1-0123456789abcdef used").contains("0123456789abcdef"));
        QVERIFY(!diag::redact("api_key=hunter2hunter2&x=1").contains("hunter2"));
        diag::addSecret("plain-secret-value");
        QVERIFY(!diag::redact("the value is plain-secret-value here").contains("plain-secret-value"));
        QCOMPARE(diag::redact("nothing to hide here"), QString("nothing to hide here"));
    }
    void logFileHoldsLinesButNoKey_FR_AIF_02() {
        QTemporaryDir dir;
        qputenv("FOLIO_DATA_DIR", dir.path().toUtf8());
        diag::init("0.0-test");
        diag::addSecret("sk-or-v1-supersecretkey0001");
        diag::log("ai-test", "request with sk-or-v1-supersecretkey0001 and Bearer sk-or-v1-supersecretkey0001");
        qWarning("qt message mentioning sk-or-v1-supersecretkey0001");
        const QString text = readAll(diag::logDir() + "/folio.log");
        QVERIFY(text.contains("ai-test"));
        QVERIFY(text.contains("qt message mentioning"));
        QVERIFY(text.contains("TLS:"));                                  // start-up line explains the TLS set-up
        QVERIFY(!text.contains("supersecretkey0001"));
    }
    void crashLeavesReport_FR_AIF_02() {
        QTemporaryDir dir;
        const pid_t pid = ::fork();
        QVERIFY(pid >= 0);
        if (pid == 0) {                                                  // child: start diagnostics, then die of a SIGSEGV
            qputenv("FOLIO_DATA_DIR", dir.path().toUtf8());
            diag::init("0.0-test");
            diag::log("ai-test", "worker started");
            ::raise(SIGSEGV);
            ::_exit(0);
        }
        int status = 0;
        QCOMPARE(::waitpid(pid, &status, 0), pid);
        QVERIFY(WIFSIGNALED(status));
        QCOMPARE(WTERMSIG(status), int(SIGSEGV));                        // the process still dies the usual way
        const QStringList reports = QDir(dir.path() + "/logs").entryList({"crash-*.log"});
        QCOMPARE(reports.size(), 1);
        const QString text = readAll(dir.path() + "/logs/" + reports[0]);
        QVERIFY(text.contains("signal: 11"));
        QVERIFY(text.contains("backtrace"));
        QVERIFY(text.contains("worker started"));                        // last log lines are in the report
        QVERIFY(text.contains("Folio 0.0-test"));
    }
};
QTEST_GUILESS_MAIN(TestDiag)
#include "test_diag.moc"
