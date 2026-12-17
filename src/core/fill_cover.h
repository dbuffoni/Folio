// "Cover & type" for flat forms (FR-FRM-06/07): text boxes as FreeText annotations other viewers can still edit,
// auto-sized to the clicked line or detected area; check/cross marks are stamps (sign_place).
#pragma once
#include "core/fill_detect.h"
#include "core/pdfdoc.h"
#include <QColor>

namespace folio::fill {

struct CoverStyle { double fontSize = 11; QColor color = QColor(17, 17, 17); };
struct BoxChoice { QRectF rect; double fontSize = 11; int areaIndex = -1; };

/// Box for typing at page-space point `p`: snaps to a detected area under the point, else to the text line height, else a default.
BoxChoice boxAt(const QPointF& p, const QVector<Area>& areas, const QVector<TextLine>& lines, const CoverStyle& style = {});
/// Font size that makes `text` fit the width of an area (never above `wanted`, never below 6 pt).
double fitFontSize(const QString& text, double width, double wanted);
/// Rect grown downwards to hold the wrapped lines of `text`.
QRectF growToText(const QRectF& rect, const QString& text, double fontSize);
/// Add the text as a FreeText annotation (one undo step). Returns the annotation's object number.
qint64 addCoverText(PdfDoc& d, int page, const QRectF& rect, const QString& text, const CoverStyle& style);

struct CoverAdd { int page = 0; QRectF rect; QString text; CoverStyle style; };
/// Several cover texts as ONE undo step (auto-fill of flat forms).
QList<qint64> addCoverTexts(PdfDoc& d, const QList<CoverAdd>& items, const QString& label);

struct CoverItem { qint64 id = 0; QRectF rect; QString text; };
QVector<CoverItem> coverTexts(const PdfDoc& d, int page);
/// Update text / rect of an existing cover text annotation (one undo step).
void updateCoverText(PdfDoc& d, int page, qint64 id, const QString& text, const QRectF& rect, const CoverStyle& style);
void deleteAnnotation(PdfDoc& d, int page, qint64 id);

} // namespace folio::fill
