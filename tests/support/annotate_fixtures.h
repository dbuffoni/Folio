// Fixtures for the annotation tests (generated at test time).
#pragma once
#include "core/annotate_model.h"
#include "testpdf.h"
#include <QImage>
#include <QProcess>

namespace annfix {
/// Two pages of text; page 1 optionally rotated.
inline QByteArray doc(int rotate1 = 0) {
    QList<testpdf::PageSpec> pages;
    testpdf::PageSpec a; a.lines << "Hello annotated world" << "Second line of text here" << "Third line"; pages << a;
    testpdf::PageSpec b; b.lines << "Page two"; b.rotate = rotate1; pages << b;
    return testpdf::build(pages);
}
/// Run an external tool; returns stdout (empty + ok=false when it failed or is missing).
inline QString run(const QString& prog, const QStringList& args, bool* ok = nullptr) {
    QProcess p; p.start(prog, args);
    bool fin = p.waitForFinished(30000);
    if (ok) *ok = fin && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    return QString::fromUtf8(p.readAllStandardOutput()) + QString::fromUtf8(p.readAllStandardError());
}
inline bool qpdfOk(const QString& path) { bool ok = false; run("qpdf", {"--check", path}, &ok); return ok; }
inline QImage renderPage(const QString& path, int page, int dpi = 72) {
    QString out = path + QString(".p%1").arg(page);
    bool ok = false;
    run("pdftoppm", {"-r", QString::number(dpi), "-f", QString::number(page + 1), "-l", QString::number(page + 1), "-png", "-singlefile", path, out}, &ok);
    return ok ? QImage(out + ".png") : QImage();
}
inline QString save(folio::PdfDoc& d, const QString& name) {
    QString path = testpdf::writeTemp(d.toBytes(), name);
    return path;
}
}
