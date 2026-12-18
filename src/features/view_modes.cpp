// Reading modes (FR-VIEW-07): normal, dark (inverted luminance, hues and images preserved), sepia, high contrast.
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QActionGroup>

namespace folio {
namespace {
// mode ids: 0 normal, 1 dark, 2 sepia, 3 high contrast
void applyMode(DocView* v, int mode) {
    v->setInvert(mode == 1);
    v->setReadingTone(mode == 2 ? 1 : (mode == 3 ? 2 : 0));
}
}

class ViewModes : public Feature {
public:
    const char* id() const override { return "view-modes"; }
    void install(MainWindow& w) override {
        ActionList* sub = w.menu("view")->addMenu(QObject::tr("&Reading mode"), "book-open");
        sub->setObjectName("menu-reading");
        auto* grp = new QActionGroup(&w);
        const struct { const char* id; const char* text; const char* icon; int mode; } modes[] = {
            {"view.reading.normal", QT_TR_NOOP("&Normal"), "sun", 0}, {"view.reading.dark", QT_TR_NOOP("&Dark pages"), "moon", 1},
            {"view.reading.sepia", QT_TR_NOOP("&Sepia"), "book-open", 2}, {"view.reading.contrast", QT_TR_NOOP("&High contrast"), "contrast", 3}};
        for (const auto& m : modes) {
            QAction* a = w.addCommand(m.id, QObject::tr(m.text), m.icon, {}, sub);
            a->setCheckable(true); grp->addAction(a);
            a->setChecked(m.mode == prefs::readingMode());
            const int mode = m.mode;
            QObject::connect(a, &QAction::triggered, &w, [&w, mode] {
                prefs::setReadingMode(mode);
                for (auto* p : w.pages()) applyMode(p->view(), mode);
                if (QAction* inv = w.action("view.invert")) { QSignalBlocker b(inv); inv->setChecked(mode == 1); }
            });
        }
        QAction* cycle = w.addCommand("view.reading.cycle", QObject::tr("Cycle reading mode"), "contrast", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R), nullptr);
        QObject::connect(cycle, &QAction::triggered, &w, [&w] { const int n = (prefs::readingMode() + 1) % 4; w.action(QString("view.reading.%1").arg(QStringList{"normal", "dark", "sepia", "contrast"}[n]))->trigger(); });
        w.addAction(cycle);
        // the shell's own "Dark pages" toggle (Ctrl+Shift+D) keeps working and stays in step with this group
        if (QAction* dark = w.action("view.invert")) {
            QObject::connect(dark, &QAction::toggled, &w, [&w](bool on) {
                const int cur = prefs::readingMode();
                if (on && cur != 1) { w.action("view.reading.dark")->setChecked(true); prefs::setReadingMode(1); for (auto* p : w.pages()) applyMode(p->view(), 1); }
                else if (!on && cur == 1) { w.action("view.reading.normal")->setChecked(true); prefs::setReadingMode(0); for (auto* p : w.pages()) applyMode(p->view(), 0); }
            });
            if (prefs::readingMode() == 1) dark->setChecked(true);
        }
    }
    void documentOpened(DocumentPage& p) override {
        if (prefs::readingMode()) applyMode(p.view(), prefs::readingMode());
    }
};
FOLIO_FEATURE(ViewModes)
} // namespace folio
