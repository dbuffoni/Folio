// Reduce file size (FR-OPT-01, 07, 09, 11). Works on bytes in a worker thread with its own MuPDF context. No widgets.
#pragma once
#include <QByteArray>
#include <QString>
#include <atomic>
#include <functional>

namespace folio::opt {

enum class Preset { Light, Balanced, Strong, Custom };
struct CompressOptions {
    int colourDpi = 150, greyDpi = 150;
    int jpegQuality = 75;
};
CompressOptions presetOptions(Preset p);

struct CompressResult {
    bool ok = false;             // data is a valid, smaller file
    bool cancelled = false;
    bool notSmaller = false;     // result would not be smaller: nothing to write
    QByteArray data;
    qint64 before = 0, after = 0;
    int imagesRewritten = 0, imagesSeen = 0;
    QString error;
    double savedPercent() const { return before ? 100.0 * double(before - after) / double(before) : 0; }
};
using ProgressFn = std::function<void(int done, int total)>;
/// Full run: image pass (never touches text/vector content), then lossless rewrite (garbage collection, de-duplication, Flate everywhere).
/// Object streams are not available in the bundled MuPDF writer; the cross-reference table is classic.
CompressResult compressPdf(const QByteArray& pdf, const QString& password, const CompressOptions& o, const ProgressFn& progress = {}, const std::atomic<bool>* cancel = nullptr);
/// Estimated output size, measured by really re-encoding the largest images only.
qint64 estimateSize(const QByteArray& pdf, const QString& password, const CompressOptions& o, const std::atomic<bool>* cancel = nullptr);

} // namespace folio::opt
