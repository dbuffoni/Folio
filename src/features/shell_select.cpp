// Installs a TextSelection overlay on every document and the Copy / Select all commands.
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/textselect.h"
#include <QApplication>
#include <QClipboard>

namespace folio {
class ShellSelect : public Feature {
public:
    const char* id() const override { return "shell-select"; }
    void install(MainWindow& w) override {
        auto sel = [&w]() -> TextSelection* { auto* p = w.current(); return p ? p->data<TextSelection>("text-selection") : nullptr; };
        auto* copy = w.addCommand("edit.copy", QObject::tr("&Copy"), "copy", QKeySequence::Copy, w.menu("edit"));
        QObject::connect(copy, &QAction::triggered, &w, [sel] { if (auto* s = sel(); s && s->hasSelection()) QApplication::clipboard()->setText(s->text()); });
        auto* all = w.addCommand("edit.selectall", QObject::tr("Select &all text"), "", QKeySequence::SelectAll, w.menu("edit"));
        QObject::connect(all, &QAction::triggered, &w, [sel] { if (auto* s = sel()) s->selectAll(); });
    }
    void documentOpened(DocumentPage& p) override {
        auto* s = new TextSelection(p.view());
        p.view()->addOverlay(s);
        p.setData("text-selection", s);
    }
};
FOLIO_FEATURE(ShellSelect)
} // namespace folio
