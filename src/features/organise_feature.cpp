// Organise mode: page grid, toolbar, commands, menus, home tiles (FR-ORG-01..12).
#include "core/organise_ops.h"
#include "features/organise_dialogs.h"
#include "features/organise_grid.h"
#include "features/organise_tools.h"
#include "ui/feature.h"
#include "ui/home.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QSlider>
#include <QToolButton>

namespace folio {

class OrganiseFeature : public Feature {
public:
    const char* id() const override { return "organise"; }

    OrganiseGrid* gridOf(DocumentPage* p) const { return p ? p->data<OrganiseGrid>("organise-grid") : nullptr; }
    OrganiseGrid* grid() const { return m_win ? gridOf(m_win->current()) : nullptr; }

    void install(MainWindow& w) override {
        m_win = &w;
        QToolBar* tb = w.toolbar(Mode::Organise);
        QMenu* tools = w.menu("tools");
        QMenu* pages = tools->addMenu(QObject::tr("&Pages"));
        pages->setObjectName("menu-pages");
        const QKeySequence none;

        // --- selection ---
        auto* selMenu = new QMenu(QObject::tr("Select"), &w);
        auto mk = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& ks, QMenu* menu, auto fn) {
            QAction* a = w.addCommand(id, text, icon, ks, menu);
            QObject::connect(a, &QAction::triggered, &w, [this, fn] { withGrid(fn); });
            return a;
        };
        auto* selAll = mk("organise.selectAll", QObject::tr("Select all pages"), "square-check", none, selMenu, [](OrganiseGrid* g) { g->selectAll(); });
        auto* selOdd = mk("organise.selectOdd", QObject::tr("Select odd pages"), "", none, selMenu, [](OrganiseGrid* g) { g->selectOdd(); });
        auto* selEven = mk("organise.selectEven", QObject::tr("Select even pages"), "", none, selMenu, [](OrganiseGrid* g) { g->selectEven(); });
        auto* selNone = mk("organise.selectNone", QObject::tr("Select none"), "square", none, selMenu, [](OrganiseGrid* g) { g->selectNone(); });
        auto* selInv = mk("organise.selectInvert", QObject::tr("Invert selection"), "", none, selMenu, [](OrganiseGrid* g) { g->invertSelection(); });
        selAll->setToolTip(QObject::tr("Select all pages (Ctrl+A)"));
        Q_UNUSED(selOdd) Q_UNUSED(selEven) Q_UNUSED(selNone) Q_UNUSED(selInv)
        auto* selBtn = new QToolButton;
        selBtn->setText(QObject::tr("Select"));
        selBtn->setIcon(icons::get("square-check"));
        selBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        selBtn->setPopupMode(QToolButton::InstantPopup);
        selBtn->setMenu(selMenu);
        selBtn->setToolTip(QObject::tr("Select all, odd, even or no pages"));
        selBtn->setObjectName("organise-select");
        tb->addWidget(selBtn);
        tb->addSeparator();

