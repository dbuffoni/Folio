// Rotate view (FR-VIEW-06): turns the display of the whole document without touching the file; "Apply rotation to
// file" commits the turn to the pages' /Rotate as one undoable edit.
#include "ui/feature.h"
#include "ui/mainwindow.h"

namespace folio {
class ViewRotate : public Feature {
public:
    const char* id() const override { return "view-rotate"; }
    void install(MainWindow& w) override {
        ActionList* view = w.menu("view");
        view->addSeparator();
        ActionList* sub = view->addMenu(QObject::tr("&Rotate view"), "rotate-cw");
        sub->setObjectName("menu-rotate");
        QAction* cw = w.addCommand("view.rotate.cw", QObject::tr("Rotate view &clockwise"), "rotate-cw", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus), sub);
        QAction* ccw = w.addCommand("view.rotate.ccw", QObject::tr("Rotate view &counter-clockwise"), "rotate-ccw", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Minus), sub);
        QAction* apply = w.addCommand("view.rotate.apply", QObject::tr("&Apply rotation to file"), "check", {}, sub);
        QAction* reset = w.addCommand("view.rotate.reset", QObject::tr("&Reset view rotation"), "undo-2", {}, sub);
        QObject::connect(cw, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) p->view()->rotateView(90); });
        QObject::connect(ccw, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) p->view()->rotateView(-90); });
        QObject::connect(reset, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) p->view()->setViewRotation(0); });
        QObject::connect(apply, &QAction::triggered, &w, [&w] {
            auto* p = w.current();
            if (!p || p->view()->viewRotation() == 0) return;
            const int deg = p->view()->viewRotation();
            QList<int> all;
            for (int i = 0; i < p->doc()->pageCount(); ++i) all << i;
            p->doc()->rotatePages(all, deg);     // one undoable edit
            p->view()->setViewRotation(0);       // the pages now carry the rotation themselves
        });
    }
};
FOLIO_FEATURE(ViewRotate)
} // namespace folio
