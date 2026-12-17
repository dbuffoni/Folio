// Test PDF builders (generated at test time, never committed as binaries).
#pragma once
#include "core/pdfdoc.h"
#include <QByteArray>
#include <QString>
#include <QStringList>

namespace testpdf {
struct PageSpec { double w = 595.276, h = 841.89; QStringList lines; int rotate = 0; };
/// Build a PDF in memory: each page gets its text lines (Helvetica 12 pt, starting at y = h-72, 18 pt leading).
QByteArray build(const QList<PageSpec>& pages);
/// N pages A4, page i holds "Page i+1 of N" plus `extraLines` filler lines.
QByteArray simple(int pages, int extraLines = 20);
/// Write bytes to a temp file and return the path (removed at process exit).
QString writeTemp(const QByteArray& data, const QString& name = QStringLiteral("t.pdf"));
folio::PdfDoc* open(const QByteArray& data);
}
