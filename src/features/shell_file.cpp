// File menu: open, save, save as, close, quit, recent files; Edit menu: undo/redo.
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QApplication>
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
            for (const auto& r : settings::recentFiles()) {
                QString p = r.path;
                recent->addAction(QFileInfo(p).fileName(), &w, [&w, p] { w.openFile(p); })->setToolTip(p);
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
