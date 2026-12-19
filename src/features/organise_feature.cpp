// Organise mode: page grid canvas (QML), toolbar, commands, menus, home tiles (FR-ORG-01..12).
#include "core/organise_ops.h"
#include "features/merge_wizard.h"
#include "features/organise_dialogs.h"
#include "features/organise_export_ui.h"
#include "features/organise_grid.h"
#include "features/organise_sources.h"
#include "features/organise_thumbs.h"
#include "features/split_wizard.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include "core/merge_ops.h"
#include <QFileInfo>
#include <QQmlEngine>
#include <QQuickWindow>

namespace folio {

/// Shared state of the Organise toolbar (thumbnail size slider, "n selected" label); controller of the QML toolbar items.
class OrganiseState : public QObject {
    Q_OBJECT
    Q_PROPERTY(int thumbSize READ thumbSize WRITE setThumbSize NOTIFY thumbSizeChanged)
    Q_PROPERTY(int minThumb READ minThumb CONSTANT)
    Q_PROPERTY(int maxThumb READ maxThumb CONSTANT)
    Q_PROPERTY(QString countText READ countText NOTIFY countTextChanged)
public:
    explicit OrganiseState(QObject* parent) : QObject(parent), m_thumb(std::clamp(settings::store().value("organise/thumb", 150).toInt(), OrganiseGrid::kMinThumb, OrganiseGrid::kMaxThumb)) {}
    int thumbSize() const { return m_thumb; }
    void setThumbSize(int v) {
        v = std::clamp(v, OrganiseGrid::kMinThumb, OrganiseGrid::kMaxThumb);
        if (v == m_thumb) return;
        m_thumb = v;
        settings::store().setValue("organise/thumb", v);
        emit thumbSizeChanged();
    }
    int minThumb() const { return OrganiseGrid::kMinThumb; }
    int maxThumb() const { return OrganiseGrid::kMaxThumb; }
    QString countText() const { return m_count; }
    void setCountText(const QString& t) { if (t != m_count) { m_count = t; emit countTextChanged(); } }
signals:
    void thumbSizeChanged();
    void countTextChanged();
private:
    int m_thumb;
    QString m_count;
};

class OrganiseFeature : public Feature {
public:
    const char* id() const override { return "organise"; }

    OrganiseGrid* gridOf(DocumentPage* p) const { return p ? p->data<OrganiseGrid>("organise-grid") : nullptr; }
    OrganiseGrid* grid() const { return m_win ? gridOf(m_win->current()) : nullptr; }

