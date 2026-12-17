// Fixtures for the organise / merge / split tests (generated at test time).
#pragma once
#include "testpdf.h"
#include <QImage>
#include <QString>

namespace orgfix {
/// `pages` A4 pages, page i says "<tag> page i of N". Optional: outline (one item per page, "<tag> chapter i") and a
/// text form field called `fieldName` (value "<tag>-value") on page 1.
QByteArray doc(const QString& tag, int pages, bool outline = false, const QString& fieldName = {});
/// 3 pages: page 1 has a URI link and an internal link to page 3 (#page=3), page 2 has a text (sticky note) annotation.
QByteArray docWithAnnots();
/// Pages of different sizes: A4 portrait, Letter landscape, A5, ...
QByteArray mixedSizes();
/// Writes a coloured image (png, jpg, webp, tif) of `w` x `h` and returns the path.
QString image(const QString& name, int w, int h, QColor c = Qt::red);
/// Writes an AES-256 encrypted copy with the given user password.
QString encrypted(const QString& name, const QString& tag, int pages, const QString& password);
QString tempDir();
QString writePdf(const QString& name, const QByteArray& data);
/// Runs qpdf --check and returns true when it reports no errors (warnings allowed).
bool qpdfOk(const QString& path, QString* out = nullptr);
/// pdftotext of the whole file.
QString text(const QString& path);
int pageCountOf(const QString& path);
}
