// FR-OCR-02: language data is found in the user folder, TESSDATA_PREFIX and the bundled folder, and combined in one run.
#include "core/opt_ocr.h"
#include <QGuiApplication>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>
using namespace folio::opt;

class TestOptOcr : public QObject {
    Q_OBJECT
    static void touch(const QString& path) { QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
private slots:
    void languagesFromAllFolders_FR_OCR_02() {
#ifndef FOLIO_HAVE_TESSERACT
        QSKIP("built without Tesseract");
#else
        QTemporaryDir data, prefix;
        touch(data.filePath("tessdata/deu.traineddata"));
        touch(prefix.filePath("fra.traineddata"));
        qputenv("FOLIO_DATA_DIR", data.path().toLocal8Bit());
        qputenv("TESSDATA_PREFIX", prefix.path().toLocal8Bit());
        const QStringList l = ocrLanguages();
        QVERIFY2(l.contains("deu") && l.contains("fra"), qPrintable(l.join(",")));
        QCOMPARE(userTessdataDir(), data.filePath("tessdata"));
        QVERIFY(ocrAvailable());
        qunsetenv("FOLIO_DATA_DIR"); qunsetenv("TESSDATA_PREFIX");
#endif
    }
    void recognisesTextAcrossFolders_FR_OCR_02() {
#ifndef FOLIO_HAVE_TESSERACT
        QSKIP("built without Tesseract");
#else
        if (!ocrLanguages().contains("eng")) QSKIP("no eng.traineddata on this machine");
        QTemporaryDir data;
        // a user folder with only a fake extra language must not hide the system English data
        { QDir().mkpath(data.filePath("tessdata")); QFile f(data.filePath("tessdata/zzz.traineddata")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        qputenv("FOLIO_DATA_DIR", data.path().toLocal8Bit());
        QImage img(900, 160, QImage::Format_RGB32); img.fill(Qt::white);
        { QPainter p(&img); p.setPen(Qt::black); QFont f("DejaVu Sans", 48); p.setFont(f); p.drawText(QRect(0, 0, 900, 160), Qt::AlignCenter, "Folio scanned text"); }
        QString err;
        const auto words = recognizeImage(img, 300, {"eng"}, &err);
        qunsetenv("FOLIO_DATA_DIR");
        QVERIFY2(!words.isEmpty(), qPrintable(err));
        QString all; for (const auto& w : words) all += w.text + " ";
        QVERIFY2(all.contains("Folio", Qt::CaseInsensitive), qPrintable(all));
#endif
    }
};
QTEST_MAIN(TestOptOcr)
#include "test_opt_ocr.moc"
