#include "core/organise_export.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <zlib.h>

namespace folio::exportimg {

QString extension(Format f) { return f == Format::Png ? "png" : f == Format::Jpeg ? "jpg" : "webp"; }
QByteArray qtName(Format f) { return f == Format::Png ? "PNG" : f == Format::Jpeg ? "JPEG" : "WEBP"; }

QString fileName(const Options& o, const QString& base, int page, int total) {
    QString t = o.nameTemplate.trimmed().isEmpty() ? QStringLiteral("{name}_{n}") : o.nameTemplate.trimmed();
    int pad = QString::number(total).size();
    t.replace("{name}", base).replace("{n}", QString::number(page + 1).rightJustified(pad, '0'));
    static const QRegularExpression bad(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]"));
    t.replace(bad, "_");
    return t + "." + extension(o.format);
}

QByteArray encode(const QImage& img, Format f, int quality) {
    QByteArray out;
    QBuffer b(&out);
    b.open(QIODevice::WriteOnly);
    QImage src = f == Format::Jpeg ? img.convertToFormat(QImage::Format_RGB888) : img;
    if (!src.save(&b, qtName(f).constData(), f == Format::Png ? -1 : quality)) return {};
    return out;
}

QImage renderArea(const PdfDoc& doc, int page, const QRectF& rect, int dpi) {
    RenderOptions ro;
    ro.scale = dpi / 72.0;
    ro.clip = rect;
    return doc.render(page, ro);
}

// ---------------------------------------------------------------- zip
static void le16(QByteArray& b, quint16 v) { b.append(char(v & 0xff)); b.append(char(v >> 8)); }
static void le32(QByteArray& b, quint32 v) { le16(b, quint16(v & 0xffff)); le16(b, quint16(v >> 16)); }
static void dosTime(quint16* t, quint16* d) {
    QDateTime n = QDateTime::currentDateTime();
    *t = quint16((n.time().hour() << 11) | (n.time().minute() << 5) | (n.time().second() / 2));
    *d = quint16(((std::max(n.date().year(), 1980) - 1980) << 9) | (n.date().month() << 5) | n.date().day());
}

ZipWriter::ZipWriter(const QString& path) {
    m_file = new QFile(path);
    m_ok = m_file->open(QIODevice::WriteOnly | QIODevice::Truncate);
}
ZipWriter::~ZipWriter() {
    if (!m_done && m_file) { m_file->close(); m_file->remove(); }
    delete m_file;
}
bool ZipWriter::add(const QString& name, const QByteArray& data) {
    if (!m_ok) return false;
    Entry e{name.toUtf8(), quint32(crc32(0, reinterpret_cast<const Bytef*>(data.constData()), uInt(data.size()))), quint32(data.size()), quint32(m_file->pos())};
    quint16 t, d; dosTime(&t, &d);
    QByteArray h;
    le32(h, 0x04034b50); le16(h, 20); le16(h, 0x0800); le16(h, 0); le16(h, t); le16(h, d);
    le32(h, e.crc); le32(h, e.size); le32(h, e.size); le16(h, quint16(e.name.size())); le16(h, 0);
    h += e.name;
    m_ok = m_file->write(h) == h.size() && m_file->write(data) == data.size();
    m_entries << e;
    return m_ok;
}
bool ZipWriter::finish() {
    if (!m_ok) return false;
    quint32 start = quint32(m_file->pos());
    QByteArray cd;
    quint16 t, d; dosTime(&t, &d);
    for (const Entry& e : m_entries) {
        le32(cd, 0x02014b50); le16(cd, 20); le16(cd, 20); le16(cd, 0x0800); le16(cd, 0); le16(cd, t); le16(cd, d);
        le32(cd, e.crc); le32(cd, e.size); le32(cd, e.size); le16(cd, quint16(e.name.size()));
        le16(cd, 0); le16(cd, 0); le16(cd, 0); le16(cd, 0); le32(cd, 0); le32(cd, e.offset);
        cd += e.name;
    }
    QByteArray end;
    le32(end, 0x06054b50); le16(end, 0); le16(end, 0); le16(end, quint16(m_entries.size())); le16(end, quint16(m_entries.size()));
    le32(end, quint32(cd.size())); le32(end, start); le16(end, 0);
    m_ok = m_file->write(cd) == cd.size() && m_file->write(end) == end.size();
    m_file->close();
    m_done = true;
    return m_ok;
}

// ---------------------------------------------------------------- export
Result exportPages(const PdfDoc& doc, const QString& base, const Options& o, const std::atomic<bool>* cancel, const std::function<void(int, int)>& progress) {
    Result res;
    if (o.pages.isEmpty()) { res.error = QCoreApplication::translate("exportimg", "No pages selected"); return res; }
    const quint64 gen = doc.generation();
    const int total = doc.pageCount();
    std::unique_ptr<ZipWriter> zip;
    if (!o.zipPath.isEmpty()) {
        zip = std::make_unique<ZipWriter>(o.zipPath);
        if (!zip->ok()) { res.error = QCoreApplication::translate("exportimg", "Cannot write %1").arg(o.zipPath); return res; }
    } else if (!QDir().mkpath(o.folder)) {
        res.error = QCoreApplication::translate("exportimg", "Cannot create the folder %1").arg(o.folder);
        return res;
    }
    try {
        for (int i = 0; i < o.pages.size(); ++i) {
            if (cancel && cancel->load()) { res.cancelled = true; return res; }
            if (doc.generation() != gen) { res.error = QCoreApplication::translate("exportimg", "The document changed during the export"); return res; }
            int p = o.pages[i];
            RenderOptions ro; ro.scale = o.dpi / 72.0;
            QImage img = doc.render(p, ro);
            QByteArray data = encode(img, o.format, o.quality);
            if (data.isEmpty()) { res.error = QCoreApplication::translate("exportimg", "Cannot encode %1 (is the Qt image plugin installed?)").arg(QString(qtName(o.format))); return res; }
            QString name = fileName(o, base, p, total);
            if (zip) {
                if (!zip->add(name, data)) { res.error = QCoreApplication::translate("exportimg", "Cannot write %1").arg(o.zipPath); return res; }
            } else {
                QFile f(QDir(o.folder).filePath(name));
                if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) { res.error = f.errorString(); return res; }
            }
            res.files << name;
            ++res.written;
            if (progress) progress(i + 1, int(o.pages.size()));
        }
        if (zip && !zip->finish()) { res.error = QCoreApplication::translate("exportimg", "Cannot write %1").arg(o.zipPath); return res; }
    } catch (const PdfError& e) {
        res.error = QString::fromUtf8(e.what());
    }
    return res;
}

} // namespace folio::exportimg
