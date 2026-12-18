// Per-file view state (FR-VIEW-08): page and zoom are remembered for every recent file; default zoom for new files;
// Home recent list gets first-page thumbnails (image://recentthumb/<path>) rendered off the GUI thread and cached on disk.
#include "core/app_thumbs.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QFileInfo>
#include <QQuickImageProvider>

namespace folio {
namespace {
// Zoom encoding in the recent list: > 0 custom zoom factor, 0 = fit width (default), -1 = fit page, -2 = actual size.
double encodeZoom(const DocView* v) {
    switch (v->fitMode()) {
    case DocView::FitMode::Width: return 0;
    case DocView::FitMode::Page: return -1;
    case DocView::FitMode::Actual: return -2;
    default: return v->zoom();
    }
}

void applyDefaultZoom(DocView* v) {
    const QString z = prefs::defaultZoom();
    if (z == "page") v->setFitMode(DocView::FitMode::Page);
    else if (z == "actual") v->setFitMode(DocView::FitMode::Actual);
    else if (z == "width") v->setFitMode(DocView::FitMode::Width);
    else { bool ok; double pc = z.toDouble(&ok); if (ok && pc > 0) v->setZoom(pc / 100.0 * 96.0 / 72.0); }
}

/// image://recentthumb/<absolute path>: first page, cached under <dataDir>/thumbs. Loaded on the engine's image thread.
class ThumbProvider : public QQuickImageProvider {
public:
    ThumbProvider() : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString& id, QSize* size, const QSize&) override {
        QString path = id;
        if (!path.startsWith('/')) path.prepend('/');
        QImage img = thumbs::firstPage(path, settings::dataDir() + "/thumbs", 160);
        if (size) *size = img.size();
        return img;
    }
};
}

class AppSession : public Feature {
public:
    const char* id() const override { return "app-session"; }

    void install(MainWindow& w) override { w.engine()->addImageProvider(QStringLiteral("recentthumb"), new ThumbProvider); }

    void documentOpened(DocumentPage& p) override {
        applyDefaultZoom(p.view());
        // the shell restores page/zoom of a recent file right after opening (page > 0); fit modes are restored here
        for (const auto& r : settings::recentFiles()) {
            if (QFileInfo(r.path) != QFileInfo(p.path())) continue;
            if (r.zoom == -1) p.view()->setFitMode(DocView::FitMode::Page);
            else if (r.zoom == -2) p.view()->setFitMode(DocView::FitMode::Actual);
            else if (r.zoom == 0 && r.page > 0) p.view()->setFitMode(DocView::FitMode::Width);
            break;
        }
    }

    void documentClosing(DocumentPage& p) override {
        if (p.path().isEmpty() || !p.view()) return;
        settings::addRecent(p.path(), p.view()->currentPage(), encodeZoom(p.view()));
    }
};
FOLIO_FEATURE(AppSession)
} // namespace folio