        // --- page operations ---
        m_rotCcw = mk("organise.rotateCcw", QObject::tr("Rotate left"), "rotate-ccw", QKeySequence(Qt::SHIFT | Qt::Key_R), pages, [this](OrganiseGrid* g) { g->rotateSelection(-90); });
        m_rotCw = mk("organise.rotateCw", QObject::tr("Rotate right"), "rotate-cw", QKeySequence(Qt::Key_R), pages, [this](OrganiseGrid* g) { g->rotateSelection(90); });
        m_rot180 = mk("organise.rotate180", QObject::tr("Rotate 180°"), "refresh-cw", none, pages, [](OrganiseGrid* g) { g->rotateSelection(180); });
        m_del = mk("organise.delete", QObject::tr("Delete pages"), "trash-2", QKeySequence(Qt::Key_Delete), pages, [](OrganiseGrid* g) { g->deleteSelection(); });
        m_dup = mk("organise.duplicate", QObject::tr("Duplicate pages"), "copy-plus", QKeySequence(Qt::CTRL | Qt::Key_D), pages, [](OrganiseGrid* g) { g->duplicateSelection(); });
        m_earlier = mk("organise.moveEarlier", QObject::tr("Move pages earlier"), "arrow-left", QKeySequence(Qt::ALT | Qt::Key_Left), pages, [](OrganiseGrid* g) { g->moveSelectionBy(-1); });
        m_later = mk("organise.moveLater", QObject::tr("Move pages later"), "arrow-right", QKeySequence(Qt::ALT | Qt::Key_Right), pages, [](OrganiseGrid* g) { g->moveSelectionBy(1); });
        pages->addSeparator();
        m_blank = w.addCommand("organise.insertBlank", QObject::tr("Insert blank pages…"), "file-plus", none, pages);
        QObject::connect(m_blank, &QAction::triggered, &w, [this] { insertBlank(); });
        m_insert = w.addCommand("organise.insertPdf", QObject::tr("Insert pages from a PDF…"), "file-input", none, pages);
        QObject::connect(m_insert, &QAction::triggered, &w, [this] { insertFromPdf({}, -1); });
        m_extract = w.addCommand("organise.extract", QObject::tr("Extract pages…"), "file-output", none, pages);
        QObject::connect(m_extract, &QAction::triggered, &w, [this] { extract(); });
        m_replace = w.addCommand("organise.replace", QObject::tr("Replace pages from a PDF…"), "replace", none, pages);
        QObject::connect(m_replace, &QAction::triggered, &w, [this] { replace(); });
        pages->addSeparator();
        m_reverse = mk("organise.reverse", QObject::tr("Reverse page order"), "chevrons-up-down", none, pages, [](OrganiseGrid* g) { g->reversePages(); });
        m_crop = w.addCommand("organise.crop", QObject::tr("Crop pages…"), "crop", none, pages);
        QObject::connect(m_crop, &QAction::triggered, &w, [this] { crop(); });
        m_interleave = w.addCommand("organise.interleave", QObject::tr("Interleave two scans (front and back sides)…"), "layers", none, pages);
        QObject::connect(m_interleave, &QAction::triggered, &w, [this] { interleave(); });

        // Plain-letter shortcuts are handled by the grid itself (they must not fire anywhere else in the window).
        for (QAction* a : {m_rotCcw, m_rotCw, m_del, m_dup, m_earlier, m_later}) a->setShortcutContext(Qt::WidgetShortcut);
        const std::pair<QAction*, const char*> shortNames[] = {{m_del, "Delete"}, {m_dup, "Duplicate"}, {m_blank, "Insert blank"}, {m_insert, "Insert from PDF"}, {m_extract, "Extract"},
                                                               {m_replace, "Replace from PDF"}, {m_reverse, "Reverse order"}, {m_crop, "Crop"}};
        for (const auto& sn : shortNames) sn.first->setIconText(QObject::tr(sn.second));   // short label on the toolbar, full text in the menu
        for (QAction* a : {m_rotCcw, m_rotCw}) tb->addAction(a);
        tb->addAction(m_del);
        tb->addAction(m_dup);
        tb->addSeparator();
        tb->addAction(m_blank);
        tb->addAction(m_insert);
        tb->addAction(m_extract);
        tb->addAction(m_replace);
        tb->addSeparator();
        tb->addAction(m_reverse);
        tb->addAction(m_crop);
        auto* spacer = new QWidget; spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        tb->addWidget(spacer);
        m_count = new QLabel;
        m_count->setObjectName("organise-count");
        m_count->setAccessibleName(QObject::tr("Selected pages"));
        tb->addWidget(m_count);
        tb->addSeparator();
        auto* small = new QLabel; small->setPixmap(icons::get("image").pixmap(14, 14));
        tb->addWidget(small);
        m_slider = new QSlider(Qt::Horizontal);
        m_slider->setObjectName("organise-size");
        m_slider->setRange(OrganiseGrid::kMinThumb, OrganiseGrid::kMaxThumb);
        m_slider->setFixedWidth(120);
        m_slider->setValue(settings::store().value("organise/thumb", 150).toInt());
        m_slider->setToolTip(QObject::tr("Thumbnail size (Ctrl+wheel)"));
        m_slider->setAccessibleName(QObject::tr("Thumbnail size"));
        tb->addWidget(m_slider);
        auto* big = new QLabel; big->setPixmap(icons::get("image").pixmap(22, 22));
        tb->addWidget(big);
        QObject::connect(m_slider, &QSlider::valueChanged, &w, [this](int v) {
            settings::store().setValue("organise/thumb", v);
            for (auto& g : m_grids) if (g) g->setThumbSize(v);
        });

