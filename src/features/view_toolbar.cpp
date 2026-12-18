// The View toolbar: sidebar toggle, find, zoom / fit, page layout dropdown, reading modes dropdown.
// Assembled here (after the shell and view features have registered their commands) so the order is in one place.
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QTimer>

namespace folio {
class ViewToolbar : public Feature {
public:
    const char* id() const override { return "view-toolbar"; }
    void install(MainWindow& w) override {
        if (!build(w)) QTimer::singleShot(0, &w, [&w] { build(w); });     // a command was not registered yet
    }
private:
    static bool build(MainWindow& w) {
        for (const char* id : {"view.sidebar", "edit.find", "view.zoomout", "view.zoomin", "view.fitwidth", "view.fitpage",
                               "view.layout.continuous", "view.layout.single", "view.layout.two"})
            if (!w.action(id)) return false;
        ActionList* tb = w.toolbar(Mode::View);
        w.action("view.sidebar")->setProperty("labelPriority", 3);
        w.action("edit.find")->setProperty("labelPriority", 7);
        tb->addAction(w.action("view.sidebar"));
        tb->addAction(w.action("edit.find"));
        tb->addSeparator();
        tb->addAction(w.action("view.zoomout"));
        tb->addAction(w.action("view.zoomin"));
        tb->addAction(w.action("view.fitwidth"));
        tb->addAction(w.action("view.fitpage"));
        tb->addSeparator();
        ActionList* layout = tb->addMenu(QObject::tr("Layout"), "layout-list");
        layout->setObjectName("menu-layout");
        for (const char* id : {"view.layout.continuous", "view.layout.single", "view.layout.two"}) layout->addAction(w.action(id));
        return true;
    }
};
FOLIO_FEATURE(ViewToolbar)
} // namespace folio
