// Page-organising operations that do not need widgets: ranges, selections, blank-page sizes, extract, replace,
// reverse, interleave, crop. Each document change is exactly one PdfDoc undo step.
#pragma once
#include "core/pdfdoc.h"
#include <QList>
#include <QMarginsF>
#include <QSizeF>
#include <QString>

namespace folio::organise {

// ---- ranges ("1-3,7,10-", "-4" = 1-4, "5-2" = 5,4,3,2) ----
/// Parses `expr` against `pageCount`; an empty expression means all pages. Result is 0-based, in the order written.
bool parseRanges(const QString& expr, int pageCount, QList<int>* out, QString* error = nullptr);
/// 0-based pages -> compact text ("1-3,7"); consecutive ascending runs are joined.
QString formatRanges(const QList<int>& pages0);

// ---- selections ----
QList<int> oddPages(int pageCount);      // pages 1, 3, 5 ... (0-based indices 0, 2, 4 ...)
QList<int> evenPages(int pageCount);     // pages 2, 4, 6 ...
QList<int> allPages(int pageCount);
/// Insertion index for "insert after the selection" (or the end when empty) / "before".
int afterSelection(const QList<int>& sel, int pageCount);
int beforeSelection(const QList<int>& sel);

/// New page order after moving `pages` to `to` (position in the ORIGINAL order, before removal): order[i] = old index.
QVector<int> movedOrder(int pageCount, const QList<int>& pages, int to);

// ---- blank pages ----
enum class PaperSize { SameAsNeighbour, A4, Letter, A3, A5, Legal, Custom };
QSizeF paperPoints(PaperSize p);                                    // portrait size in points; Custom/Same = invalid
QSizeF blankPageSize(PaperSize p, QSizeF neighbour, bool landscape, QSizeF custom);
/// Insert `count` blank pages at `at` as one undo step.
void insertBlankPages(PdfDoc& d, int at, int count, QSizeF size);

// ---- structure ----
/// New document made of the given pages (no undo history, marked modified so closing asks to save). Caller owns it.
PdfDoc* extractToNewDoc(PdfDoc& src, const QList<int>& pages, QString* error = nullptr);
bool extractToFile(PdfDoc& src, const QList<int>& pages, const QString& path, QString* error = nullptr);
/// Replace `target` pages with `srcPages` of `src` (counts may differ): one undo step.
void replacePages(PdfDoc& dst, const QList<int>& target, PdfDoc& src, const QList<int>& srcPages);
/// Insert pages of another document at `at`, keeping annotations, links and form fields (PdfDoc::importPages drops them).
void importPages(PdfDoc& dst, PdfDoc& src, const QList<int>& srcPages, int at);
/// Duplicate pages right after the originals, annotations included.
void duplicatePages(PdfDoc& d, const QList<int>& pages);
/// Reverse the whole document, or, with two or more pages given, those pages among their own positions.
void reversePages(PdfDoc& d, const QList<int>& pages = {});
/// Fronts and backs -> f1 b1 f2 b2 ... Scanners that feed the stack twice give the backs in reverse: `reverseBacks`.
/// Returns a new unsaved document or nullptr (error set). Page counts must be equal.
PdfDoc* interleave(PdfDoc& fronts, PdfDoc& backs, bool reverseBacks, QString* error = nullptr);

// ---- crop ----
/// Margins are removed from the CURRENT visible page box (page space, points). One undo step for all pages.
/// Throws PdfError when nothing would be left.
void cropPages(PdfDoc& d, const QList<int>& pages, const QMarginsF& margins);
/// Remove the CropBox of the pages (shows the whole MediaBox again).
void resetCrop(PdfDoc& d, const QList<int>& pages);
QRectF cropRect(const QSizeF& pageSize, const QMarginsF& margins);

} // namespace folio::organise