        // --- merge / split / images / export entries ---
        QMenu* file = w.menu("file");
        file->addSeparator();
        auto* merge = w.addCommand("merge.open", QObject::tr("&Merge PDFs…"), "combine", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M), file, false);
        QObject::connect(merge, &QAction::triggered, &w, [&w] { showMergeWizard(w); });
        auto* split = w.addCommand("split.open", QObject::tr("S&plit PDF…"), "scissors", none, file, false);
        QObject::connect(split, &QAction::triggered, &w, [&w] { showSplitWizard(w, w.current()); });
        auto* img2pdf = w.addCommand("images.topdf", QObject::tr("&Images to PDF…"), "images", none, file, false);
        QObject::connect(img2pdf, &QAction::triggered, &w, [&w] { showImagesToPdf(w); });
        auto* exp = w.addCommand("export.images", QObject::tr("Export pages as i&mages…"), "image-down", none, file);
        QObject::connect(exp, &QAction::triggered, &w, [&w] { showExportImages(w, w.current()); });

        // --- home tiles ---
        w.addHomeTile("organise", QObject::tr("Organise pages"), "layout-grid", [&w] {
            const QString f = QFileDialog::getOpenFileName(&w, QObject::tr("Organise pages"), {}, QObject::tr("PDF documents (*.pdf)"));
            if (f.isEmpty()) return;
            if (w.openFile(f)) w.setMode(Mode::Organise);
        });
        w.addHomeTile("merge", QObject::tr("Merge PDFs"), "combine", [&w] { showMergeWizard(w); });
        w.addHomeTile("split", QObject::tr("Split a PDF"), "scissors", [&w] { showSplitWizard(w, nullptr); });
        w.addHomeTile("images", QObject::tr("Images to PDF"), "images", [&w] { showImagesToPdf(w); });

        QObject::connect(&w, &MainWindow::currentChanged, &w, [this](DocumentPage*) { refresh(); });
        QObject::connect(&w, &MainWindow::modeChanged, &w, [this](Mode m) { onMode(m); });
        refresh();
    }

    void documentOpened(DocumentPage& p) override {
        auto* g = new OrganiseGrid(p.doc());
        g->setThumbSize(m_slider ? m_slider->value() : 150);
        p.addModeCanvas(Mode::Organise, g);
        p.setData("organise-grid", g);
        m_grids << g;
        MainWindow* w = p.window();
        DocumentPage* page = &p;
        QObject::connect(g, &OrganiseGrid::selectionChanged, g, [this] { refresh(); });
        QObject::connect(p.doc(), &PdfDoc::changed, g, [this] { refresh(); });
        QObject::connect(g, &OrganiseGrid::done, g, [w, page](const QString& text) {
            PdfDoc* d = page->doc();
            w->toast(text, [d] { if (d->canUndo()) d->undo(); });
        });
        QObject::connect(g, &OrganiseGrid::refused, g, [w](const QString& text) { w->toast(text); });
        QObject::connect(g, &OrganiseGrid::pageActivated, g, [w, page](int pg) { w->setMode(Mode::View); page->view()->goToPage(pg); });
        QObject::connect(g, &OrganiseGrid::contextMenuRequested, g, [this, g](const QPoint& at) { contextMenu(g, at); });
        QObject::connect(g, &OrganiseGrid::filesDropped, g, [this](const QStringList& files, int at) {
            if (!files.isEmpty()) insertFromPdf(files.first(), at);
        });
        QObject::connect(&p, &DocumentPage::modeChanged, g, [this](Mode m) { onMode(m); });
    }
    void documentClosing(DocumentPage& p) override { m_grids.removeAll(gridOf(&p)); }

