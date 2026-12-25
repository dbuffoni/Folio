#include "core/app_thumbs.h"
#include "core/diag.h"
#include "core/pdfdoc.h"
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <memory>

namespace folio::thumbs {
namespace {
QMutex g_render;                                   // one thumbnail at a time: the Home list asks for many at once, on several threads
constexpr qint64 kMaxBytes = 256LL * 1024 * 1024;   // larger files get no thumbnail rather than 256 MB of memory per request

/// The file as it is now, or empty when it looks unfinished: a PDF ends with %%EOF, and a file that is being written (saved,
/// copied, downloaded) does not yet. Parsing it would run MuPDF's repair and decoders over half a file.
QByteArray readFinished(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() <= 0 || f.size() > kMaxBytes) return {};
    QByteArray data = f.readAll();
    if (!data.mid(qMax<qsizetype>(0, data.size() - 1024)).contains("%%EOF")) return {};
    return data;
}
} // namespace

QImage firstPage(const QString& pdfPath, const QString& cacheDir, int maxSide) {
    QFileInfo fi(pdfPath);
    if (!fi.exists()) return {};
    const QByteArray key = QCryptographicHash::hash((fi.absoluteFilePath() + "|" + QString::number(fi.size()) + "|" + QString::number(fi.lastModified().toSecsSinceEpoch()) + "|" + QString::number(maxSide)).toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString cached = cacheDir + "/" + QString::fromLatin1(key) + ".png";
    QImage img;
    if (QFileInfo::exists(cached) && img.load(cached)) return img;

    QMutexLocker serial(&g_render);
    if (QFileInfo::exists(cached) && img.load(cached)) return img;   // another request made it while this one waited
    QElapsedTimer clock; clock.start();
    diag::log("thumbs", QStringLiteral("render %1 (%2 bytes)").arg(fi.fileName()).arg(fi.size()));
    // Work on a private copy of the bytes, never on the file itself: MuPDF reads a file lazily, and a save that rewrites it
    // underneath would change what the parser sees halfway through.
    const QByteArray data = readFinished(fi.absoluteFilePath());
    if (data.isEmpty()) { diag::log("thumbs", QStringLiteral("skipped %1: unreadable, too large or not finished").arg(fi.fileName())); return {}; }
    QString err; bool pw = false;
    std::unique_ptr<PdfDoc> d(PdfDoc::openData(data, {}, &err, &pw));
    if (!d || d->pageCount() == 0) { diag::log("thumbs", QStringLiteral("cannot open %1: %2").arg(fi.fileName(), err)); return {}; }
    try { img = d->thumbnail(0, maxSide); } catch (const std::exception&) { return {}; }
    QDir().mkpath(cacheDir);
    const QString tmp = cached + QStringLiteral(".tmp%1").arg(quintptr(QThread::currentThreadId()));
    if (img.save(tmp, "PNG")) { QFile::remove(cached); QFile::rename(tmp, cached); }   // never a half-written PNG under the final name
    diag::log("thumbs", QStringLiteral("done %1 in %2 ms").arg(fi.fileName()).arg(clock.elapsed()));
    return img;
}
}
