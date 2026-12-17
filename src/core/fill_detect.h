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
/// Detect on one page of an open document. GUI thread; run it off the paint path (cache per generation).
QVector<Area> detectPage(const PdfDoc& d, int page);

} // namespace folio::fill