private:
    template <class F> void withGrid(F fn) {
        auto* p = m_win->current();
        auto* g = gridOf(p);
        if (!g) return;
        if (m_win->mode() != Mode::Organise) {
            m_win->setMode(Mode::Organise);
            if (g->selection().isEmpty()) g->setSelection({p->view()->currentPage()});
        }
        fn(g);
    }
    void onMode(Mode m) {
        refresh();
        if (m != Mode::Organise) return;
        if (auto* g = grid()) {
            g->setFocus();
            g->ensureVisible(m_win->current()->view()->currentPage());
        }
    }
    void refresh() {
        if (!m_win) return;
        auto* g = grid();
        int n = g ? int(g->selection().size()) : 0;
        if (m_count) m_count->setText(n ? QObject::tr("%n selected", nullptr, n) : (g ? QObject::tr("%n page(s)", nullptr, g->pageCount()) : QString()));
        const bool sel = g && n > 0;
        for (QAction* a : {m_rotCcw, m_rotCw, m_rot180, m_del, m_dup, m_extract, m_replace, m_earlier, m_later}) a->setEnabled(sel);
        for (QAction* a : {m_blank, m_insert, m_reverse, m_crop}) a->setEnabled(g != nullptr);
        m_interleave->setEnabled(g != nullptr);
    }

    void insertBlank() {
        auto* g = grid(); if (!g) return;
        BlankPageDialog dlg(g->doc(), g->selection(), m_win);
        if (dlg.exec() == QDialog::Accepted) g->insertBlankAt(dlg.insertAt(), dlg.count(), dlg.pageSize());
    }
    void insertFromPdf(const QString& file, int at) {
        auto* g = grid(); if (!g) return;
        PagePickDialog dlg(PagePickDialog::Kind::Insert, g->doc(), g->selection(), m_win);
        if (!file.isEmpty()) dlg.setFile(file);
        if (dlg.exec() != QDialog::Accepted || !dlg.source()) return;
        g->importFrom(*dlg.source(), dlg.pages(), at >= 0 && !file.isEmpty() ? at : dlg.insertAt());
    }
    void replace() {
        auto* g = grid(); if (!g || g->selection().isEmpty()) return;
        PagePickDialog dlg(PagePickDialog::Kind::Replace, g->doc(), g->selection(), m_win);
        if (dlg.exec() != QDialog::Accepted || !dlg.source()) return;
        g->replaceSelection(*dlg.source(), dlg.pages());
    }
    void extract() {
        auto* g = grid(); if (!g || g->selection().isEmpty()) return;
        QList<int> sel = g->selection();
        ExtractDialog dlg(int(sel.size()), m_win);
        if (dlg.exec() != QDialog::Accepted) return;
        QString err;
        if (dlg.toNewTab()) {
            PdfDoc* nd = organise::extractToNewDoc(*g->doc(), sel, &err);
            if (!nd) { m_win->error(QObject::tr("Could not extract the pages."), err); return; }
            m_win->addDocument(nd);
        } else {
            QString base = QFileInfo(g->doc()->path()).completeBaseName();
            QString path = QFileDialog::getSaveFileName(m_win, QObject::tr("Save extracted pages"), (base.isEmpty() ? QObject::tr("extract") : base + QObject::tr("-extract")) + ".pdf", QObject::tr("PDF documents (*.pdf)"));
            if (path.isEmpty()) return;
            if (!path.endsWith(".pdf", Qt::CaseInsensitive)) path += ".pdf";
            if (!organise::extractToFile(*g->doc(), sel, path, &err)) { m_win->error(QObject::tr("Could not save the pages."), err); return; }
            m_win->toast(QObject::tr("Saved %n page(s) to %1", nullptr, int(sel.size())).arg(QFileInfo(path).fileName()));
        }
        if (dlg.removeFromSource()) g->deleteSelection();
    }
    void crop() {
        auto* g = grid(); if (!g) return;
        QList<int> sel = g->selection();
        if (sel.isEmpty()) sel = {m_win->current()->view()->currentPage()};
        CropDialog dlg(g->doc(), sel, m_win);
        if (dlg.exec() != QDialog::Accepted) return;
        QList<int> pages = dlg.pages();
        try {
            if (dlg.removeCrop()) organise::resetCrop(*g->doc(), pages);
            else organise::cropPages(*g->doc(), pages, dlg.margins());
        } catch (const std::exception& e) { m_win->toast(QString::fromUtf8(e.what())); return; }
        PdfDoc* d = g->doc();
        m_win->toast(dlg.removeCrop() ? QObject::tr("Crop removed from %n page(s)", nullptr, int(pages.size())) : QObject::tr("Cropped %n page(s)", nullptr, int(pages.size())),
                     [d] { if (d->canUndo()) d->undo(); });
    }
    void interleave() {
        auto* p = m_win->current();
        InterleaveDialog dlg(p ? p->path() : QString(), m_win);
        if (dlg.exec() != QDialog::Accepted) return;
        std::unique_ptr<PdfDoc> a(openPdfAsking(m_win, dlg.fronts())), b(openPdfAsking(m_win, dlg.backs()));
        if (!a || !b) return;
        QString err;
        PdfDoc* r = organise::interleave(*a, *b, dlg.reverseBacks(), &err);
        if (!r) { m_win->error(QObject::tr("Could not interleave the files."), err); return; }
        m_win->addDocument(r);
        m_win->setMode(Mode::Organise);
    }
    void contextMenu(OrganiseGrid* g, const QPoint& at) {
        QMenu m(g);
        bool sel = !g->selection().isEmpty();
        auto add = [&](QAction* a) { m.addAction(a); };
        if (sel) {
            for (QAction* a : {m_rotCw, m_rotCcw, m_rot180}) add(a);
            m.addSeparator();
            for (QAction* a : {m_dup, m_del, m_extract, m_replace}) add(a);
            m.addSeparator();
            for (QAction* a : {m_earlier, m_later}) add(a);
            m.addSeparator();
        }
        for (QAction* a : {m_blank, m_insert, m_reverse, m_crop}) add(a);
        m.addSeparator();
        QMenu* s = m.addMenu(QObject::tr("Select"));
        for (const char* id : {"organise.selectAll", "organise.selectOdd", "organise.selectEven", "organise.selectNone", "organise.selectInvert"}) s->addAction(m_win->action(id));
        m.setObjectName("organise-context-menu");
        m.exec(at);
    }

    MainWindow* m_win = nullptr;
    QAction *m_rotCcw = nullptr, *m_rotCw = nullptr, *m_rot180 = nullptr, *m_del = nullptr, *m_dup = nullptr, *m_blank = nullptr, *m_insert = nullptr,
            *m_extract = nullptr, *m_replace = nullptr, *m_reverse = nullptr, *m_crop = nullptr, *m_interleave = nullptr, *m_earlier = nullptr, *m_later = nullptr;
    QLabel* m_count = nullptr;
    QSlider* m_slider = nullptr;
    QList<QPointer<OrganiseGrid>> m_grids;
};
FOLIO_FEATURE(OrganiseFeature)
} // namespace folio
