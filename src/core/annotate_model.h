// Annotation model and services (FR-ANN-01..11). No widgets in here.
//
// An annotation is described by a `Spec` (plain data, page space: points, origin top-left, y down, rotation applied).
// list() reads specs from a page, add()/update()/remove() change the document through PdfDoc::edit (one undo step per
// call). Specs serialise to JSON for the clipboard (copy/paste across tabs). Annotation objects are identified by
// their PDF object number (`objNum`), which survives edits and z-order changes but not undo (callers re-list).
#pragma once
#include "core/pdfdoc.h"
#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QPolygonF>
#include <QString>
#include <QTransform>
#include <QVector>

namespace folio::annot {

enum class Type {
    Highlight, Underline, StrikeOut, Squiggly, Text, FreeText, Square, Circle, Line, PolyLine, Polygon, Ink, Link, Stamp, Other
};
enum class Dash { Solid, Dashed, Dotted };
enum class ZOrder { ToFront, Forward, Backward, ToBack };
enum class Align { Left, HCenter, Right, Top, VCenter, Bottom, DistributeH, DistributeV };

bool isMarkup(Type t);                           // text markup (quad based)
bool isShape(Type t);                            // square circle line polyline polygon
const char* typeKey(Type t);                     // stable english key ("highlight", "freetext", ...)
Type typeFromKey(const QString& k);

struct Spec {
    Type type = Type::Other;
    int page = -1;
    int objNum = 0;                              // 0 = not yet in a document
    QString subtype;                             // raw PDF /Subtype for Type::Other
    QRectF rect;                                 // bounds, page space
    QVector<QPolygonF> quads;                    // markup: 4 corners per quad
    QVector<QPointF> points;                     // Line: 2, PolyLine/Polygon: vertices
    QVector<QVector<QPointF>> strokes;           // Ink
    QColor color = QColor(255, 213, 74);         // stroke / markup / text colour
    QColor fill;                                 // invalid = none (shape interior, free text background)
    double opacity = 1.0;
    double width = 1.0;                          // border / stroke width in points
    Dash dash = Dash::Solid;
    int lineStart = 0, lineEnd = 0;              // PDF line ending styles (0 none, 4 open arrow, 5 closed arrow ...)
    QString contents, author, name;
    QDateTime modified, created;
    QString icon = QStringLiteral("Comment");    // sticky note icon
    QString font = QStringLiteral("Helvetica");  // free text family: Helvetica Times Courier Liberation Sans/Serif/Mono
    bool bold = false, italic = false;
    double fontSize = 12;
    int align = 0;                               // 0 left 1 centre 2 right
    bool border = false;                         // free text border
    QString uri;                                 // Link
    int destPage = -1;                           // Link: 0-based page, or -1 for URI links
    bool locked = false;

    bool canResize() const;
    bool canRotate() const;
    bool hasGeometry() const { return type != Type::Other; }
    /// Map all geometry through `t` (page space). Rect becomes the bounding rect of the mapped geometry.
    Spec transformed(const QTransform& t) const;
    Spec translated(double dx, double dy) const { return transformed(QTransform::fromTranslate(dx, dy)); }
    QJsonObject toJson() const;
    static Spec fromJson(const QJsonObject& o);
};

struct Ref {
    int page = -1, objNum = 0;
    bool operator==(const Ref& o) const { return page == o.page && objNum == o.objNum; }
    bool operator<(const Ref& o) const { return page != o.page ? page < o.page : objNum < o.objNum; }
};
inline Ref refOf(const Spec& s) { return {s.page, s.objNum}; }

/// Read the annotations of one page (GUI thread). Skips popups and form widgets; includes link annotations.
QVector<Spec> list(PdfDoc& d, int page);
/// Create annotations on `page` in one undo step. Returns the specs as stored (objNum set).
QVector<Spec> add(PdfDoc& d, int page, const QVector<Spec>& specs, const QString& label);
/// Rewrite existing annotations (match by page + objNum) in one undo step. Returns the stored specs (a link keeps
/// its object number only when its target is unchanged).
QVector<Spec> update(PdfDoc& d, const QVector<Spec>& specs, const QString& label);
void remove(PdfDoc& d, const QVector<Ref>& refs, const QString& label);
/// Reorder within the page's annotation array; the relative order of the moved annotations is kept.
void reorder(PdfDoc& d, const QVector<Ref>& refs, ZOrder op, const QString& label);

/// Flatten annotations (not links or form widgets) into page content. Empty `pages` = all pages. One undo step.
/// Returns how many annotations were flattened.
int flatten(PdfDoc& d, const QList<int>& pages = {});
/// Flattened copy of a PDF given as bytes (usable from a worker thread); empty result + `error` on failure.
QByteArray flattenedCopy(const QByteArray& pdf, QString* error = nullptr);

/// Simplify (Douglas-Peucker, `eps` points) then smooth (Chaikin) a freehand stroke; end points are kept.
QVector<QPointF> smoothStroke(const QVector<QPointF>& pts, double eps = 0.4, int rounds = 2);

/// Quads for a text selection (one rect per line fragment).
QVector<QPolygonF> quadsFromRects(const QVector<QRectF>& rects);

/// Clipboard payload.
QByteArray toClipboard(const QVector<Spec>& specs);
QVector<Spec> fromClipboard(const QByteArray& data);
extern const char* const kClipboardMime;

/// Fonts for free text: families the UI offers, and the directory with the bundled Liberation TTFs.
QStringList freeTextFamilies();
QString liberationDir();

QString defaultAuthor();                         // OS user name

} // namespace folio::annot