    void install(MainWindow& w) override {
        m_win = &w;
        m_grids.clear();
        w.engine()->addImageProvider(QStringLiteral("orgthumb"), new ThumbProvider);
        w.engine()->addImageProvider(QStringLiteral("orgsrc"), new SourceThumbs);
        m_state = new OrganiseState(&w);
        ActionList* tb = w.toolbar(Mode::Organise);
        ActionList* pages = w.menu("tools")->addMenu(QObject::tr("&Pages"), "files");
        pages->setObjectName("menu-pages");
        const QKeySequence none;

        // --- selection ---
        ActionList* sel = tb->addMenu(QObject::tr("Select"), "square-check");
        sel->setObjectName("organise-select");
        auto mk = [&](const QString& id, const QString& text, const QString& icon, const QString& hint, ActionList* menu, auto fn) {
            QAction* a = w.addCommand(id, text, icon, none, menu);
            if (!hint.isEmpty()) a->setProperty("shortcutHint", hint);
            QObject::connect(a, &QAction::triggered, &w, [this, fn] { withGrid(fn); });
            return a;
        };
        mk("organise.selectAll", QObject::tr("Select all pages"), "square-check", QStringLiteral("Ctrl+A"), sel, [](OrganiseGrid* g) { g->selectAll(); });
        mk("organise.selectOdd", QObject::tr("Select odd pages"), "", {}, sel, [](OrganiseGrid* g) { g->selectOdd(); });
        mk("organise.selectEven", QObject::tr("Select even pages"), "", {}, sel, [](OrganiseGrid* g) { g->selectEven(); });
        mk("organise.selectNone", QObject::tr("Select none"), "square", QStringLiteral("Esc"), sel, [](OrganiseGrid* g) { g->selectNone(); });
        mk("organise.selectInvert", QObject::tr("Invert selection"), "", {}, sel, [](OrganiseGrid* g) { g->invertSelection(); });
        tb->addSeparator();

        // --- page operations. Plain keys (R, Del, Ctrl+D, Alt+arrows) are handled by the grid while it has focus
        // (qml/organise/OrganiseGrid.qml); the commands only show them as hints. ---
        m_rotCcw = mk("organise.rotateCcw", QObject::tr("Rotate left"), "rotate-ccw", QStringLiteral("Shift+R"), pages, [](OrganiseGrid* g) { g->rotateSelection(-90); });
        m_rotCw = mk("organise.rotateCw", QObject::tr("Rotate right"), "rotate-cw", QStringLiteral("R"), pages, [](OrganiseGrid* g) { g->rotateSelection(90); });
        m_rot180 = mk("organise.rotate180", QObject::tr("Rotate 180°"), "refresh-cw", {}, pages, [](OrganiseGrid* g) { g->rotateSelection(180); });
        m_del = mk("organise.delete", QObject::tr("Delete pages"), "trash-2", QStringLiteral("Del"), pages, [](OrganiseGrid* g) { g->deleteSelection(); });
        m_dup = mk("organise.duplicate", QObject::tr("Duplicate pages"), "copy-plus", QStringLiteral("Ctrl+D"), pages, [](OrganiseGrid* g) { g->duplicateSelection(); });
        m_earlier = mk("organise.moveEarlier", QObject::tr("Move pages earlier"), "arrow-left", QStringLiteral("Alt+Left"), pages, [](OrganiseGrid* g) { g->moveSelectionBy(-1); });
        m_later = mk("organise.moveLater", QObject::tr("Move pages later"), "arrow-right", QStringLiteral("Alt+Right"), pages, [](OrganiseGrid* g) { g->moveSelectionBy(1); });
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
        m_reverse = mk("organise.reverse", QObject::tr("Reverse page order"), "chevrons-up-down", {}, pages, [](OrganiseGrid* g) { g->reversePages(); });
        m_crop = w.addCommand("organise.crop", QObject::tr("Crop pages…"), "crop", none, pages);
        QObject::connect(m_crop, &QAction::triggered, &w, [this] { crop(); });
        m_interleave = w.addCommand("organise.interleave", QObject::tr("Interleave two scans (front and back sides)…"), "layers", none, pages);
        QObject::connect(m_interleave, &QAction::triggered, &w, [this] { interleave(); });

        const std::pair<QAction*, const char*> shortNames[] = {{m_del, "Delete"}, {m_dup, "Duplicate"}, {m_blank, "Insert blank"}, {m_insert, "Insert from PDF"}, {m_extract, "Extract"},
                                                               {m_replace, "Replace from PDF"}, {m_reverse, "Reverse order"}, {m_crop, "Crop"}};
        for (const auto& sn : shortNames) sn.first->setIconText(QObject::tr(sn.second));   // short label on the toolbar, full text in the menu
        m_rotCcw->setIconText(QObject::tr("Rotate left"));
        m_rotCw->setIconText(QObject::tr("Rotate right"));
        for (QAction* a : {m_rotCcw, m_rotCw}) tb->addAction(a);
        tb->addAction(m_del);
        tb->addAction(m_dup);
        tb->addSeparator();
        ActionList* insertMenu = tb->addMenu(QObject::tr("Insert"), "file-plus");
        for (QAction* a : {m_blank, m_insert, m_replace}) insertMenu->addAction(a);
        tb->addAction(m_extract);
        ActionList* arrange = tb->addMenu(QObject::tr("Arrange"), "layers");
        for (QAction* a : {m_reverse, m_crop}) arrange->addAction(a);
        tb->addSeparator();
        tb->addCustom("organise-count", qmlUrl("organise/OrganiseCount"), m_state);
        tb->addCustom("organise-zoom", qmlUrl("organise/OrganiseZoom"), m_state);
        QObject::connect(m_state, &OrganiseState::thumbSizeChanged, &w, [this] { for (auto& g : m_grids) if (g) g->setThumbSize(m_state->thumbSize()); });

        // --- context menu of the grid (rebuilt each time it opens) ---
        m_ctx = new ActionList(&w);
        QObject::connect(m_ctx, &ActionList::aboutToShow, &w, [this] { buildContextMenu(); });

        // --- merge / split / images / export entries ---
        ActionList* file = w.menu("file");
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
            const QString f = w.openFileName(QObject::tr("Organise pages"), QObject::tr("PDF documents (*.pdf)"));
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
        const int id = ThumbRegistry::add(p.doc());
        auto* g = new OrganiseGrid(p.doc(), id, &p);
        QQmlEngine::setObjectOwnership(g, QQmlEngine::CppOwnership);
        g->setWindow(p.window()->window());
        g->setContextMenu(m_ctx);
        g->setThumbSize(m_state->thumbSize());
        p.addModeCanvas(Mode::Organise, qmlUrl("organise/OrganiseCanvas"), g);
        p.setData("organise-grid", g);
        m_grids << g;
        MainWindow* w = p.window();
        DocumentPage* page = &p;
        QObject::connect(g, &OrganiseGrid::selectionChanged, g, [this] { refresh(); });
        QObject::connect(g, &OrganiseGrid::countChanged, g, [this] { refresh(); });
        QObject::connect(g, &OrganiseGrid::thumbSizeChanged, g, [this, g] { m_state->setThumbSize(g->thumbSize()); });
        QObject::connect(g, &OrganiseGrid::done, g, [w, page](const QString& text) {
            PdfDoc* d = page->doc();
            w->toast(text, [d] { if (d->canUndo()) d->undo(); });
        });
        QObject::connect(g, &OrganiseGrid::refused, g, [w](const QString& text) { w->toast(text); });
        QObject::connect(g, &OrganiseGrid::pageActivated, g, [w, page](int pg) { w->setMode(Mode::View); page->view()->goToPage(pg); });
        QObject::connect(g, &OrganiseGrid::filesDropped, g, [this](const QStringList& files, int at) { dropFiles(files, at); });
    }
    void documentClosing(DocumentPage& p) override {
        if (auto* g = gridOf(&p)) {
            m_grids.removeAll(g);
            ThumbRegistry::remove(g->docId());
        }
    }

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
        emit g->focusRequested();
    }
    void onMode(Mode m) {
        refresh();
        if (m != Mode::Organise) return;
        if (auto* g = grid()) {
            emit g->focusRequested();
            g->ensureVisible(m_win->current()->view()->currentPage());
        }
    }
    void refresh() {
        if (!m_win) return;
        auto* g = grid();
        const int n = g ? g->selectionCount() : 0;
        m_state->setCountText(n ? QObject::tr("%n selected", nullptr, n) : (g ? QObject::tr("%n page(s)", nullptr, g->pageCount()) : QString()));
        const bool sel = g && n > 0;
        for (QAction* a : {m_rotCcw, m_rotCw, m_rot180, m_del, m_dup, m_extract, m_replace, m_earlier, m_later}) a->setEnabled(sel);
        for (QAction* a : {m_blank, m_insert, m_reverse, m_crop, m_interleave}) a->setEnabled(g != nullptr);
    }

