// Merge PDFs and images into one document (FR-MRG-01..03). Everything here is thread-confined and runs in a worker.
#pragma once
#include <QImage>
#include <QRectF>
#include <algorithm>
#include <QList>
#include <QSizeF>
#include <QString>
#include <atomic>
#include <functional>

namespace folio::merge {

// ---- images -> pages ----
enum class PageSize { Image, A4, Letter, A3, A5, Legal };
enum class Orientation { Auto, Portrait, Landscape };
enum class Fit { Fit, Fill, Original };
struct ImagePageOptions {
    PageSize pageSize = PageSize::A4;
    Orientation orientation = Orientation::Auto;
    Fit fit = Fit::Fit;
    double margin = 36;      // points, every side
    double dpi = 96;         // resolution assumed for "original size" and "page = image"
};
/// Presets used by the dialogs: none / small / normal / large.
inline double marginPreset(int i) { static const double v[] = {0, 18, 36, 72}; return v[std::clamp(i, 0, 3)]; }

struct ImageLayout { QSizeF page; QRectF rect; QRectF clip; };   // PDF user space (origin bottom-left); clip = drawable frame
ImageLayout layoutImagePage(QSize pixels, const ImagePageOptions& o);
bool isImagePath(const QString& path);
QStringList imageNameFilters();

// ---- sources ----
struct Source {
    QString path;
    QString range;          // "1-3,7,10-"; empty = all pages (ignored for images)
    QString password;
    qint64 modified = 0;    // msecs since epoch, for "sort by date"
};
struct Options {
    bool bookmarks = true;          // one bookmark per source file, its own outline nested below
    bool keepFormFields = true;     // false: form fields are baked into the page content
    bool unifyPageSize = false;     // scale every page onto the first page's size
    ImagePageOptions image;
};
struct SourceInfo {
    enum class Problem { None, PasswordRequired, WrongPassword, Invalid, Empty, BadRange };
    bool isImage = false;
    Problem problem = Problem::None;
    int totalPages = 0;
    int pageCount = 0;              // with the current range
    QSizeF firstPageSize;
    QImage thumbnail;               // first page, <= thumbSide px
    qint64 fileSize = 0;
    QString message;
};
SourceInfo inspect(const Source& s, int thumbSide = 96);

struct Result {
    QByteArray bytes;
    int pages = 0;
    bool cancelled = false;
    QString error;
    bool ok() const { return !bytes.isEmpty() && error.isEmpty() && !cancelled; }
};
/// Merge in the calling thread. `progress(done, total)` after each source; `cancel` polled between pages.
Result mergeSources(const QList<Source>& sources, const Options& o, const std::atomic<bool>* cancel = nullptr,
                    const std::function<void(int, int)>& progress = {});

/// Sorting for the file list.
void sortSources(QList<Source>& list, bool byDate);
/// Natural, case-insensitive comparison used for "sort by name".
bool naturalLess(const QString& a, const QString& b);

} // namespace folio::merge
