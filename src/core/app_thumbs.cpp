#include "core/app_thumbs.h"
#include "core/pdfdoc.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <memory>

namespace folio::thumbs {
QImage firstPage(const QString& pdfPath, const QString& cacheDir, int maxSide) {
    QFileInfo fi(pdfPath);
    if (!fi.exists()) return {};
    const QByteArray key = QCryptographicHash::hash((fi.absoluteFilePath() + "|" + QString::number(fi.size()) + "|" + QString::number(fi.lastModified().toSecsSinceEpoch()) + "|" + QString::number(maxSide)).toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString cached = cacheDir + "/" + QString::fromLatin1(key) + ".png";
    QImage img;
    if (QFileInfo::exists(cached) && img.load(cached)) return img;
    QString err; bool pw = false;
    std::unique_ptr<PdfDoc> d(PdfDoc::open(fi.absoluteFilePath(), {}, &err, &pw));
    if (!d || d->pageCount() == 0) return {};
    try { img = d->thumbnail(0, maxSide); } catch (const std::exception&) { return {}; }
    QDir().mkpath(cacheDir);
    img.save(cached, "PNG");
    return img;
}
}
