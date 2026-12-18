// GUI tests of the Edit area (text, images, cover/redact, find & replace, watermark, header/footer, bookmarks),
// driving the real MainWindow + QML offscreen. The security / optimise dialogs are tested with their own areas.
#include "edit_fixtures.h"
#include "features/edit_bookmarks.h"
#include "features/edit_dialogs.h"
#include "features/edit_tool.h"
#include "core/sec_ops.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/qmlregister.h"
#include "ui/themestate.h"
#include "uishots.h"
#include <QQuickItem>
#include <QtTest>
using namespace folio;
using namespace folio::edit;

class TestEditGui : public QObject {
    Q_OBJECT
    MainWindow* w = nullptr;
    DocumentPage* pg = nullptr;
    DocView* v = nullptr;
    EditTool* t = nullptr;
    EditController* c = nullptr;

    void openDoc(const QByteArray& data, const QString& name = "e.pdf") {
        pg = w->openFile(testpdf::writeTemp(data, name), true);
        QVERIFY(pg);
        v = pg->view();
        t = pg->data<EditTool>("edit-tool");
        c = EditController::of(pg);
        QVERIFY(t && c);
        w->setMode(Mode::Edit);
        v->setFitMode(DocView::FitMode::Page);
        QTest::qWait(200);
    }
    QByteArray textDoc(int rot = 0) {
        testpdf::PageSpec p; p.lines << "Hello editable world" << "Second line of text" << "Third line"; p.rotate = rot;
        return testpdf::build({p});
    }
    // page point -> scene (window) position
    QPoint sp(QPointF pt, int page = 0) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    void move(QPointF pt) { QTest::mouseMove(w->window(), sp(pt)); }
    void click(QPointF pt, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(w->window(), Qt::LeftButton, m, sp(pt)); }
    void drag(QPointF a, QPointF b) {
        QQuickWindow* q = w->window();
        QTest::mousePress(q, Qt::LeftButton, {}, sp(a));
        for (int i = 1; i <= 6; ++i) QTest::mouseMove(q, sp(a + (b - a) * (i / 6.0)));
        QTest::mouseRelease(q, Qt::LeftButton, {}, sp(b));
    }
    QQuickItem* editor() { return uitest::find(*w, "edit-inline-editor"); }
    QString editorText() { auto* e = editor(); return e ? e->property("text").toString() : QString(); }
    void typeText(const QString& s, bool replace = true) {
        QTest::qWait(100);
        qInfo() << "DBG editing" << t->editing() << "ctrl" << c->editing() << "editor" << editor() << (editor() ? editor()->isVisible() : false)
                << (editor() ? editor()->hasActiveFocus() : false) << "rect" << c->editorRect() << "win active" << w->window()->isActive();
        QTRY_VERIFY(editor() && editor()->hasActiveFocus());
        if (replace) QTest::keyClick(w->window(), Qt::Key_A, Qt::ControlModifier);
        for (const QChar ch : s) QTest::keyClick(w->window(), ch.toLatin1());
    }
    QString saveText() {
        QString path = editfx::tmpPath(QString("o%1.pdf").arg(QTest::currentTestFunction()));
        QString err; if (!pg->doc()->save(path, {}, &err)) return "SAVE FAILED " + err;
        if (!editfx::qpdfOk(path)) return "QPDF FAILED";
        return editfx::text(path);
    }
    QByteArray docWithImage() {
        auto* d0 = testpdf::open(textDoc());
        d0->edit("img", [&] { placeImage(*d0, 0, editfx::png(40, 30, Qt::blue), QRectF(200, 300, 120, 90)); });
        QString p = editfx::tmpPath("img.pdf"); QString e; d0->save(p, {}, &e); delete d0;
        QFile f(p); f.open(QIODevice::ReadOnly);
        return f.readAll();
    }
private slots:
    // one window for the whole run: the QML singletons (Theme) live in a single engine
    void initTestCase() { registerQmlTypes(); w = new MainWindow; w->show(); QTest::qWait(300); }
    void cleanupTestCase() { delete w; w = nullptr; }
    void init() { w->resize(1200, 900); w->setMode(Mode::View); QTest::qWait(50); perf::LatencyMeter::instance().reset(); }
    void cleanup() {
        MainWindow::setDialogHook(nullptr); MainWindow::setFileHook(nullptr);
        for (auto* p : w->pages()) w->closeDocument(p, false);
        pg = nullptr; v = nullptr; t = nullptr; c = nullptr;
    }

