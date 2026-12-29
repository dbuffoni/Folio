#include "core/opt_ocr.h"
#include <QRegularExpression>
#include "core/edit_content.h"
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QFileInfo>
#include <algorithm>
#ifdef FOLIO_HAVE_TESSERACT
#include <leptonica/allheaders.h>
#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>
#endif

namespace folio::opt {

#ifdef FOLIO_HAVE_TESSERACT
static QString userDataDir() {
    const QByteArray env = qgetenv("FOLIO_DATA_DIR");
    return (env.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : QString::fromLocal8Bit(env)) + "/tessdata";
}
QString userTessdataDir() { return userDataDir(); }
/// Every directory that may hold *.traineddata: TESSDATA_PREFIX, languages the user added, the data bundled next to the
/// binary (AppImage: usr/share/tessdata) and the system locations.
static QStringList tessdataDirs() {
    const QByteArray env = qgetenv("TESSDATA_PREFIX");
    QStringList cands;
    if (!env.isEmpty()) cands << QString::fromLocal8Bit(env) << QString::fromLocal8Bit(env) + "/tessdata";
    cands << userDataDir();
    if (QCoreApplication::instance()) cands << QCoreApplication::applicationDirPath() + "/../share/tessdata";
    cands << "/usr/share/tesseract-ocr/5/tessdata" << "/usr/share/tesseract-ocr/4.00/tessdata" << "/usr/share/tessdata" << "/usr/local/share/tessdata";
    QStringList out;
    for (const QString& c : cands) if (!QDir(c).entryList({"*.traineddata"}).isEmpty() && !out.contains(QDir::cleanPath(c))) out << QDir::cleanPath(c);
    return out;
}
QStringList ocrLanguages() {
    QStringList l;
    for (const QString& d : tessdataDirs())
        for (const QString& f : QDir(d).entryList({"*.traineddata"})) { QString n = f.left(f.size() - 12); if (n != "osd" && !l.contains(n)) l << n; }
    l.sort();
    return l;
}
/// A directory holding all `langs` (tesseract reads from a single folder): an existing one, or a cache folder of links.
static QString tessdataFor(const QStringList& langs) {
    const QStringList dirs = tessdataDirs();
    for (const QString& d : dirs) {
        bool all = true;
        for (const QString& l : langs) all = all && QFileInfo::exists(d + "/" + l + ".traineddata");
        if (all) return d;
    }
    const QString merged = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/tessdata-merged";
    QDir().mkpath(merged);
    for (const QString& l : langs.toList() + QStringList{"osd"})
        for (const QString& d : dirs) {
            const QString src = d + "/" + l + ".traineddata", dst = merged + "/" + l + ".traineddata";
            if (!QFileInfo::exists(src)) continue;
            QFile::remove(dst);
            QFile::link(src, dst);
            break;
        }
    return merged;
}
bool ocrAvailable() { return !ocrLanguages().isEmpty(); }

QVector<OcrWord> recognizeImage(const QImage& src, double dpi, const QStringList& langs, QString* error) {
    QVector<OcrWord> out;
    const QString dir = langs.isEmpty() ? QString() : tessdataFor(langs);
    if (dir.isEmpty() || langs.isEmpty()) { if (error) *error = QObject::tr("No OCR language data is installed."); return out; }
    tesseract::TessBaseAPI api;
    if (api.Init(dir.toLocal8Bit().constData(), langs.join('+').toLatin1().constData())) { if (error) *error = QObject::tr("The OCR engine could not start."); return out; }
    QImage g = src.convertToFormat(QImage::Format_Grayscale8);
    api.SetImage(g.constBits(), g.width(), g.height(), 1, int(g.bytesPerLine()));
    api.SetSourceResolution(int(dpi));
    if (api.Recognize(nullptr) != 0) { if (error) *error = QObject::tr("Recognition failed."); return out; }
    const double k = 72.0 / dpi;
    std::unique_ptr<tesseract::ResultIterator> it(api.GetIterator());
    if (it) do {
        std::unique_ptr<char[]> t(it->GetUTF8Text(tesseract::RIL_WORD));
        if (!t) continue;
        QString s = QString::fromUtf8(t.get()).trimmed();
        if (s.isEmpty()) continue;
        int x0, y0, x1, y1;
        if (!it->BoundingBox(tesseract::RIL_WORD, &x0, &y0, &x1, &y1)) continue;
        out.push_back({s, QRectF(x0 * k, y0 * k, (x1 - x0) * k, (y1 - y0) * k), it->Confidence(tesseract::RIL_WORD)});
    } while (it->Next(tesseract::RIL_WORD));
    return out;
}
#else
QStringList ocrLanguages() { return {}; }
QString userTessdataDir() { return {}; }
bool ocrAvailable() { return false; }
QVector<OcrWord> recognizeImage(const QImage&, double, const QStringList&, QString* error) { if (error) *error = QObject::tr("OCR is not available in this build."); return {}; }
#endif

QString detectLanguage(const PdfDoc& d, int page, const QStringList& installed) {
    if (installed.isEmpty() || page < 0 || page >= d.pageCount()) return {};
    constexpr double kDpi = 110;
    RenderOptions ro; ro.scale = kDpi / 72.0; ro.annotations = false;
    const QImage img = d.render(page, ro);
    QString best; double bestScore = 0;
    int tried = 0;
    for (const QString& l : installed) {
        if (++tried > 8) break;                                  // keep the pass quick when many languages are installed
        QString e;
        double score = 0;
        for (const OcrWord& w : recognizeImage(img, kDpi, {l}, &e))
            if (w.text.size() >= 3 && w.confidence >= 40) score += w.confidence / 100.0;
        if (score > bestScore) { bestScore = score; best = l; }
    }
    return bestScore >= 3.0 ? best : QString();                  // fewer than a few readable words: no opinion
}

OcrResult recognizePages(const PdfDoc& d, const QList<int>& pages, const QStringList& langs, int dpi, const std::function<void(int, int)>& progress,
                         const std::atomic<bool>* cancel, QString* error) {
    OcrResult res;
    int done = 0;
    for (int p : pages) {
        if (cancel && cancel->load()) break;
        RenderOptions ro; ro.scale = dpi / 72.0; ro.annotations = false;
        QImage img = d.render(p, ro);
        QString e;
        res[p] = recognizeImage(img, dpi, langs, &e);
        if (!e.isEmpty()) { if (error) *error = e; break; }
        if (progress) progress(++done, pages.size());
    }
    return res;
}

void addTextLayer(PdfDoc& d, const OcrResult& r) {
    using namespace edit;
    QList<int> touched = r.keys();
    d.edit(QObject::tr("Read text (OCR)"), [&] {
        FontCache fc(d);
        FontSpec spec;
        for (auto it = r.begin(); it != r.end(); ++it) {
            const int page = it.key();
            if (it->isEmpty()) continue;
            pdf_obj* fo = fc.pdfFont(spec);
            QByteArray nm = addResource(d, page, "Font", "FolioOcr", fo);
            QByteArray ops = matrixOps(upFrame(d, page)) + "\nBT\n3 Tr\n";
            for (const OcrWord& w : *it) {
                const double size = std::max(1.0, w.box.height() * 0.85);
                const double adv = fc.advance(spec, w.text, size);
                if (adv <= 0) continue;
                const double tz = std::clamp(w.box.width() / adv * 100.0, 10.0, 1000.0);
                QPointF o = toUp(d, page, QPointF(w.box.left(), w.box.bottom() - w.box.height() * 0.2));
                ops += "/" + nm + ' ' + fmt(size) + " Tf " + fmt(tz) + " Tz 1 0 0 1 " + fmt(o.x()) + ' ' + fmt(o.y()) + " Tm " + fc.encode(spec, w.text) + " Tj\n";
            }
            ops += "ET";
            appendContent(d, page, ops);
        }
    }, touched);
}

QVector<OcrWord> wordsFromLine(const QString& text, const QRectF& box, float confidence) {
    QVector<OcrWord> out;
    const QStringList words = text.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    int total = 0;
    for (const QString& w : words) total += w.size() + 1;
    if (words.isEmpty() || total <= 0 || box.isEmpty()) return out;
    double x = box.left();
    const double per = box.width() / total;
    for (const QString& w : words) {
        const double wd = per * w.size();
        OcrWord o; o.text = w; o.box = QRectF(x, box.top(), wd, box.height()); o.confidence = confidence;
        out << o;
        x += per * (w.size() + 1);
    }
    return out;
}

OcrQuality qualityOf(const QVector<OcrWord>& words) {
    OcrQuality q; q.words = int(words.size());
    double sum = 0; for (const auto& w : words) sum += w.confidence;
    q.meanConfidence = words.isEmpty() ? 0 : sum / words.size();
    return q;
}

} // namespace folio::opt
