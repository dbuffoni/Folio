// Local detection of fillable areas on flat pages (FR-FRM-07/15): ruled lines, empty boxes, comb rows, check squares,
// underscore/dot leaders, each paired with the nearest printed label. Page space (points, y down).
#pragma once
#include "core/pdfdoc.h"
#include <QImage>
#include <QRectF>
#include <QString>
#include <QVector>

namespace folio::fill {

enum class AreaKind { Text, Checkbox, Comb };
struct Area {
    int page = 0;
    QRectF rect;              // page space
    AreaKind kind = AreaKind::Text;
    QString label;
    int cells = 0;
    bool leader = false;      // run of dots/underscores in the text
    double lineY = -1;        // y of the printed line the text should stand on (-1 = none)
    double confidence = 0.8;
    double fontSize = 0;      // pt for the field made from this area (0 = automatic)
    double room = 0;          // tallest the box may grow without touching its neighbours (pt, 0 = unknown)
    QString id;               // p{page+1}-a{n}
};

/// Geometry gathered from the page: filled/stroked path bounds (page space).
QVector<QRectF> pagePaths(const PdfDoc& d, int page);
/// Pure detection over already extracted geometry (unit-testable without a document).
QVector<Area> detectAreas(int page, const QVector<QRectF>& paths, const QVector<TextLine>& lines);
/// A page that is only a picture: images, no vector boxes or lines, no form fields (a scan, with or without a recognised text layer).
bool isPictureOnly(const PdfDoc& d, int page);
/// Scans (FR-FRM-15): with only a recognised text layer to go on, a printed label that ends with a colon gets a box to its right,
/// up to the next word on the same row or the page margin. Lower confidence than ruled boxes.
QVector<Area> detectFromLabels(int page, const QVector<TextLine>& lines, const QSizeF& pageSize);
/// Scans: ruled lines and dotted leaders found on the rendered page picture (`gray` is 8-bit, `scale` px per point). Each run
/// becomes a text area on its whole length, labelled with the recognised text to its left (or just above). Page space.
QVector<Area> detectFromRaster(int page, const QImage& gray, double scale, const QVector<TextLine>& lines);
/// A text area standing on a printed line (page space; `line` has its left end, y and width): labelled from the recognised words before it
/// (or the line above), starting after them and staying below the text line above.
Area areaFromLine(int page, const QRectF& line, bool dotted, const QVector<TextLine>& lines);
/// Scans: gives every text area standing on a line the same height and a fixed font size, bottom edge on the line, so the fields made
/// from them look alike, do not overlap each other and do not climb into the text above (page space).
void uniformFieldHeight(QVector<Area>& areas, const QVector<TextLine>& lines);
/// Find with AI: a box the model drew is snapped to the local detector's line when that line is whole and sits where the model put it
/// (same row within 6 pt, about the same length, same start). Geometry comes from the local candidate, the label from the model.
/// Fragmented local pieces never catch a box: it stays as the model drew it. Returns true when it snapped.
bool snapToWholeCandidate(Area& modelArea, const QVector<Area>& local);
/// Flat pages: every text area that has no type size yet gets the same one, from the shortest box (fields from one page look alike).
void uniformFontSize(QVector<Area>& areas);
/// A label read by OCR with garbled words ("FIMmMa"): a word with capitals inside or letters mixed with digits is replaced by the closest
/// word the page prints elsewhere (`vocab`, edit distance up to 2), otherwise left as it is.
QString fixGarbledLabel(const QString& label, const QStringList& vocab);
/// Applies fixGarbledLabel to every area, with the words of the page's text as vocabulary.
void cleanLabels(QVector<Area>& areas, const QVector<TextLine>& lines);
/// Everything we can tell about a picture-only page: the raster lines first, the colon labels for what they did not cover.
QVector<Area> detectScan(const PdfDoc& d, int page, const QVector<TextLine>& lines);
/// Detection that found little, or only pieces (a crooked or uneven picture): worth offering the AI. Fewer than 3 areas; or 6 or more
/// with short median or many short ones (< 45 pt), half without a label, or an implausible crowd (> 25).
bool looksFragmented(const QVector<Area>& areas);
/// Why the local result is poor and the AI is worth proposing (cards 333 and 336 share this one decision, threshold "Balanced"):
/// a scan; fewer than 3 results; a fragmented or implausibly crowded result; or, for matched values, more than half with low confidence.
enum class AiReason { None, Scanned, Few, Fragmented, LowConfidence };
AiReason aiReasonForAreas(bool pictureOnly, const QVector<Area>& areas);
AiReason aiReasonForValues(bool pictureOnly, int rows, int lowConfidence);
/// Detect on one page of an open document. GUI thread; run it off the paint path (cache per generation).
QVector<Area> detectPage(const PdfDoc& d, int page);

} // namespace folio::fill
