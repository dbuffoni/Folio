// Per-file view state (FR-VIEW-08): page and zoom are remembered for every recent file; default zoom for new files;
// Home recent list gets first-page thumbnails rendered off the GUI thread and cached on disk.
#include "core/app_thumbs.h"
#include "core/view_async.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/home.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QListWidget>
#include <QPointer>
#include <QTimer>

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
}

class AppSession : public Feature {
public:
    const char* id() const override { return "app-session"; }

    void install(MainWindow& w) override {
        QObject::connect(&w, &MainWindow::documentClosing, &w, [](DocumentPage* p) {
            if (p && p->view() && !p->path().isEmpty()) settings::addRecent(p->path(), p->view()->currentPage(), encodeZoom(p->view()));
        });
        QListWidget* list = w.home()->findChild<QListWidget*>("home-recent");
        if (!list) return;
        list->setIconSize(QSize(40, 54));
        QPointer<QListWidget> pl(list);
        auto load = [this, pl] {
            if (!pl) return;
            for (int i = 0; i < pl->count(); ++i) {
                QListWidgetItem* it = pl->item(i);
                const QString path = it->data(Qt::UserRole).toString();
                if (it->data(Qt::UserRole + 7).toBool() || !(it->flags() & Qt::ItemIsEnabled)) continue;
                it->setData(Qt::UserRole + 7, true);
                const QString cache = settings::dataDir() + "/thumbs";
                view::runAsync([pl, path, cache] {
                    QImage img = thumbs::firstPage(path, cache, 108);
                    if (img.isNull() || !pl) return;
                    QMetaObject::invokeMethod(pl.data(), [pl, path, img] {
                        if (!pl) return;
                        for (int k = 0; k < pl->count(); ++k)
                            if (pl->item(k)->data(Qt::UserRole).toString() == path) pl->item(k)->setIcon(QIcon(QPixmap::fromImage(img)));
                    }, Qt::QueuedConnection);
                }, -1);
            }
        };
        QTimer* t = new QTimer(list);
        t->setSingleShot(true); t->setInterval(0);
        QObject::connect(t, &QTimer::timeout, list, load);
        QObject::connect(list->model(), &QAbstractItemModel::rowsInserted, t, qOverload<>(&QTimer::start));
        t->start();
    }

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
