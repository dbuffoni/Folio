#include "core/opt_ocr.h"
#include "core/edit_content.h"
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#ifdef FOLIO_HAVE_TESSERACT
#include <leptonica/allheaders.h>
#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>
#endif

namespace folio::opt {

#ifdef FOLIO_HAVE_TESSERACT
static QString tessdataDir() {
    const QByteArray env = qgetenv("TESSDATA_PREFIX");
    QStringList cands;
    if (!env.isEmpty()) cands << QString::fromLocal8Bit(env) << QString::fromLocal8Bit(env) + "/tessdata";
    cands << "/usr/share/tesseract-ocr/5/tessdata" << "/usr/share/tesseract-ocr/4.00/tessdata" << "/usr/share/tessdata" << "/usr/local/share/tessdata";
    for (const QString& c : cands) if (QFileInfo(c + "/eng.traineddata").exists() || !QDir(c).entryList({"*.traineddata"}).isEmpty()) return c;
    return {};
}
QStringList ocrLanguages() {
    QStringList l;
    const QString d = tessdataDir();
    if (d.isEmpty()) return l;
    for (const QString& f : QDir(d).entryList({"*.traineddata"})) { QString n = f.left(f.size() - 12); if (n != "osd") l << n; }
    l.sort();
    return l;
}
bool ocrAvailable() { return !ocrLanguages().isEmpty(); }

QVector<OcrWord> recognizeImage(const QImage& src, double dpi, const QStringList& langs, QString* error) {
    QVector<OcrWord> out;
    const QString dir = tessdataDir();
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
bool ocrAvailable() { return false; }
QVector<OcrWord> recognizeImage(const QImage&, double, const QStringList&, QString* error) { if (error) *error = QObject::tr("OCR is not available in this build."); return {}; }
#endif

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
    d.edit(QObject::tr("Recognise text (OCR)"), [&] {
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

} // namespace folio::opt
