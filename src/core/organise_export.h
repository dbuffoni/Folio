// Export pages as images (FR-OPT-02), zip writer, page-area snapshot (FR-OPT-04). No widgets.
#pragma once
#include "core/pdfdoc.h"
#include <QImage>
#include <QFile>
#include <QList>
#include <QString>
#include <atomic>
#include <functional>

namespace folio::exportimg {

enum class Format { Png, Jpeg, WebP };
QString extension(Format f);
QByteArray qtName(Format f);

struct Options {
    Format format = Format::Png;
    int dpi = 150;                 // 72..600
    int quality = 90;              // JPEG / WebP
    QList<int> pages;              // 0-based
    QString nameTemplate = QStringLiteral("{name}_{n}");   // {name} {n} (page number, zero padded) 
    QString folder;                // output folder, or ...
    QString zipPath;               // ... a zip archive (takes precedence when not empty)
};
struct Result {
    int written = 0;
    QStringList files;
    bool cancelled = false;
    QString error;
};
/// Output file name for `page` (0-based) of `total` pages.
QString fileName(const Options& o, const QString& baseName, int page, int total);
/// Runs in the calling thread (use QtConcurrent). Rendering uses PdfDoc::render, which is thread-safe.
Result exportPages(const PdfDoc& doc, const QString& baseName, const Options& o, const std::atomic<bool>* cancel = nullptr,
                   const std::function<void(int, int)>& progress = {});
/// Encode one image; empty on failure.
QByteArray encode(const QImage& img, Format f, int quality);

/// Minimal ZIP writer (stored entries; images are already compressed). Verified with `unzip -t`.
class ZipWriter {
public:
    explicit ZipWriter(const QString& path);
    ~ZipWriter();
    bool ok() const { return m_ok; }
    bool add(const QString& name, const QByteArray& data);
    bool finish();
private:
    struct Entry { QByteArray name; quint32 crc; quint32 size; quint32 offset; };
    QFile* m_file = nullptr;
    QList<Entry> m_entries;
    bool m_ok = false, m_done = false;
};

/// Render a page-space rectangle at `dpi` (white background, annotations on).
QImage renderArea(const PdfDoc& doc, int page, const QRectF& rect, int dpi);

} // namespace folio::exportimg
