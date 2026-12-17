// Artwork for signatures, initials and stamps: vector strokes/outlines (drawn, typed, text stamps, marks) or a raster
// (imported image). Independent of the PDF: sign_place.h writes it into a document.
// Art space: points, origin top-left, y down; `size` is the natural size.
#pragma once
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVector>

namespace folio::sign {

struct Shape {
    QPainterPath path;            // M/L/C/Z only (no arcs/quads: addText and rounded rects are flattened to cubics)
    bool fill = false;            // fill (glyphs, dots) or stroke (pen lines)
    QColor color = Qt::black;
    double width = 1.5;           // stroke width in points
};

struct Art {
    QSizeF size;
    QVector<Shape> shapes;
    QImage raster;                // non-null: raster art (ARGB32), `shapes` ignored
    bool isRaster() const { return !raster.isNull(); }
    bool isEmpty() const { return !isRaster() && shapes.isEmpty(); }
};

/// Pen strokes (each a list of points, any units) -> smooth vector art with a margin; scaled so the height is `height` pt.
Art fromStrokes(const QVector<QVector<QPointF>>& strokes, const QColor& color, double penWidth = 1.6, double height = 0);
/// Names of the bundled handwriting fonts (display names), in menu order.
QStringList handwritingFonts();
/// Typed signature: `text` in one of the bundled fonts (name from handwritingFonts()), outlines as vector art.
Art fromText(const QString& text, const QString& fontName, const QColor& color, double height = 40);
/// Text stamp: bold sans caps, optional border, colour. `height` = overall height.
Art textStamp(const QString& text, const QColor& color, bool bold, bool border, double height = 30);
/// Built-in marks: "check", "cross", "dot".
Art mark(const QString& name, const QColor& color = QColor(17, 17, 17), double size = 14);
/// Imported picture: optional background removal (threshold 0..255: lighter pixels become transparent; <0 = off), crop to content.
QImage removeBackground(const QImage& src, int threshold);
QImage cropToContent(const QImage& src, int margin = 2);
Art fromImage(const QImage& img, double height = 40);

/// Raster at `scale` px per point on a transparent background.
QImage rasterize(const Art& a, double scale);
/// SVG text for the vector form (own subset: viewBox + <path d> with M L C Z, stroke/fill). Empty for raster art.
QString toSvg(const Art& a);
Art fromSvg(const QString& svg);
/// Art scaled to a new size (vector shapes scale, stroke widths included).
Art scaled(const Art& a, double factor);

} // namespace folio::sign
