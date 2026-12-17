// Low-level page content helpers for the editing features: content stream tokenizer, appending content,
// page resources, bundled Liberation fonts and existing image objects. No widgets.
// All functions that change the document must run inside PdfDoc::edit().
#pragma once
#include "core/pdfdoc.h"
#include <QByteArray>
#include <QColor>
#include <QPolygonF>
#include <QTransform>
#include <QVector>
#include <map>

namespace folio::edit {

// ------------------------------------------------------------------ content stream tokenizer
struct Op {
    QByteArray name;             // operator ("cm", "Do", "BI", ...)
    QList<QByteArray> args;      // raw operand tokens
    int start = 0, end = 0;      // byte range of operands + operator in the stream
    QByteArray inlineData;       // BI: raw image data
};
QVector<Op> parseContent(const QByteArray& data);
QByteArray fmt(double v);        // compact number for content streams
QByteArray matrixOps(const QTransform& t);   // "a b c d e f cm"
QByteArray pdfString(const QByteArray& bytes);
QByteArray pdfStringFromQ(const QString& s);   // Latin-1 / WinAnsi-ish literal string

/// Decoded, concatenated /Contents of a page.
QByteArray pageContent(PdfDoc& d, int page);
/// Replace the page content by one stream.
void setPageContent(PdfDoc& d, int page, const QByteArray& content);
/// Add `ops` after the page content, isolated by q/Q so it cannot be affected by (or affect) the old stream.
void appendContent(PdfDoc& d, int page, const QByteArray& ops);
/// Matrix that maps a "page space, y up" frame (origin bottom-left of the visible, rotated page) to PDF user space.
/// Use it as `cm` so content can be written in the same orientation the user sees.
QTransform upFrame(PdfDoc& d, int page);
/// y-down page space point -> coordinates in the y-up frame
QPointF toUp(PdfDoc& d, int page, const QPointF& pagePt);

// ------------------------------------------------------------------ resources
/// Make the page own a private copy of its resource dictionary (inherited or shared ones are copied). Returns a borrowed pointer.
pdf_obj* ownResources(PdfDoc& d, int page);
/// Insert `obj` (borrowed) under /<category>/<name> in the page resources; the name is made unique. Returns the final name.
QByteArray addResource(PdfDoc& d, int page, const char* category, const QByteArray& baseName, pdf_obj* obj);
/// Opacity graphics state resource, returns its name ("/GSn" without slash).
QByteArray addOpacity(PdfDoc& d, int page, double alpha);

// ------------------------------------------------------------------ bundled fonts
enum class Family { Sans, Serif, Mono };
struct FontSpec {
    Family family = Family::Sans; bool bold = false, italic = false;
    bool operator<(const FontSpec& o) const { return std::tie(family, bold, italic) < std::tie(o.family, o.bold, o.italic); }
};
QString familyName(Family f);
/// Embedded Liberation font objects of the current edit (one PDF font object per spec, shared by all pages).
class FontCache {
public:
    explicit FontCache(PdfDoc& d) : m_doc(d) {}
    ~FontCache();
    FontCache(const FontCache&) = delete;
    /// PDF font dictionary (borrowed, lives in the document) – created on first use. Throws PdfError.
    pdf_obj* pdfFont(const FontSpec& s);
    fz_font* font(const FontSpec& s);
    /// Content stream string operand (hex of 2-byte glyph ids) for `text`; unknown characters fall back to '?'.
    QByteArray encode(const FontSpec& s, const QString& text);
    double advance(const FontSpec& s, const QString& text, double size);   // points
    bool canEncode(const FontSpec& s, const QString& text);
private:
    struct E { fz_font* font = nullptr; pdf_obj* obj = nullptr; };
    E& entry(const FontSpec& s);
    PdfDoc& m_doc;
    std::map<FontSpec, E> m_f;
};

// ------------------------------------------------------------------ images
struct ImageObj {
    int index = -1;              // n-th image drawn on the page content
    bool inlineImage = false;
    QByteArray name;             // XObject resource name
    int objNum = 0;              // PDF object number of the XObject (0 for inline)
    int pxW = 0, pxH = 0;
    QTransform ctm;              // unit square -> user space
    QPolygonF quad;              // page space corners (bottom-left, bottom-right, top-right, top-left of the image)
    QRectF box;                  // page space bounding box
    double rotation = 0;         // degrees, clockwise as seen on the page
    int opStart = 0, opEnd = 0;  // byte range of the Do / BI operation in pageContent()
    int cmOp = -1;               // index of an immediately preceding cm
    QTransform parentCtm;        // CTM before that cm
};
QVector<ImageObj> pageImages(PdfDoc& d, int page);
/// Apply `delta` (page space, y down) to the image `idx`: move/resize/rotate. One call inside edit().
void transformImage(PdfDoc& d, int page, int idx, const QTransform& deltaPage);
void deleteImage(PdfDoc& d, int page, int idx);
/// Replace with the image in `file` (fit inside the old box, keeping the new aspect ratio).
void replaceImage(PdfDoc& d, int page, int idx, const QString& file);
bool extractImage(PdfDoc& d, int page, int idx, const QString& file, QString* error);
/// Add an image from encoded file data (PNG/JPEG/...). Returns the XObject (borrowed from doc).
pdf_obj* addImageObject(PdfDoc& d, const QByteArray& encoded, QSize* px = nullptr);
/// Draw an image XObject into `pageRect` (page space) as page content.
void placeImage(PdfDoc& d, int page, const QByteArray& encodedFile, const QRectF& pageRect, double opacity = 1.0, double rotation = 0);

} // namespace folio::edit
