// Home thumbnails (card 321): never parse a file that is still being written, never two renders at once. FR-AIF-02.
#include "core/app_thumbs.h"
#include "testpdf.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <thread>
#include <vector>
using namespace folio;

class TestThumbs : public QObject {
    Q_OBJECT
    static QString write(const QString& path, const QByteArray& data) { QFile f(path); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(data); return path; }
private slots:
    void rendersAndCaches_FR_AIF_02() {
        QTemporaryDir d;
        const QString p = write(d.filePath("a.pdf"), testpdf::simple(2));
        const QImage a = thumbs::firstPage(p, d.filePath("cache"), 96);
        QVERIFY(!a.isNull());
        QCOMPARE(QDir(d.filePath("cache")).entryList({"*.png"}).size(), 1);
        QVERIFY(QDir(d.filePath("cache")).entryList({"*.tmp*"}).isEmpty());
        QVERIFY(!thumbs::firstPage(p, d.filePath("cache"), 96).isNull());   // from the cache
    }
    void unfinishedFileGetsNoThumbnail_FR_AIF_02() {
        QTemporaryDir d;
        const QByteArray full = testpdf::simple(3);
        const QString p = write(d.filePath("half.pdf"), full.left(full.size() / 2));
        QVERIFY(thumbs::firstPage(p, d.filePath("cache"), 96).isNull());
        QVERIFY(QDir(d.filePath("cache")).entryList({"*.png"}).isEmpty());   // and nothing cached under that name
        write(p, full);                                                      // finished: now it works
        QVERIFY(!thumbs::firstPage(p, d.filePath("cache"), 96).isNull());
    }
    void concurrentRequestsWhileFileIsRewritten_FR_AIF_02() {
        QTemporaryDir d;
        QStringList files;
        for (int i = 0; i < 6; ++i) files << write(d.filePath(QString("f%1.pdf").arg(i)), testpdf::simple(3 + i, 60));
        std::atomic<bool> stop{false};
        std::atomic<int> done{0};
        std::vector<std::thread> pool;
        pool.emplace_back([&] {                                              // a save that rewrites the file in place, again and again
            int k = 0;
            while (!stop) { const QByteArray b = testpdf::simple(3 + (k++ % 5), 60); for (const QString& f : files) write(f, b); }
        });
        for (int t = 0; t < 4; ++t) pool.emplace_back([&, t] {
            int k = t;
            while (!stop) { thumbs::firstPage(files[k++ % files.size()], d.filePath("c" + QString::number(t)), 96); ++done; }
        });
        QTest::qWait(3000);
        stop = true;
        for (auto& th : pool) th.join();
        QVERIFY(done > 0);                                                   // reaching this line means no crash
    }
};
QTEST_GUILESS_MAIN(TestThumbs)
#include "test_thumbs.moc"