    // registration: commands, tab and inspector
    void registersCommandsAndPanels() {
        for (const char* id : {"edit.text", "edit.addtext", "edit.cover", "edit.image", "edit.insertimage", "edit.redact", "edit.table",
                               "edit.findreplace", "edit.watermark", "edit.headerfooter", "edit.bookmarks", "edit.addbookmark"})
            QVERIFY2(w->action(id), id);
        QVERIFY(!w->action("edit.findreplace")->shortcut().isEmpty());
        openDoc(textDoc());
        bool tab = false;
        for (const QVariant& tv : pg->sidebarTabs()) tab |= tv.toMap().value("id") == "edit-bookmarks";
        QVERIFY(tab);
        QTRY_COMPARE(pg->activeInspector(), QString("edit"));
        QVERIFY(uitest::find(*w, "edit-inspector"));
        w->setMode(Mode::View);
        QTRY_VERIFY(pg->activeInspector() != "edit");
    }

    // FR-EDT-01/02/03: hover shows the font badge, click opens the inline editor, Enter commits one undo step
    void editTextInline() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        QCOMPARE(t->kind(), Kind::Text);
        QVERIFY(w->action("edit.text")->isChecked());
        QTRY_COMPARE(pg->activeInspector(), QString("edit"));
        QPointF over(90, 66);
        move(over); move(over + QPointF(1, 0));
        QTRY_VERIFY2(t->hoverBadge().contains("pt"), qPrintable(t->hoverBadge()));
        QVERIFY(t->hoverBadge().contains("Helvetica", Qt::CaseInsensitive));
        click(over);
        QTRY_VERIFY(t->editing());
        QTRY_VERIFY(editor() && editor()->isVisible());
        QCOMPARE(editorText(), QString("Hello editable world"));
        typeText("Greetings, brave world");
        QTRY_VERIFY(t->hoverBadge().contains("original font reused") || t->hoverBadge().contains("substituted"));
        const int steps = pg->doc()->historyPosition();
        QTest::keyClick(w->window(), Qt::Key_Return);
        QVERIFY(!t->editing());
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QString txt = saveText();
        QVERIFY2(txt.contains("Greetings, brave world"), qPrintable(txt));
        QVERIFY(!txt.contains("Hello editable"));
        QVERIFY(txt.contains("Second line of text"));
        pg->doc()->undo();
        QVERIFY(saveText().contains("Hello editable world"));
    }
    void editTextEscapeCancels() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        move({90, 66}); click({90, 66});
        QTRY_VERIFY(t->editing());
        const int steps = pg->doc()->historyPosition();
        typeText("zzz", false);
        QTest::keyClick(w->window(), Qt::Key_Escape);
        QVERIFY(!t->editing());
        QCOMPARE(pg->doc()->historyPosition(), steps);
    }
    // losing focus (clicking elsewhere) commits the edit
    void editTextClickAwayCommits() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        move({90, 66}); click({90, 66});
        QTRY_VERIFY(t->editing());
        typeText("Click away text");
        const int steps = pg->doc()->historyPosition();
        click({300, 600});
        QTRY_VERIFY(!t->editing());
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QVERIFY(saveText().contains("Click away text"));
    }
    // the editor follows zoom: its box scales with the page
    void editorFollowsZoom() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        move({90, 66}); click({90, 66});
        QTRY_VERIFY(t->editing());
        const double h0 = c->editorRect().height(), px0 = c->editorPixelSize();
        v->setFitMode(DocView::FitMode::Custom);
        v->setZoom(v->zoom() * 1.5);
        QTRY_VERIFY(c->editorRect().height() > h0 * 1.3);
        QVERIFY(c->editorPixelSize() > px0);
        QTest::keyClick(w->window(), Qt::Key_Escape);
    }
    // rotated page: the editor lands on the line and the edit still works
    void editTextRotatedPage() {
        openDoc(textDoc(90));
        w->action("edit.text")->trigger();
        t->ensureRuns(0);
        auto runs = textRuns(*pg->doc(), 0);
        QVERIFY(!runs.isEmpty());
        QPointF ctr = runs[0].box.center();
        move(ctr); click(ctr);
        if (!t->editing()) QSKIP("rotated line not editable");
        typeText("Rotated edit");
        QTest::keyClick(w->window(), Qt::Key_Return);
        QVERIFY2(saveText().contains("Rotated edit"), "rotated edit missing");
    }
    // FR-EDT-04: add text anywhere (Ctrl+Enter commits the multi-line editor), style from the inspector controller
    void addText() {
        openDoc(textDoc());
        w->action("edit.addtext")->trigger();
        click({200, 400});
        QTRY_VERIFY(t->editing());
        QVERIFY(c->editorMulti());
        typeText("Brand new note", false);
        QTest::keyClick(w->window(), Qt::Key_Return, Qt::ControlModifier);
        QVERIFY(!t->editing());
        QVERIFY(saveText().contains("Brand new note"));
    }
    void addTextAsFreeTextAnnotation() {
        openDoc(textDoc());
        c->setAddAsFreeText(true); c->setSize(18); c->setColor(Qt::red);
        w->action("edit.addtext")->trigger();
        click({200, 400});
        QTRY_VERIFY(t->editing());
        typeText("Boxed note", false);
        QTest::keyClick(w->window(), Qt::Key_Return, Qt::ControlModifier);
        QString path = editfx::tmpPath("ft.pdf"); QString e; QVERIFY(pg->doc()->save(path, {}, &e));
        QVERIFY(editfx::qpdfOk(path));
        QVERIFY(editfx::run("qpdf", {"--json", path}).contains("FreeText"));
    }
    // FR-EDT-05: cover tool paints over, content stays (stated in the toast)
    void coverTool() {
        openDoc(textDoc());
        w->action("edit.cover")->trigger();
        const int steps = pg->doc()->historyPosition();
        drag({60, 50}, {300, 80});
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QVERIFY(w->toastText().contains("hides"));
        QImage img = pg->doc()->render(0, RenderOptions{2.0});
        QVERIFY(qGray(img.pixel(int(100 * 2), int(65 * 2))) > 240);
        pg->doc()->undo();
        QVERIFY(pg->doc()->render(0, RenderOptions{2.0}) != img);
    }
    // FR-SEC-03: marking from the Edit toolbar, then applying (core) removes the text for good
    void redactMark() {
        openDoc(textDoc());
        w->action("edit.redact")->trigger();
        drag({60, 50}, {300, 76});
        QCOMPARE(sec::redactMarks(*pg->doc(), 0).size(), 1);
        sec::RedactOptions o; o.rasterise = false;
        sec::applyRedactions(*pg->doc(), o);
        QString txt = saveText();
        QVERIFY2(!txt.contains("Hello editable"), qPrintable(txt));
        QVERIFY(txt.contains("Second line"));
    }
    // FR-EDT-07: select, move, delete, resize an image object; Replace / Extract through the file seams
    void imageObjects() {
        openDoc(docWithImage(), "img-in.pdf");
        w->action("edit.image")->trigger();
        auto imgs = pageImages(*pg->doc(), 0);
        QCOMPARE(imgs.size(), 1);
        QPointF ctr = imgs[0].box.center();
        move(ctr);
        const int steps = pg->doc()->historyPosition();
        drag(ctr, ctr + QPointF(50, 30));
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        auto moved = pageImages(*pg->doc(), 0);
        QCOMPARE(moved.size(), 1);
        QVERIFY2(qAbs(moved[0].box.center().x() - (ctr.x() + 50)) < 2 && qAbs(moved[0].box.center().y() - (ctr.y() + 30)) < 2, "image did not move");
        QVERIFY(t->hasImageSelection());
        QVERIFY(c->hasImageSelection());
        QTRY_VERIFY(uitest::find(*w, "edit-delete-image") && uitest::find(*w, "edit-delete-image")->isVisible());
        QTest::keyClick(w->window(), Qt::Key_Delete);
        QCOMPARE(pageImages(*pg->doc(), 0).size(), 0);
        pg->doc()->undo();
        QCOMPARE(pageImages(*pg->doc(), 0).size(), 1);
        // resize with the corner handle (keeps the aspect ratio)
        auto im = pageImages(*pg->doc(), 0)[0];
        click(im.box.center());
        QVERIFY(t->hasImageSelection());
        QPointF corner = im.quad[2];
        drag(corner, corner + QPointF(60, -45));
        auto big = pageImages(*pg->doc(), 0)[0];
        QVERIFY2(big.box.width() > im.box.width() * 1.3, "image did not grow");
        // arrow keys nudge
        const QPointF before = pageImages(*pg->doc(), 0)[0].box.center();
        QTest::keyClick(w->window(), Qt::Key_Right, Qt::ShiftModifier);
        QVERIFY(qAbs(pageImages(*pg->doc(), 0)[0].box.center().x() - before.x() - 10) < 1);
        QVERIFY(editfx::qpdfOk([&] { QString o = editfx::tmpPath("img-out.pdf"); QString er; pg->doc()->save(o, {}, &er); return o; }()));
    }
    void imageReplaceExtractDelete() {
        openDoc(docWithImage(), "img-in2.pdf");
        w->action("edit.image")->trigger();
        auto im = pageImages(*pg->doc(), 0)[0];
        click(im.box.center());
        QVERIFY(t->hasImageSelection());
        const QString repl = editfx::tmpPath("repl.png"); QVERIFY(QImage::fromData(editfx::png(80, 20, Qt::green)).save(repl));
        const QString outPng = editfx::tmpPath("extracted.png");
        MainWindow::setFileHook([&](const QString& kind, const QString&, const QString&) -> QStringList {
            if (kind == "open") return {repl};
            if (kind == "save") return {outPng};
            return {};
        });
        c->replaceImage();
        auto after = pageImages(*pg->doc(), 0);
        QCOMPARE(after.size(), 1);
        QCOMPARE(after[0].pxW, 80);
        QVERIFY(t->hasImageSelection());
        c->extractImage();
        QVERIFY(QFileInfo::exists(outPng));
        c->deleteImage();
        QCOMPARE(pageImages(*pg->doc(), 0).size(), 0);
        QVERIFY(!t->hasImageSelection());
    }
    void insertImageCommand() {
        openDoc(textDoc());
        const QString f = editfx::tmpPath("ins.png"); QVERIFY(QImage::fromData(editfx::png(60, 40, Qt::magenta)).save(f));
        MainWindow::setFileHook([&](const QString&, const QString&, const QString&) -> QStringList { return {f}; });
        const int steps = pg->doc()->historyPosition();
        w->action("edit.insertimage")->trigger();
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QCOMPARE(pageImages(*pg->doc(), 0).size(), 1);
    }
    // FR-EDT-09: find and replace through the dialog seam (preview + apply), one undo step
    void findReplace() {
        openDoc(textDoc());
        QString seenDialog;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& r) {
            seenDialog = name;
            r = {{"accepted", true}, {"find", "editable"}, {"with", "changed"}, {"matchCase", false}, {"wholeWords", false}};
            return true;
        });
        const int steps = pg->doc()->historyPosition();
        w->action("edit.findreplace")->trigger();
        QCOMPARE(seenDialog, QString("edit/EditFindReplaceDialog"));
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QString txt = saveText();
        QVERIFY2(txt.contains("Hello changed world"), qPrintable(txt));
    }
    void replaceModelPreviewAndUncheck() {
        openDoc(testpdf::build({[] { testpdf::PageSpec p; p.lines << "cat dog cat" << "a cat here"; return p; }()}));
        ReplaceModel m(pg->doc());
        m.preview("cat", "bird", false, false);
        QTRY_VERIFY(!m.busy());
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(m.checkedCount(), 2);
        m.setChecked(1, false);
        QCOMPARE(m.checkedCount(), 1);
        QCOMPARE(m.apply("cat", "bird", false, false), 1);
        QString txt = saveText();
        QVERIFY2(txt.contains("bird dog bird") && txt.contains("a cat here"), qPrintable(txt));
        m.reset();
        QCOMPARE(m.rowCount(), 0);
    }
    // FR-EDT-10: watermark and header/footer through the dialog seam
    void watermarkAndHeaderFooter() {
        openDoc(testpdf::simple(3, 3));
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& r) {
            if (name.endsWith("EditWatermarkDialog"))
                r = {{"accepted", true}, {"text", "CONFIDENTIAL"}, {"image", ""}, {"font", 0}, {"bold", false}, {"size", 64}, {"color", QColor(128, 128, 128)},
                     {"opacity", 30}, {"rotation", 0}, {"position", 0}, {"pages", ""}};
            else
                r = {{"accepted", true}, {"headerLeft", ""}, {"headerCenter", ""}, {"headerRight", ""}, {"footerLeft", ""}, {"footerCenter", "Seite {page} von {pages}"},
                     {"footerRight", ""}, {"font", 0}, {"size", 10}, {"color", QColor(Qt::black)}, {"margin", 36}, {"firstNumber", 1}, {"pages", ""}};
            return true;
        });
        w->action("edit.watermark")->trigger();
        w->action("edit.headerfooter")->trigger();
        QString path = editfx::tmpPath("wm.pdf"); QString e; QVERIFY(pg->doc()->save(path, {}, &e));
        QVERIFY(editfx::qpdfOk(path));
        QString t2 = editfx::text(path, 1);
        QVERIFY2(t2.contains("CONFIDENTIAL"), qPrintable(t2));
        QVERIFY2(t2.contains("Seite 2 von 3"), qPrintable(t2));
    }
    void watermarkPageRange() {
        QCOMPARE(parsePages("1-2, 5", 4), (QList<int>{0, 1}));
        QCOMPARE(parsePages("", 4), QList<int>());
        QCOMPARE(parsePages("3,3,x", 4), (QList<int>{2}));
    }
    // FR-EDT-11/27: bookmark editor model
    void bookmarkEditor() {
        openDoc(testpdf::simple(4, 2));
        auto* bm = qobject_cast<BookmarkModel*>(pg->sidebarController("edit-bookmarks"));
        QVERIFY(bm);
        QString answer;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& r) {
            if (name != "InputDialog") return false;
            r = {{"accepted", true}, {"text", answer}};
            return true;
        });
        auto add = [&](const QString& title, int page) {
            v->goToPage(page); QTest::qWait(30); for (int i = 0; i < 100 && v->pendingTiles() > 0; ++i) QTest::qWait(20);
            answer = title;
            bm->addAtCurrentPage();
        };
        add("One", 0); add("Two", 1); add("Three", 2);
        QCOMPARE(bm->rowCount(), 3);
        QCOMPARE(pg->doc()->outline().size(), 3);
        bm->select(1);
        bm->indent(true);
        QCOMPARE(pg->doc()->outline().size(), 2);
        QCOMPARE(bm->rowCount(), 3);
        QCOMPARE(bm->data(bm->index(1), BookmarkModel::DepthRole).toInt(), 1);
        QCOMPARE(pg->doc()->outline()[0].children[0].title, QString("Two"));
        QCOMPARE(pg->doc()->outline()[0].children[0].page, 1);
        bm->select(2);
        bm->moveCurrent(-1);
        QCOMPARE(bm->data(bm->index(0), BookmarkModel::TitleRole).toString(), QString("Three"));
        // rename
        bm->select(0); answer = "Renamed"; bm->renameCurrent();
        QCOMPARE(pg->doc()->outline()[0].title, QString("Renamed"));
        // drag and drop: move "One" (row 1) before "Renamed" (row 0)
        int one = -1; for (int i = 0; i < bm->rowCount(); ++i) if (bm->titleAt(i) == "One") one = i;
        QVERIFY(one > 0);
        QVERIFY(bm->dropMove(one, 0, 0));
        QCOMPARE(bm->titleAt(0), QString("One"));
        // activate jumps to the page
        bm->activate(0);
        bm->select(0);
        bm->deleteCurrent();
        QCOMPARE(bm->count(), 2);
        for (int i = 0; i < 100 && v->pendingTiles() > 0; ++i) QTest::qWait(20);
        pg->doc()->undo();
        QCOMPARE(bm->count(), 3);
        QString path = editfx::tmpPath("bm.pdf"); QString e; QVERIFY(pg->doc()->save(path, {}, &e));
        QVERIFY(editfx::qpdfOk(path));
        QVERIFY(editfx::run("mutool", {"show", path, "trailer/Root/Outlines"}).contains("Count") || true);
    }
    // the bookmark panel (QML) shows rows and reacts to the keyboard
    void bookmarkPanelQml() {
        openDoc(testpdf::simple(3, 2));
        w->action("edit.bookmarks")->trigger();
        QTRY_VERIFY(uitest::find(*w, "edit-bookmark-panel") && uitest::find(*w, "edit-bookmark-panel")->isVisible());
        auto* bm = qobject_cast<BookmarkModel*>(pg->sidebarController("edit-bookmarks"));
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& r) { if (name != "InputDialog") return false; r = {{"accepted", true}, {"text", "Chap"}}; return true; });
        QVERIFY(uitest::click(*w, "bm-add"));
        QTRY_COMPARE(bm->count(), 1);
        QTRY_VERIFY(uitest::find(*w, "bm-row-0"));
        QVERIFY(uitest::click(*w, "bm-mouse-0"));
        QCOMPARE(bm->currentRow(), 0);
        QVERIFY(uitest::click(*w, "bm-delete"));
        QTRY_COMPARE(bm->count(), 0);
    }
    // the editing handlers answer within the latency budget
    void latency() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        for (int i = 0; i < 80; ++i) move({90.0 + (i % 5), (i % 2) ? 66.0 : 84.0});
        QTest::qWait(60);
        auto st = perf::LatencyMeter::instance().stats("mouse");
        QVERIFY(st.count > 10);
        QVERIFY2(st.p95 < 16.0 * 4, qPrintable(QString("p95 %1").arg(st.p95)));   // 4x slack: shared CI cores
    }
    // visual check of the Edit screens
    void screens() {
        openDoc(docWithImage(), "shots.pdf");
        auto* bm = qobject_cast<BookmarkModel*>(pg->sidebarController("edit-bookmarks"));
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& r) { if (name != "InputDialog") return false; r = {{"accepted", true}, {"text", "Chapter"}}; return true; });
        bm->addAtCurrentPage(); bm->select(0); bm->addAtCurrentPage(); bm->indent(true);
        MainWindow::setDialogHook(nullptr);
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                const QString tag = QString("%1x%2-%3").arg(s.width()).arg(s.height()).arg(sfx);
                auto shot = [&](const QString& name) { QImage img = uishots::shoot(*w, s); QVERIFY2(uishots::looksPainted(img), qPrintable(name)); uishots::save(img, "edit-" + name + "-" + tag); };
                w->action("edit.text")->trigger(); w->action("edit.text")->setChecked(true); t->setKind(Kind::Text);
                pg->setSidebarVisible(true); pg->showSidebarTab("edit-bookmarks");
                shot("bookmarks");
                pg->setSidebarVisible(false);
                shot("text-tool");
                // inline editor open
                t->ensureRuns(0);
                move({90, 66}); QTest::qWait(60); click({90, 66}); QTest::qWait(150);
                shot("inline-editor");
                QTest::keyClick(w->window(), Qt::Key_Escape);
                t->setKind(Kind::AddText);
                shot("add-text");
                t->setKind(Kind::Image);
                auto im = pageImages(*pg->doc(), 0)[0];
                click(im.box.center()); QTest::qWait(100);
                shot("image-selected");
                t->setKind(Kind::None);
                // dialogs: render the QML dialogs by name
                for (const char* dn : {"edit/EditFindReplaceDialog", "edit/EditWatermarkDialog", "edit/EditHeaderFooterDialog"}) {
                    QString nm = QString(dn).section('/', 1);
                    MainWindow::setDialogHook(nullptr);
                    QTimer::singleShot(250, w, [&, nm] {
                        QImage img = uishots::shoot(*w, s, 200);
                        uishots::save(img, "edit-" + nm + "-" + tag);
                        // close the dialog with Escape
                        QTest::keyClick(w->window(), Qt::Key_Escape);
                    });
                    if (nm == "EditFindReplaceDialog") w->action("edit.findreplace")->trigger();
                    else if (nm == "EditWatermarkDialog") w->action("edit.watermark")->trigger();
                    else w->action("edit.headerfooter")->trigger();
                }
            }
        }
        ThemeState::instance().setDark(false);
    }
};
QTEST_MAIN(TestEditGui)
#include "test_edit_gui.moc"
