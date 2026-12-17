// Security and metadata services (FR-SEC-01..04, 12). No widgets.
#pragma once
#include "core/pdfdoc.h"
#include <QRectF>
#include <QStringList>

namespace folio::sec {

struct Metadata { QString title, author, subject, keywords, creator, producer; };
Metadata readMetadata(PdfDoc& d);
void setMetadata(PdfDoc& d, const Metadata& m);          // one undo step
void removeAllMetadata(PdfDoc& d);                        // Info, XMP, page-level XMP and PieceInfo; one undo step

enum Hidden { Attachments = 1, InfoDict = 2, Xmp = 4, Thumbnails = 8, Scripts = 16, CommentAuthors = 32, AllHidden = 63 };
struct HiddenReport {
    QStringList attachments;      // names of embedded files and file-attachment annotations
    bool info = false, xmp = false;
    int thumbnails = 0, scripts = 0, commentAuthors = 0;
    bool any() const { return !attachments.isEmpty() || info || xmp || thumbnails || scripts || commentAuthors; }
};
HiddenReport scanHidden(PdfDoc& d);
/// Removes the selected kinds (one undo step) and returns what the re-scan still finds (verified).
HiddenReport removeHidden(PdfDoc& d, int flags);

// ---- redaction (FR-SEC-03): marks are Redact annotations until applied
QVector<QRectF> redactMarks(PdfDoc& d, int page);
void addRedactMark(PdfDoc& d, int page, const QRectF& pageRect);       // one undo step
void clearRedactMarks(PdfDoc& d, int page);                              // one undo step
struct RedactOptions {
    bool rasterise = true;       // false: remove the covered content and keep the rest as vector
    int dpi = 200;
    bool scrubMetadata = false;
    QList<int> pages;            // empty = every page that has marks
};
/// Applies the marks; the covered content is really removed. Returns the pages changed. One undo step.
QList<int> applyRedactions(PdfDoc& d, const RedactOptions& o);

// ---- passwords (FR-SEC-01/02): applied by writing a copy
bool saveProtectedCopy(PdfDoc& d, const QString& path, const QString& userPassword, const QString& ownerPassword, QString* error);
bool saveUnprotectedCopy(PdfDoc& d, const QString& path, QString* error);

} // namespace folio::sec
