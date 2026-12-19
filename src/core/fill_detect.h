// Local detection of fillable areas on flat pages (FR-FRM-07/15): ruled lines, empty boxes, comb rows, check squares,
// underscore/dot leaders, each paired with the nearest printed label. Page space (points, y down).
#pragma once
#include "core/pdfdoc.h"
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
/// Detect on one page of an open document. GUI thread; run it off the paint path (cache per generation).
QVector<Area> detectPage(const PdfDoc& d, int page);

} // namespace folio::fill
