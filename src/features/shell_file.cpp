// File menu: open, save, save as, close, quit, recent files; Edit menu: undo/redo.
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QApplication>
#include <QDir>
#include <algorithm>
#include <QFileInfo>
#include <QKeySequence>

namespace folio {
class ShellFile : public Feature {
public:
    const char* id() const override { return "shell-file"; }
    void install(MainWindow& w) override {
        ActionList* file = w.menu("file");
        auto* open = w.addCommand("file.open", QObject::tr("&Open…"), "folder-open", QKeySequence::Open, file, false);
        QObject::connect(open, &QAction::triggered, &w, [&w] {
            const QStringList files = w.openFileNames(QObject::tr("Open PDF"), QObject::tr("PDF documents (*.pdf);;All files (*)"));
            for (const QString& f : files) w.openFile(f);
        });
        auto* recent = file->addMenu(QObject::tr("Open &recent"), "history");
        recent->setObjectName("menu-recent");
        QObject::connect(recent, &ActionList::aboutToShow, &w, [&w, recent] {
            recent->clear();
            const auto files = settings::recentFiles();
            QHash<QString, int> names;
            for (const auto& r : files) ++names[QFileInfo(r.path).fileName()];
            for (const auto& r : files) {
                QString p = r.path;
                QString label = QFileInfo(p).fileName();
                if (names.value(label) > 1) {     // same name in several folders: show where each one is
                    QString dir = QFileInfo(p).absolutePath();
                    if (dir.startsWith(QDir::homePath())) dir = "~" + dir.mid(QDir::homePath().size());
                    label += QStringLiteral("  —  ") + dir;
                }
                recent->addAction(label, &w, [&w, p] { w.openFile(p); })->setToolTip(p);
            }
            if (recent->isEmpty()) recent->addAction(QObject::tr("No recent files"), &w, {})->setEnabled(false);
        });
        file->addSeparator();
        auto* save = w.addCommand("file.save", QObject::tr("&Save"), "save", QKeySequence::Save, file);
        QObject::connect(save, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) w.saveDocument(p); });
        auto* saveAs = w.addCommand("file.saveas", QObject::tr("Save &as…"), "save-all", QKeySequence::SaveAs, file);
        QObject::connect(saveAs, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) w.saveDocument(p, true); });
        file->addSeparator();
        auto* close = w.addCommand("file.close", QObject::tr("&Close"), "x", QKeySequence::Close, file);
        QObject::connect(close, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) w.closeDocument(p); });
        auto* quit = w.addCommand("file.quit", QObject::tr("&Quit"), "", QKeySequence::Quit, file, false);
        QObject::connect(quit, &QAction::triggered, &w, [&w] { w.close(); });

        // right side of the mode bar: undo, redo, then the one filled Save button
        save->setProperty("primary", true);
        save->setProperty("tooltip", QObject::tr("Save (%1)").arg(QKeySequence(QKeySequence::Save).toString(QKeySequence::NativeText)));

        ActionList* edit = w.menu("edit");
        auto* undo = w.addCommand("edit.undo", QObject::tr("&Undo"), "undo-2", QKeySequence::Undo, edit);
        auto* redo = w.addCommand("edit.redo", QObject::tr("&Redo"), "redo-2", QKeySequence::Redo, edit);
        auto doUndo = [&w] { if (auto* p = w.current(); p && p->doc()->canUndo()) { QString l = p->doc()->undoLabel(); p->doc()->undo(); w.toast(QObject::tr("Undid: %1").arg(l)); } };
        auto doRedo = [&w] { if (auto* p = w.current(); p && p->doc()->canRedo()) { QString l = p->doc()->redoLabel(); p->doc()->redo(); w.toast(QObject::tr("Redid: %1").arg(l)); } };
        QObject::connect(undo, &QAction::triggered, &w, doUndo);
        QObject::connect(redo, &QAction::triggered, &w, doRedo);
        auto refresh = [&w, undo, redo] {
            auto* p = w.current();
            bool u = p && p->doc()->canUndo(), r = p && p->doc()->canRedo();
            undo->setEnabled(u); redo->setEnabled(r);
            undo->setText(u ? QObject::tr("&Undo %1").arg(p->doc()->undoLabel()) : QObject::tr("&Undo"));
            redo->setText(r ? QObject::tr("&Redo %1").arg(p->doc()->redoLabel()) : QObject::tr("&Redo"));
        };
        // keyboard tab order: move the current tab one step left or right (the strip itself is dragged with the mouse)
        ActionList* view = w.menu("view");
        view->addSeparator();
        for (int dir : {-1, 1}) {
            auto* a = w.addCommand(dir < 0 ? "tab.moveleft" : "tab.moveright", dir < 0 ? QObject::tr("Move tab &left") : QObject::tr("Move tab &right"),
                                   dir < 0 ? "arrow-left" : "arrow-right", QKeySequence(Qt::CTRL | Qt::SHIFT | (dir < 0 ? Qt::Key_PageUp : Qt::Key_PageDown)), view);
            QObject::connect(a, &QAction::triggered, &w, [&w, dir] {
                const int i = w.currentIndex();
                if (i < 1) return;
                const int to = i + dir;
                if (to < 1 || to > w.pages().size()) return;
                w.moveTab(i, to);
            });
        }
        // Edit > History: the whole undo list; choosing a row undoes or redoes up to that state
        auto* hist = w.addCommand("edit.history", QObject::tr("&History…"), "history", {}, edit);
        QObject::connect(hist, &QAction::triggered, &w, [&w] {
            auto* p = w.current();
            if (!p) return;
            PdfDoc* d = p->doc();
            const QVariantMap r = w.execDialog("app/AppHistoryDialog", {{"steps", d->history()}, {"position", d->historyPosition()}});
            if (!r.value("accepted").toBool()) return;
            const int target = std::clamp(r.value("target").toInt(), 0, int(d->history().size()));
            while (d->historyPosition() > target && d->canUndo()) d->undo();
            while (d->historyPosition() < target && d->canRedo()) d->redo();
        });
        QObject::connect(&w, &MainWindow::currentChanged, &w, refresh);
        QObject::connect(&w, &MainWindow::documentOpened, &w, [&w, refresh](DocumentPage* p) {
            QObject::connect(p->doc(), &PdfDoc::changed, &w, refresh);
            refresh();
        });
        for (QAction* a : {undo, redo}) { a->setProperty("iconOnly", true); w.modeBar()->addAction(a); }
        w.modeBar()->addSeparator();
        w.modeBar()->addAction(save);
        edit->addSeparator();
        QObject::connect(&w, &MainWindow::currentChanged, &w, [save](DocumentPage*) { Q_UNUSED(save) });
    }
};
FOLIO_FEATURE(ShellFile)
} // namespace folio
