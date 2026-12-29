// OCR (FR-OCR-01..06, 09): Tesseract recognition and an invisible text layer. No widgets.
#pragma once
#include "core/pdfdoc.h"
#include <QImage>
#include <QMap>
#include <QStringList>
#include <atomic>
#include <functional>

namespace folio::opt {

struct OcrWord { QString text; QRectF box; float confidence = 0; };   // page space (points, y down)
using OcrResult = QMap<int, QVector<OcrWord>>;

/// True when this build links Tesseract and at least one language file is installed.
bool ocrAvailable();
/// Folder where the user can add *.traineddata files for more languages (searched in addition to the bundled and system data).
QString userTessdataDir();
/// Installed language codes (e.g. "eng", "ita"), without "osd".
QStringList ocrLanguages();
/// Recognise one image; `dpi` maps pixels to points. Thread-safe (own engine per call).
QVector<OcrWord> recognizeImage(const QImage& img, double dpi, const QStringList& langs, QString* error);
/// Guess which of the installed languages the page is written in: a quick low-resolution pass per language, scored by the
/// confidence of the words it reads. Returns an empty string when nothing readable was found. Run it off the GUI thread.
QString detectLanguage(const PdfDoc& d, int page, const QStringList& installed);
/// Recognise pages in the calling (worker) thread. progress(done,total); returns early when cancel is set.
OcrResult recognizePages(const PdfDoc& d, const QList<int>& pages, const QStringList& langs, int dpi, const std::function<void(int, int)>& progress,
                         const std::atomic<bool>* cancel, QString* error);
/// Words of a transcribed line (card 281): the line's box is shared out between its words by their length, so each word gets a box
/// on the line. Used for the text a vision model read from the page picture.
QVector<OcrWord> wordsFromLine(const QString& text, const QRectF& box, float confidence = 70);
/// How good a recognition was (card 342/281): few words or low average confidence makes "Read text with AI" worth offering.
struct OcrQuality { int words = 0; double meanConfidence = 0; bool poor() const { return words < 15 || meanConfidence < 60; } };
OcrQuality qualityOf(const QVector<OcrWord>& words);
/// Write the words as invisible text (render mode 3) over the pages. One undo step.
void addTextLayer(PdfDoc& d, const OcrResult& r);

} // namespace folio::opt
