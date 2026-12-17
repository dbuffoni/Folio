// Fixtures and oracles for the edit/optimise/security tests (generated at test time).
#pragma once
#include "testpdf.h"
#include <QBuffer>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QTemporaryDir>

namespace editfx {
inline QString tmpPath(const QString& name) {
    static QTemporaryDir dir;
    return dir.filePath(name);
}
inline QByteArray png(int w, int h, QColor c = Qt::red, bool noisy = false) {
    QImage im(w, h, QImage::Format_RGB32); im.fill(c);
    if (noisy) { for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) im.setPixel(x, y, qRgb((x * 7 + y * 3) & 255, (x * 5 ^ y * 11) & 255, (x + y) & 255)); }
    QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return b;
}
inline QByteArray jpeg(int w, int h, int quality = 95) {
    QImage im(w, h, QImage::Format_RGB32);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) im.setPixel(x, y, qRgb((x * 7 + y * 3) & 255, (x * 5 ^ y * 11) & 255, (x + y) & 255));
    QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "JPEG", quality); return b;
}
/// Run an external oracle; returns stdout, sets *code.
inline QString run(const QString& prog, const QStringList& args, int* code = nullptr) {
    QProcess p; p.start(prog, args); p.waitForFinished(60000);
    if (code) *code = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError());
}
inline QString text(const QString& pdf, int page = 0) {
    return run("pdftotext", {"-f", QString::number(page + 1), "-l", QString::number(page + 1), "-layout", pdf, "-"});
}
inline bool qpdfOk(const QString& pdf) { int c = 0; run("qpdf", {"--check", pdf}, &c); return c == 0; }
inline bool saveTo(folio::PdfDoc* d, const QString& path, bool compress = true) {
    folio::SaveOptions o; o.compress = compress; QString e; return d->save(path, o, &e);
}
}
