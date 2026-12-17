// First-page thumbnails for the Home recent list, cached on disk (no widgets; safe on any thread).
#pragma once
#include <QImage>
#include <QString>

namespace folio::thumbs {
/// Returns the cached thumbnail for `pdfPath` (keyed by path, size and mtime) or renders page 1 and caches it.
/// Null image when the file cannot be opened (e.g. password protected).
QImage firstPage(const QString& pdfPath, const QString& cacheDir, int maxSide = 96);
}
