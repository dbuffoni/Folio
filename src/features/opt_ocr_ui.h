// OCR (FR-OCR-01..06, 09): dialog, progress and the "this page is a scan" banner (qml/app/AppOcrDialog.qml, AppOcrBanner.qml).
#pragma once
#include "core/opt_ocr.h"
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace folio {
class DocumentPage;
class MainWindow;
namespace opt {
void showOcr(MainWindow& w);
/// Recognise `pages` in a worker thread (progress + cancel), then write the text layer as one undo step.
/// `quality` (optional) gets how good the reading was: few words or low confidence makes "Read text with AI" worth offering (card 281).
bool runOcr(MainWindow& w, DocumentPage* page, const QList<int>& pages, const QStringList& langs, int dpi, OcrQuality* quality = nullptr);
/// The languages Folio reads with when nobody chose: English and Italian when installed, else the first installed one.
QStringList defaultOcrLanguages();

} // namespace opt
} // namespace folio
