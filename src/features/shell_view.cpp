// View menu: zoom, fit, layout, reading mode, page navigation, sidebar/inspector toggles.
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QActionGroup>
#include <functional>

namespace folio {
class ShellView : public Feature {
public:
    const char* id() const override { return "shell-view"; }
    void install(MainWindow& w) override {
        ActionList* view = w.menu("view");
        auto cur = [&w]() -> DocView* { auto* p = w.current(); return p ? p->view() : nullptr; };
        auto add = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, std::function<void(DocView*)> fn) {
            QAction* a = w.addCommand(id, text, icon, sc, view);
            QObject::connect(a, &QAction::triggered, &w, [cur, fn] { if (auto* v = cur()) fn(v); });
            return a;
        };
        QAction* zin = add("view.zoomin", QObject::tr("Zoom &in"), "zoom-in", QKeySequence(QKeySequence::ZoomIn), [](DocView* v) { v->zoomBy(1.25); });
        QAction* zout = add("view.zoomout", QObject::tr("Zoom &out"), "zoom-out", QKeySequence(QKeySequence::ZoomOut), [](DocView* v) { v->zoomBy(0.8); });
        add("view.fitwidth", QObject::tr("Fit &width"), "move-horizontal", QKeySequence(Qt::CTRL | Qt::Key_1), [](DocView* v) { v->setFitMode(DocView::FitMode::Width); });
        add("view.fitpage", QObject::tr("Fit &page"), "maximize", QKeySequence(Qt::CTRL | Qt::Key_2), [](DocView* v) { v->setFitMode(DocView::FitMode::Page); });
        add("view.actual", QObject::tr("&Actual size"), "scan", QKeySequence(Qt::CTRL | Qt::Key_0), [](DocView* v) { v->setFitMode(DocView::FitMode::Actual); });
        view->addSeparator();
        auto* grp = new QActionGroup(&w);
        auto layoutAct = [&](const QString& id, const QString& text, DocView::Layout l) {
            QAction* a = add(id, text, "", {}, [l](DocView* v) { v->setLayout(l); });
            a->setCheckable(true); grp->addAction(a); return a;
        };
        layoutAct("view.layout.continuous", QObject::tr("&Continuous"), DocView::Layout::Continuous)->setChecked(true);
        layoutAct("view.layout.single", QObject::tr("&Single page"), DocView::Layout::Single);
        layoutAct("view.layout.two", QObject::tr("&Two pages"), DocView::Layout::TwoPage);
        view->addSeparator();
        QAction* dark = add("view.invert", QObject::tr("&Dark pages"), "moon", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D), [](DocView*) {});
        dark->setCheckable(true);
        QObject::disconnect(dark, &QAction::triggered, nullptr, nullptr);
        QObject::connect(dark, &QAction::toggled, &w, [cur](bool on) { if (auto* v = cur()) v->setInvert(on); });
        view->addSeparator();
        add("view.nextpage", QObject::tr("&Next page"), "chevron-down", QKeySequence(Qt::Key_N), [](DocView* v) { v->goToPage(std::min(v->pageCount() - 1, v->currentPage() + 1)); });
        add("view.prevpage", QObject::tr("&Previous page"), "chevron-up", QKeySequence(Qt::Key_P), [](DocView* v) { v->goToPage(std::max(0, v->currentPage() - 1)); });
        add("view.firstpage", QObject::tr("&First page"), "", QKeySequence(Qt::ALT | Qt::Key_Home), [](DocView* v) { v->goToPage(0); });
        add("view.lastpage", QObject::tr("&Last page"), "", QKeySequence(Qt::ALT | Qt::Key_End), [](DocView* v) { v->goToPage(v->pageCount() - 1); });
        view->addSeparator();
        QAction* sb = w.addCommand("view.sidebar", QObject::tr("Show &sidebar"), "panel-left", QKeySequence(Qt::Key_F4), view);
        QObject::connect(sb, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) p->setSidebarVisible(!p->sidebarVisible()); });
        w.toolbar(Mode::View)->addAction(sb);
        w.toolbar(Mode::View)->addSeparator();
        w.toolbar(Mode::View)->addAction(zout);
        w.toolbar(Mode::View)->addAction(zin);
        w.toolbar(Mode::View)->addAction(w.action("view.fitwidth"));
        w.toolbar(Mode::View)->addAction(w.action("view.fitpage"));
        // mode shortcuts
        const struct { Mode m; Qt::Key k; } km[] = {{Mode::View, Qt::Key_1}, {Mode::Organise, Qt::Key_2}, {Mode::Annotate, Qt::Key_3}, {Mode::FillSign, Qt::Key_4}, {Mode::Edit, Qt::Key_5}};
        for (auto& e : km) {
            auto* a = new QAction(&w);
            a->setShortcut(QKeySequence(Qt::ALT | e.k));
            Mode m = e.m;
            QObject::connect(a, &QAction::triggered, &w, [&w, m] { w.setMode(m); });
            w.addAction(a);
        }
    }
};
FOLIO_FEATURE(ShellView)
} // namespace folio