    void buildContextMenu() {
        m_ctx->clear();
        auto* g = grid();
        const bool sel = g && g->selectionCount() > 0;
        auto add = [&](QAction* a) { m_ctx->addAction(a); };
        if (sel) {
            for (QAction* a : {m_rotCw, m_rotCcw, m_rot180}) add(a);
            m_ctx->addSeparator();
            for (QAction* a : {m_dup, m_del, m_extract, m_replace}) add(a);
            m_ctx->addSeparator();
            for (QAction* a : {m_earlier, m_later}) add(a);
            m_ctx->addSeparator();
        }
        for (QAction* a : {m_blank, m_insert, m_reverse, m_crop}) add(a);
        m_ctx->addSeparator();
        ActionList* s = m_ctx->addMenu(QObject::tr("Select"), "square-check");
        for (const char* id : {"organise.selectAll", "organise.selectOdd", "organise.selectEven", "organise.selectNone", "organise.selectInvert"}) s->addAction(m_win->action(id));
    }

    void insertBlank() {
        auto* g = grid(); if (!g) return;
        const QList<int> sel = g->selection();
        const QVariantMap res = m_win->execDialog("organise/BlankPageDialog", {{"hasSelection", !sel.isEmpty()}});
        if (!res.value("accepted").toBool()) return;
        const BlankPageRequest r = blankPageRequest(g->doc(), sel, res);
        g->insertBlankAt(r.at, r.count, r.size);
    }
    void insertFromPdf(const QString& file, int at) {
        auto* g = grid(); if (!g) return;
        PagePickController c(PagePickController::Kind::Insert, m_win, g->doc(), g->selection());
        if (!file.isEmpty()) c.setPath(file);
        if (!runPick(c, "organise/PagePickDialog", file, at >= 0 && !file.isEmpty() ? at : -1)) return;
    }
    // shows the dialog and applies its result to the controller (so that tests can answer with a result map)
    bool runPick(PagePickController& c, const QString& dlg, const QString& file, int at) {
        auto* g = grid(); if (!g) return false;
        const QVariantMap res = m_win->execDialog(dlg, {{"insertMode", c.insertMode()}, {"hasSelection", c.selectedCount() > 0}, {"selectedCount", c.selectedCount()}, {"lockedFile", !file.isEmpty()}}, &c);
        if (!res.value("accepted").toBool()) return false;
        if (res.contains("path")) c.setPath(res.value("path").toString());
        if (res.contains("range")) c.setRange(res.value("range").toString());
        if (res.contains("position")) c.setPosition(res.value("position").toInt());
        if (res.contains("beforePage")) c.setBeforePage(res.value("beforePage").toInt());
        if (!c.valid() || !c.source()) return false;
        if (c.insertMode()) g->importFrom(*c.source(), c.pages(), at >= 0 ? at : c.insertAt());
        else g->replaceSelection(*c.source(), c.pages());
        return true;
    }
    void replace() {
        auto* g = grid(); if (!g || g->selection().isEmpty()) return;
        PagePickController c(PagePickController::Kind::Replace, m_win, g->doc(), g->selection());
        runPick(c, "organise/PagePickDialog", {}, -1);
    }
    void dropFiles(const QStringList& files, int at) {
        auto* g = grid(); if (!g || files.isEmpty()) return;
        QStringList pics, pdfs;
        for (const QString& f : files) (merge::isImagePath(f) ? pics : pdfs) << f;
        if (!pdfs.isEmpty()) { insertFromPdf(pdfs.first(), at); return; }
        // pictures become pages (A4, fitted) inserted at the drop position
        QList<merge::Source> srcs;
        for (const QString& f : pics) { merge::Source s; s.path = f; srcs << s; }
        merge::Options o;
        const merge::Result r = merge::mergeSources(srcs, o);
        if (!r.ok()) { m_win->error(QObject::tr("The pictures could not be converted."), r.error); return; }
        QString err;
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(r.bytes, {}, &err));
        if (!d) { m_win->error(QObject::tr("The pictures could not be converted."), err); return; }
        g->importFrom(*d, organise::allPages(d->pageCount()), at);
    }
    void extract() {
        auto* g = grid(); if (!g || g->selection().isEmpty()) return;
        const QList<int> sel = g->selection();
        const QVariantMap res = m_win->execDialog("organise/ExtractDialog", {{"count", int(sel.size())}});
        if (!res.value("accepted").toBool()) return;
        QString err;
        if (res.value("toNewTab", true).toBool()) {
            PdfDoc* nd = organise::extractToNewDoc(*g->doc(), sel, &err);
            if (!nd) { m_win->error(QObject::tr("Could not extract the pages."), err); return; }
            m_win->addDocument(nd);
        } else {
            const QString base = QFileInfo(g->doc()->path()).completeBaseName();
            QString path = res.contains("path") ? res.value("path").toString()
                                                : m_win->saveFileName(QObject::tr("Save extracted pages"), (base.isEmpty() ? QObject::tr("extract") : base + QObject::tr("-extract")) + ".pdf", QObject::tr("PDF documents (*.pdf)"));
            if (path.isEmpty()) return;
            if (!path.endsWith(".pdf", Qt::CaseInsensitive)) path += ".pdf";
            if (!organise::extractToFile(*g->doc(), sel, path, &err)) { m_win->error(QObject::tr("Could not save the pages."), err); return; }
            m_win->toast(QObject::tr("Saved %n page(s) to %1", nullptr, int(sel.size())).arg(QFileInfo(path).fileName()));
        }
        if (res.value("remove").toBool()) g->deleteSelection();
    }
    void crop() {
        auto* g = grid(); if (!g) return;
        QList<int> sel = g->selection();
        if (sel.isEmpty()) sel = {m_win->current()->view()->currentPage()};
        CropController c(m_win, g->doc(), g->docId(), sel);
        const QVariantMap res = m_win->execDialog("organise/CropDialog", {}, &c);
        if (!res.value("accepted").toBool()) return;
        if (res.contains("left")) c.setMargins(QMarginsF(res.value("left").toDouble(), res.value("top").toDouble(), res.value("right").toDouble(), res.value("bottom").toDouble()));
        if (res.contains("scope")) c.setScope(res.value("scope").toInt());
        const QList<int> pg = c.pages();
        const bool remove = res.value("remove").toBool();
        try {
            if (remove) organise::resetCrop(*g->doc(), pg);
            else organise::cropPages(*g->doc(), pg, c.margins());
        } catch (const std::exception& e) { m_win->toast(QString::fromUtf8(e.what())); return; }
        PdfDoc* d = g->doc();
        m_win->toast(remove ? QObject::tr("Crop removed from %n page(s)", nullptr, int(pg.size())) : QObject::tr("Cropped %n page(s)", nullptr, int(pg.size())),
                     [d] { if (d->canUndo()) d->undo(); });
    }
    void interleave() {
        auto* p = m_win->current();
        DialogCtl c(m_win);
        const QVariantMap res = m_win->execDialog("organise/InterleaveDialog", {{"fronts", p ? p->path() : QString()}}, &c);
        if (!res.value("accepted").toBool()) return;
        std::unique_ptr<PdfDoc> a(openPdfAsking(m_win, res.value("fronts").toString())), b(openPdfAsking(m_win, res.value("backs").toString()));
        if (!a || !b) return;
        QString err;
        PdfDoc* r = organise::interleave(*a, *b, res.value("reverse", true).toBool(), &err);
        if (!r) { m_win->error(QObject::tr("Could not interleave the files."), err); return; }
        m_win->addDocument(r);
        m_win->setMode(Mode::Organise);
    }

    MainWindow* m_win = nullptr;
    OrganiseState* m_state = nullptr;
    ActionList* m_ctx = nullptr;
    QAction *m_rotCcw = nullptr, *m_rotCw = nullptr, *m_rot180 = nullptr, *m_del = nullptr, *m_dup = nullptr, *m_blank = nullptr, *m_insert = nullptr,
            *m_extract = nullptr, *m_replace = nullptr, *m_reverse = nullptr, *m_crop = nullptr, *m_interleave = nullptr, *m_earlier = nullptr, *m_later = nullptr;
    QList<QPointer<OrganiseGrid>> m_grids;
};
FOLIO_FEATURE(OrganiseFeature)
} // namespace folio
#include "organise_feature.moc"
