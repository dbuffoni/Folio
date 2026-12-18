// Page thumbnails for the Organise grid and the crop preview: image://orgthumb/<docId>/<page>/<token>.
// The image is produced on a worker thread (PdfDoc::thumbnail is thread-safe); the longest side is the
// requested `sourceSize`. <token> only makes the URL unique per picture (QML caches by URL).
#pragma once
#include "core/pdfdoc.h"
#include <QQuickAsyncImageProvider>
#include <QReadWriteLock>
#include <QThreadPool>
#include <memory>

namespace folio {

/// Which PdfDoc a docId refers to. remove() waits for requests that are still rendering, so the document can be deleted.
class ThumbRegistry {
public:
    static int add(PdfDoc* doc);
    static void remove(int id);
    struct Entry { PdfDoc* doc = nullptr; QReadWriteLock lock; };
    static std::shared_ptr<Entry> get(int id);
};

class ThumbProvider : public QQuickAsyncImageProvider {
public:
    ThumbProvider();
    ~ThumbProvider() override;
    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;
    /// Same work, synchronously (tests).
    static QImage render(const QString& id, int side);
private:
    QThreadPool m_pool;
};

} // namespace folio
