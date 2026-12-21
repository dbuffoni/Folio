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
/// Puts every area that stands on a printed line on its line: its bottom 1 pt under the line, a common height (up to 12.5 pt), never climbing
/// into the area above it nor into the printed text above. Areas without a line are left alone.
void tidyAreas(QVector<Area>& areas);
/// Everything we can tell about a picture-only page: the raster lines first, the colon labels for what they did not cover.
QVector<Area> detectScan(const PdfDoc& d, int page, const QVector<TextLine>& lines);
/// Detect on one page of an open document. GUI thread; run it off the paint path (cache per generation).
QVector<Area> detectPage(const PdfDoc& d, int page);

} // namespace folio::fill
