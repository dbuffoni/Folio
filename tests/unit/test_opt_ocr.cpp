// FR-OCR-02: language data is found in the user folder, TESSDATA_PREFIX and the bundled folder, and combined in one run.
#include "core/opt_ocr.h"
#include "testpdf.h"
#include <QGuiApplication>
#include <memory>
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
    // card 310: the OCR dialog preselects the language the page is written in
    void detectsThePageLanguage_FR_OCR_02() {
#ifndef FOLIO_HAVE_TESSERACT
        QSKIP("built without Tesseract");
#else
        const QStringList have = ocrLanguages();
        if (!have.contains("eng") || !have.contains("ita")) QSKIP("needs eng and ita language data");
        auto page = [](const QStringList& lines, const char* name) {
            testpdf::PageSpec ps; ps.lines = lines;
            QString err; bool needPw = false;
            return std::unique_ptr<folio::PdfDoc>(folio::PdfDoc::open(testpdf::writeTemp(testpdf::build({ps}), name), {}, &err, &needPw));
        };
        auto it = page({"Il presente modulo deve essere compilato con attenzione", "e consegnato entro la fine del mese presso la segreteria",
                        "Cognome e nome dello studente della scuola", "Luogo e data di nascita della persona"}, "ocr-ita.pdf");
        auto en = page({"This form must be completed with care and handed in", "before the end of the month at the front office",
                        "Surname and first name of the student at school", "Place and date of birth of the person"}, "ocr-eng.pdf");
        QVERIFY(it && en);
        QCOMPARE(detectLanguage(*it, 0, have), QString("ita"));
        QCOMPARE(detectLanguage(*en, 0, have), QString("eng"));
        QCOMPARE(detectLanguage(*it, 5, have), QString());                        // no such page: no opinion
#endif
    }
};
QTEST_MAIN(TestOptOcr)
#include "test_opt_ocr.moc"
