// Document properties (FR-VIEW-11): gathered on a private copy of the document in a worker thread.
#pragma once
#include "core/pdfdoc.h"
#include <QDateTime>

namespace folio::view {
struct FontEntry { QString name, type; bool embedded = false, subset = false; };
struct SizeGroup { QSizeF size; int count = 0; int firstPage = 0; };   // points, page space
struct DocProps {
    DocInfo info;
    int pages = 0;
    qint64 fileSize = -1;        // bytes on disk, -1 when the document has no file yet
    QString created, modified;   // raw PDF dates rendered as ISO-ish text, empty when absent
    QString encryption;          // "" = not encrypted, else e.g. "AES, 256-bit"
    bool printAllowed = true, copyAllowed = true, editAllowed = true;
    QVector<SizeGroup> sizes;
    QVector<FontEntry> fonts;
};
/// Scans every page (sizes, fonts); run it off the GUI thread on a private PdfDoc.
DocProps gatherProps(PdfDoc& doc, const QString& pathForSize);
/// "595 × 842 pt (A4)" style label in the requested unit ("mm", "in", "pt").
QString formatSize(const QSizeF& pts, const QString& unit);
QString pdfDateToText(const QString& raw);
}
