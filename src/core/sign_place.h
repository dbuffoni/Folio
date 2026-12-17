// Writing signatures, initials and stamps into a PDF as Stamp annotations whose appearance streams every viewer renders.
#pragma once
#include "core/pdfdoc.h"
#include "core/sign_art.h"
#include <QDate>
#include <QList>
#include <QRectF>

namespace folio::sign {

struct Place {
    int page = 0;
    QRectF rect;               // page space, the UNROTATED box of the artwork
    double rotation = 0;       // degrees clockwise (as seen on screen) around the rect centre
};

enum class DateFormat { Iso, Dmy, Mdy, Long };
QString dateText(const QDate& d, DateFormat f);

/// Median text size of a page (points), the reference for default stamp sizes (FR-STM-05); fallback 12.
double predominantTextSize(const PdfDoc& d, int page);
enum class Kind { Signature, Initials, Date, Stamp };
/// Default height in points of an item of `kind`: scales with the page's text size and the user percentage (100 = 12 pt body).
double defaultHeight(Kind k, double bodySize, double percent = 100);
/// Rect of `art` with `height`, centred on `at` and kept inside the page.
QRectF rectAround(const QSizeF& art, double height, const QPointF& at, const QSizeF& page);
/// "1,3,5-7" -> sorted zero-based page list (ignores out-of-range; empty on syntax error).
QList<int> parsePageList(const QString& text, int pageCount);

/// Add one Stamp annotation (one undo step). Returns the annotation's object number.
qint64 placeStamp(PdfDoc& d, const Art& art, const Place& p, const QString& name, const QString& contents, const QString& undoLabel);
/// Several placements (apply to many pages) as ONE undo step.
QList<qint64> placeStamps(PdfDoc& d, const Art& art, const QList<Place>& places, const QString& name, const QString& contents, const QString& undoLabel);

/// Info about a stamp annotation this module wrote (or any Stamp annotation): used by tests and "select placed".
struct StampInfo { qint64 id = 0; int page = 0; QRectF rect; QString name, contents; };
QList<StampInfo> stampsOnPage(const PdfDoc& d, int page);

} // namespace folio::sign
