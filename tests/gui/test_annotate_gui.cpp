// Annotate area on the Qt Quick shell: tools by mouse, QML inspector / list / editors / mini bar, saved-PDF oracles, screenshots.
#include "annotate_fixtures.h"
#include "features/annotate_ctrl.h"
#include "features/annotate_edit.h"
#include "features/annotate_inspector.h"
#include "features/annotate_list.h"
#include "features/annotate_minibar.h"
#include "features/annotate_tools.h"
#include "uishots.h"
#include "ui/actionlist.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/qmlregister.h"
#include "ui/textselect.h"
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QQmlProperty>
#include <QQuickItem>
#include <QtTest>
using namespace folio;
using namespace folio::annot;

namespace {
void collect(QQuickItem* it, const QString& name, QList<QQuickItem*>& out) {
    if (it->objectName() == name) out << it;
    for (QQuickItem* c : it->childItems()) collect(c, name, out);
}
}

class TestAnnotateGui : public QObject {
    Q_OBJECT
    MainWindow* w = nullptr;
    DocumentPage* pg = nullptr;
    AnnotController* c = nullptr;
    DocView* v = nullptr;

    void openDoc(int pages = 1, int rot = 0, const QString& name = "a.pdf") {
        QList<testpdf::PageSpec> ps;
        for (int i = 0; i < pages; ++i) { testpdf::PageSpec p; p.lines << "Hello annotated world" << "Second line of text here" << "Third line"; p.rotate = rot; ps << p; }
        pg = w->openFile(testpdf::writeTemp(testpdf::build(ps), name));
        QVERIFY(pg);
        c = AnnotController::of(pg); QVERIFY(c);
        v = pg->view();
        w->setMode(Mode::Annotate);
        v->setFitMode(DocView::FitMode::Page);
        QTest::qWait(250);
    }
    QPoint sc(int page, QPointF pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    void drag(int page, QPointF a, QPointF b, Qt::KeyboardModifiers m = {}, int steps = 6, int wait = 0) {
        QQuickWindow* q = w->window();
        QTest::mousePress(q, Qt::LeftButton, m, sc(page, a));
        for (int i = 1; i <= steps; ++i) { QTest::mouseMove(q, sc(page, a + (b - a) * (double(i) / steps))); if (wait) QTest::qWait(wait); }
        QTest::mouseRelease(q, Qt::LeftButton, m, sc(page, b));
    }
    void click(int page, QPointF a, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(w->window(), Qt::LeftButton, m, sc(page, a)); }
    void tool(const char* id) { w->action(QString("annotate.") + id)->trigger(); }
    QVector<Spec> all(int page = 0) { return list(*pg->doc(), page); }
    QList<QQuickItem*> items(const char* name, bool visibleOnly = true) {
        QList<QQuickItem*> out; collect(w->window()->contentItem(), name, out);
        if (visibleOnly) out.erase(std::remove_if(out.begin(), out.end(), [](QQuickItem* i) { return !i->isVisible(); }), out.end());
        return out;
    }
    QQuickItem* item(const char* name) { auto l = items(name); return l.value(0); }
    void clickItem(QQuickItem* it) { QVERIFY(it); QTest::mouseClick(w->window(), Qt::LeftButton, {}, uitest::centerOf(it)); }
    InspectorController* insp() { return pg->data<InspectorController>("annotate-inspector"); }

private slots:
    void initTestCase() { registerQmlTypes(); w = new MainWindow; w->show(); QTest::qWait(100); }     // one engine: ThemeState is a singleton instance
    void cleanupTestCase() { delete w; w = nullptr; }
    void init() { w->resize(1200, 900); w->setMode(Mode::View); ThemeState::instance().setDark(false); perf::LatencyMeter::instance().reset(); MainWindow::setDialogHook({}); MainWindow::setFileHook({}); }
    void cleanup() { MainWindow::setDialogHook({}); MainWindow::setFileHook({}); for (auto* p : w->pages()) w->closeDocument(p, false); }

    void commandsAndPanes_FR_ANN_all() {
        openDoc();
        for (const char* id : {"select", "highlight", "underline", "strikeout", "squiggly", "note", "textbox", "rect", "ellipse", "line", "arrow", "polyline", "pen", "marker", "eraser", "link", "cut", "paste", "duplicate", "delete", "front", "forward", "backward", "back", "rotate", "flatten", "exportflat", "author", "list", "options", "align-left", "align-hcenter", "align-right", "align-top", "align-vcenter", "align-bottom", "distribute-h", "distribute-v"})
            QVERIFY2(w->action(QString("annotate.") + id), id);
        QCOMPARE(pg->activeInspector(), QString("annotate"));
        bool hasTab = false;
        for (const QVariant& t : pg->sidebarTabs()) hasTab = hasTab || t.toMap().value("id").toString() == "annotations";
        QVERIFY(hasTab);
        QVERIFY(!w->action("annotate.rect")->shortcut().isEmpty());
        QVERIFY(!w->action("annotate.rect")->toolTip().isEmpty());
        QVERIFY(v->tool());
        // the toolbar groups the markup tools and the shape + pen tools (Draw) in dropdowns
        int menus = 0;
        auto* tb = w->toolbar(Mode::Annotate);
        for (int i = 0; i < tb->rowCount(); ++i) if (tb->data(tb->index(i), ActionList::KindRole).toString() == "menu") ++menus;
        QCOMPARE(menus, 2);                                                    // Markup and Draw (shapes + pens)
        w->setMode(Mode::View);
        QVERIFY(!v->tool());
        QVERIFY(pg->activeInspector().isEmpty());
    }
    void shapesByMouse_FR_ANN_04() {
        for (int rot : {0, 90}) {
            openDoc(1, rot, QString("r%1.pdf").arg(rot));
            QSizeF ps = pg->doc()->pageSize(0);
            QPointF a(ps.width() * 0.2, ps.height() * 0.3), b(ps.width() * 0.5, ps.height() * 0.45);
            tool("rect");
            drag(0, a, b);
            auto l = all();
            QCOMPARE(l.size(), 1);
            QCOMPARE(l[0].type, Type::Square);
            QVERIFY2(qAbs(l[0].rect.left() - a.x()) < 3 && qAbs(l[0].rect.top() - a.y()) < 3 && qAbs(l[0].rect.right() - b.x()) < 3 && qAbs(l[0].rect.bottom() - b.y()) < 3, qPrintable(QString("rot %1: %2,%3 %4x%5").arg(rot).arg(l[0].rect.left()).arg(l[0].rect.top()).arg(l[0].rect.width()).arg(l[0].rect.height())));
            QCOMPARE(c->selection().size(), 1);
            QVERIFY(w->action("annotate.select")->isChecked());          // one-shot tools return to Select
            tool("ellipse");
            drag(0, QPointF(300, 500), QPointF(400, 540), Qt::ShiftModifier);
            l = all();
            QCOMPARE(l.size(), 2);
            QVERIFY(qAbs(l[1].rect.width() - l[1].rect.height()) < 3);
            tool("line"); drag(0, QPointF(100, 400), QPointF(200, 440), Qt::ShiftModifier);
            tool("arrow"); drag(0, QPointF(100, 450), QPointF(220, 450));
            l = all();
            QCOMPARE(l.size(), 4);
            QCOMPARE(l[2].type, Type::Line);
            QVERIFY(qAbs(l[2].points[1].y() - l[2].points[0].y()) < 0.01 || qAbs(qAbs(l[2].points[1].y() - l[2].points[0].y()) - qAbs(l[2].points[1].x() - l[2].points[0].x())) < 0.5);
            QCOMPARE(l[3].lineEnd, 5);
            QString path = annfix::save(*pg->doc(), "gui-shapes.pdf");
            QVERIFY(annfix::qpdfOk(path));
            w->closeDocument(pg, false);
        }
    }
    void polylineAndPen_FR_ANN_04_05() {
        openDoc();
        tool("polyline");
        click(0, {100, 300}); click(0, {160, 340}); click(0, {220, 300});
        QTest::mouseDClick(w->window(), Qt::LeftButton, {}, sc(0, {260, 340}));
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::PolyLine);
        QVERIFY(l[0].points.size() >= 3);
        tool("pen");
        drag(0, {100, 400}, {200, 450}, {}, 20);
        drag(0, {100, 460}, {200, 480}, {}, 20);
        tool("marker");
        drag(0, {100, 500}, {250, 500}, {}, 20);
        l = all();
        QCOMPARE(l.size(), 4);                                           // pen & marker are sticky: one ink per stroke
        QCOMPARE(l[1].type, Type::Ink);
        QVERIFY(l[3].opacity < 0.9);
        QVERIFY(qAbs(l[3].width - 14) < 0.5);
    }
    void eraserRemovesOnlyFreehandStrokes_FR_ANN_05() {
        openDoc();
        tool("rect"); drag(0, {300, 200}, {400, 260});
        tool("pen");
        drag(0, {100, 400}, {200, 400}, {}, 20);
        drag(0, {100, 440}, {200, 440}, {}, 20);
        QCOMPARE(all().size(), 3);
        tool("eraser");
        click(0, {150, 400});                                            // a click on a stroke removes it
        QCOMPARE(all().size(), 2);
        click(0, {350, 230});                                            // the rectangle is not a freehand stroke: it stays
        QCOMPARE(all().size(), 2);
        drag(0, {100, 440}, {200, 440}, {}, 10);                         // dragging over a stroke removes it too
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::Square);
        pg->doc()->undo();                                               // each removal is an undo step
        QCOMPARE(all().size(), 2);
    }
    void alignAndDistribute_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 100}, {140, 130});
        tool("rect"); drag(0, {200, 160}, {260, 200});
        tool("rect"); drag(0, {400, 300}, {430, 350});
        QCOMPARE(all().size(), 3);
        c->setSelection({refOf(all()[0])});
        QVERIFY(!c->alignSelected(Align::Left));                         // one annotation: nothing to align to
        c->selectAll(0);
        QVERIFY(c->alignSelected(Align::Left));
        for (const Spec& s : all()) QVERIFY2(qAbs(s.rect.left() - 100) < 1.5, "left edges aligned");
        c->selectAll(0);
        QVERIFY(c->alignSelected(Align::Bottom));
        const double bottom = all()[0].rect.bottom();
        for (const Spec& s : all()) QVERIFY(qAbs(s.rect.bottom() - bottom) < 1.5);
        c->selectAll(0);
        QVERIFY(c->alignSelected(Align::DistributeV));                   // the vertical gaps become equal
        auto l = all();
        std::sort(l.begin(), l.end(), [](const Spec& a, const Spec& b) { return a.rect.top() < b.rect.top(); });
        QVERIFY(qAbs((l[1].rect.top() - l[0].rect.bottom()) - (l[2].rect.top() - l[1].rect.bottom())) < 1.5);
        pg->doc()->undo();
        pg->doc()->undo();
        pg->doc()->undo();
        QVERIFY(qAbs(all()[0].rect.left() - 100) < 1.5 && qAbs(all()[1].rect.left() - 200) < 1.5);   // undone back to the drawn positions
    }
    void selectMoveResizeDelete_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QCOMPARE(all().size(), 1);
        tool("select");
        c->clearSelection();
        const int hist = pg->doc()->historyPosition();
        click(0, {125, 300});
        QCOMPARE(c->selection().size(), 1);
        perf::LatencyMeter::instance().reset();
        drag(0, {125, 300}, {165, 330}, {}, 24, 10);
        QCOMPARE(pg->doc()->historyPosition(), hist + 1);             // exactly one edit for the whole drag
        auto l = all();
        QVERIFY2(qAbs(l[0].rect.left() - 140) < 2 && qAbs(l[0].rect.top() - 330) < 2, qPrintable(QString("%1,%2").arg(l[0].rect.left()).arg(l[0].rect.top())));
        auto st = perf::LatencyMeter::instance().stats("annot");
        QVERIFY(st.count >= 10);
        qInfo() << "annot drag p95 ms" << st.p95 << "max" << st.max;
        QVERIFY2(st.p95 < 16.0, qPrintable(QString("p95 %1").arg(st.p95)));
        QRectF r = l[0].rect;
        QPointF br = r.bottomRight() + QPointF(1, 1);
        drag(0, br, br + QPointF(40, 20), {}, 10);
        l = all();
        QVERIFY2(qAbs(l[0].rect.width() - (r.width() + 40)) < 3 && qAbs(l[0].rect.height() - (r.height() + 20)) < 3, qPrintable(QString("%1x%2").arg(l[0].rect.width()).arg(l[0].rect.height())));
        v->forceActiveFocus();
        QTest::keyClick(w->window(), Qt::Key_Right);
        QTest::keyClick(w->window(), Qt::Key_Delete);
        QCOMPARE(all().size(), 0);
        w->action("edit.undo")->trigger();
        QCOMPARE(all().size(), 1);
    }
    void multiSelectAndZOrder_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        tool("ellipse"); drag(0, {300, 300}, {400, 360});
        c->clearSelection();
        click(0, {100, 330});
        click(0, {300, 330}, Qt::ShiftModifier);
        QCOMPARE(c->selection().size(), 2);
        c->reorderSelected(ZOrder::ToBack);
        QCOMPARE(all().size(), 2);
        c->clearSelection();
        drag(0, {50, 250}, {450, 400}, Qt::ControlModifier);          // rubber band
        QCOMPARE(c->selection().size(), 2);
        c->rotateSelected();
        QCOMPARE(c->selection().size(), 2);
        w->action("annotate.duplicate")->trigger();                   // duplicate keeps both and selects the copies
        QCOMPARE(all().size(), 4);
        QCOMPARE(c->selection().size(), 2);
    }
    void contextMenuOnAnnotation_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        c->clearSelection();
        QObject* menu = nullptr;
        connect(v, &DocView::contextMenuRequested, this, [&](QObject* m, const QPointF&) { menu = m; });
        QTest::mouseClick(w->window(), Qt::RightButton, {}, sc(0, {125, 300}));
        QVERIFY(menu);
        QCOMPARE(c->selection().size(), 1);                            // the right-clicked annotation gets selected
        auto* al = qobject_cast<ActionList*>(menu);
        QVERIFY(al);
        QStringList texts;
        for (QAction* a : al->actions()) texts << a->text();
        QVERIFY2(texts.contains("Delete") && texts.contains("Bring to front") && texts.contains("Rotate 90°"), qPrintable(texts.join(",")));
        for (QAction* a : al->actions()) if (a->text() == "Delete") a->trigger();
        QCOMPARE(all().size(), 0);
    }
    void markupFromSelection_FR_ANN_01() {
        openDoc();
        auto* ts = pg->data<TextSelection>("text-selection");
        auto lines = pg->doc()->textLines(0);
        QVERIFY(lines.size() >= 2);
        drag(0, lines[0].box.topLeft() + QPointF(1, 3), lines[0].box.bottomRight() - QPointF(1, 3), {}, 8);
        QVERIFY(ts->hasSelection());
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-minibar"), 2000);              // floating mini-toolbar
        QQuickItem* btn = item("mini-underline");
        QVERIFY(btn);
        clickItem(btn);
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::Underline);
        QVERIFY(l[0].quads[0].boundingRect().intersects(lines[0].box));
        QVERIFY(!ts->hasSelection());
        QTRY_VERIFY_WITH_TIMEOUT(!item("annot-minibar"), 2000);
        // sticky highlighter: select text twice, each selection is highlighted automatically
        tool("highlight");
        drag(0, lines[1].box.topLeft() + QPointF(1, 3), lines[1].box.bottomRight() - QPointF(1, 3), {}, 8);
        QTRY_COMPARE_WITH_TIMEOUT(all().size(), 2, 2000);
        drag(0, lines[2].box.topLeft() + QPointF(1, 3), lines[2].box.bottomRight() - QPointF(1, 3), {}, 8);
        QTRY_COMPARE_WITH_TIMEOUT(all().size(), 3, 2000);
        QCOMPARE(all()[2].type, Type::Highlight);
        QVERIFY(w->action("annotate.highlight")->isChecked());                       // stays on
        QString path = annfix::save(*pg->doc(), "gui-markup.pdf");
        QVERIFY(annfix::qpdfOk(path));
        QString txt = annfix::run("pdftotext", {path, "-"});
        QVERIFY(txt.contains("Hello annotated world"));
    }
    void noteEditor_FR_ANN_02() {
        openDoc();
        tool("note");
        click(0, {300, 300});
        QCOMPARE(all().size(), 1);
        QCOMPARE(all()[0].type, Type::Text);
        QVERIFY(!all()[0].author.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-note-edit"), 2000);
        QQuickItem* ed = item("annot-note-edit");
        QVERIFY(ed);
        QTRY_VERIFY_WITH_TIMEOUT(ed->hasActiveFocus(), 2000);
        ed->setProperty("text", "Check this paragraph");
        QTest::keyClick(w->window(), Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(all()[0].contents, QString("Check this paragraph"), 2000);
        QVERIFY(all()[0].modified.isValid());
        QTRY_VERIFY_WITH_TIMEOUT(!item("annot-note-edit"), 2000);
        QString path = annfix::save(*pg->doc(), "gui-note.pdf");
        QVERIFY(annfix::qpdfOk(path));
        QVERIFY(annfix::run("mutool", {"show", path, "trailer"}).size() > 0);
    }
    void noteDeleteButton_FR_ANN_02() {
        openDoc();
        tool("note");
        click(0, {300, 300});
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-note-delete"), 2000);
        clickItem(item("annot-note-delete"));
        QTRY_COMPARE_WITH_TIMEOUT(all().size(), 0, 2000);
    }
    void textBox_FR_ANN_03() {
        openDoc();
        tool("textbox");
        drag(0, {100, 300}, {320, 360});
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-inline-edit"), 2000);
        QQuickItem* ed = item("annot-inline-edit");
        QTRY_VERIFY_WITH_TIMEOUT(ed->hasActiveFocus(), 2000);
        QCOMPARE(all().size(), 0);                                      // nothing stored until the text is committed
        ed->setProperty("text", "Typed into the box");
        QTest::keyClick(w->window(), Qt::Key_Return, Qt::ControlModifier);
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::FreeText);
        QCOMPARE(l[0].contents, QString("Typed into the box"));
        QVERIFY(!item("annot-inline-edit"));
        // double-click re-opens, Esc cancels
        tool("select");
        click(0, {200, 330});
        QTest::mouseDClick(w->window(), Qt::LeftButton, {}, sc(0, {200, 330}));
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-inline-edit"), 2000);
        ed = item("annot-inline-edit");
        QCOMPARE(ed->property("text").toString(), QString("Typed into the box"));
        ed->setProperty("text", "changed");
        QTest::keyClick(w->window(), Qt::Key_Escape);
        QCOMPARE(all()[0].contents, QString("Typed into the box"));
        QVERIFY(!item("annot-inline-edit"));
        // focus loss commits (click elsewhere on the page)
        QTest::mouseDClick(w->window(), Qt::LeftButton, {}, sc(0, {200, 330}));
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-inline-edit"), 2000);
        item("annot-inline-edit")->setProperty("text", "committed by focus loss");
        v->forceActiveFocus();
        QTRY_COMPARE_WITH_TIMEOUT(all()[0].contents, QString("committed by focus loss"), 2000);
        QString path = annfix::save(*pg->doc(), "gui-textbox.pdf");
        QVERIFY(annfix::qpdfOk(path));
        QVERIFY(annfix::run("pdftotext", {path, "-"}).contains("committed by focus loss"));
    }
    void copyPasteAcrossTabs_FR_ANN_06() {
        openDoc(1, 0, "tab1.pdf");
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QCOMPARE(c->selection().size(), 1);
        w->action("edit.copy")->trigger();
        QVERIFY(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasFormat(kClipboardMime));
        auto* first = pg;
        openDoc(1, 90, "tab2.pdf");
        QVERIFY(pg != first);
        QCOMPARE(all().size(), 0);
        w->action("annotate.paste")->trigger();
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::Square);
        QCOMPARE(c->selection().size(), 1);
        w->action("annotate.paste")->trigger();
        QCOMPARE(all().size(), 2);
        QVERIFY(all()[1].rect.topLeft() != all()[0].rect.topLeft());
    }
    void annotationsList_FR_ANN_07() {
        openDoc(3);
        auto onPage = [&](int pgIdx) { v->goToPage(pgIdx); QTest::qWait(150); };
        onPage(0); tool("rect"); drag(0, {100, 300}, {200, 360});
        onPage(1); tool("ellipse"); drag(1, {100, 300}, {200, 360});
        onPage(2); tool("rect"); drag(2, {100, 300}, {200, 360});
        auto* list = pg->data<AnnotListModel>("annotate-list");
        QVERIFY(list);
        QTRY_VERIFY_WITH_TIMEOUT(!list->scanning() && list->totalCount() == 3, 3000);
        QCOMPARE(list->rowCount(), 3);
        list->setFilters("circle", QString(), 0);
        QCOMPARE(list->rowCount(), 1);
        list->setFilters(QString(), QString(), 3);
        QCOMPARE(list->rowCount(), 1);
        list->setFilters(QString(), QString(), 0);
        // the panel shows one row per annotation; clicking a row jumps and selects
        pg->setSidebarVisible(true); pg->showSidebarTab("annotations");
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-tree"), 3000);
        list->select(2);
        QCOMPARE(c->selection().size(), 1);
        QCOMPARE(c->selection()[0].page, 2);
        QCOMPARE(list->data(list->index(2), AnnotListModel::SelectedRole).toBool(), true);
        list->selectAllListed();
        QCOMPARE(c->selection().size(), 3);
        list->select(0);
        list->select(2, 2);                                                // Shift extends
        QCOMPARE(c->selection().size(), 3);
        // bulk delete through the panel button
        list->selectAllListed();
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-delete-selected") && item("annot-delete-selected")->isEnabled(), 2000);
        clickItem(item("annot-delete-selected"));
        QCOMPARE(all(0).size() + all(1).size() + all(2).size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(list->totalCount(), 0, 3000);
    }
    void inspector_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QVERIFY(insp());
        QTRY_VERIFY_WITH_TIMEOUT(items("annot-swatch").size() == 6, 3000);
        clickItem(items("annot-swatch")[2]);
        QCOMPARE(all()[0].color.name(), markupPalette()[2].name());
        QCOMPARE(insp()->colour().name(), markupPalette()[2].name());
        // opacity (controller path as the slider uses) is applied once, as one undo step
        const int hist = pg->doc()->historyPosition();
        insp()->setOpacityPct(30); insp()->setOpacityPct(40);
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(all()[0].opacity - 0.4) < 0.02, 2000);
        QCOMPARE(pg->doc()->historyPosition(), hist + 1);
        insp()->setWidth(5);
        insp()->setDash(1);
        insp()->setFillOn(true);
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(all()[0].width - 5) < 0.01 && all()[0].dash == Dash::Dashed && all()[0].fill.isValid(), 2000);
        // the comment field
        QQuickItem* te = item("annot-inspector-text");
        QVERIFY(te);
        te->forceActiveFocus();
        te->setProperty("text", "A comment");
        QTRY_COMPARE_WITH_TIMEOUT(all()[0].contents, QString("A comment"), 3000);
        QString path = annfix::save(*pg->doc(), "gui-inspector.pdf");
        QVERIFY(annfix::qpdfOk(path));
    }
    void inspectorDefaultsForTools_FR_ANN_06() {
        openDoc();
        c->clearSelection();
        tool("textbox");
        QVERIFY(insp()->showFont());
        insp()->setFontSize(20);
        insp()->flush();
        QCOMPARE(StyleState::instance().fontSize, 20.0);
        insp()->setBold(true);
        QVERIFY(StyleState::instance().bold);
        tool("pen");
        QVERIFY(!insp()->showOpacity());
        QVERIFY(insp()->showWidth());
        tool("link");
        QVERIFY(!insp()->showColour());
        StyleState::instance().bold = false; StyleState::instance().fontSize = 14;
    }
    void colourDialogFromInspector_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QString seen;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& res) {
            seen = name;
            res = {{"accepted", true}, {"color", QColor(10, 20, 30)}};
            return true;
        });
        insp()->chooseColour();
        QCOMPARE(seen, QString("annotate/AnnotColorDialog"));
        QCOMPARE(all()[0].color.name(), QColor(10, 20, 30).name());
    }
    void linkTool_FR_ANN_10() {
        openDoc(2);
        QVariantMap seenProps;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap& props, QVariantMap& res) {
            if (name != "annotate/AnnotLinkDialog") return false;
            seenProps = props;
            res = {{"accepted", true}, {"kind", "url"}, {"uri", "example.org"}, {"page", 1}};
            return true;
        });
        tool("link");
        drag(0, {100, 300}, {220, 330});
        QCOMPARE(all().size(), 1);
        QCOMPARE(all()[0].type, Type::Link);
        QCOMPARE(all()[0].uri, QString("https://example.org"));
        QCOMPARE(seenProps.value("pageCount").toInt(), 2);
        MainWindow::setDialogHook([&](const QString&, const QVariantMap&, QVariantMap& res) { res = {{"accepted", true}, {"kind", "page"}, {"uri", ""}, {"page", 2}}; return true; });
        tool("link");
        drag(0, {100, 400}, {220, 430});
        QCOMPARE(all().size(), 2);
        QCOMPARE(all()[1].destPage, 1);
        // cancelled dialog creates nothing
        MainWindow::setDialogHook([&](const QString&, const QVariantMap&, QVariantMap& res) { res = {{"accepted", false}}; return true; });
        tool("link");
        drag(0, {100, 500}, {220, 530});
        QCOMPARE(all().size(), 2);
        QVERIFY(annfix::qpdfOk(annfix::save(*pg->doc(), "gui-links.pdf")));
    }
    void flattenCommand_FR_ANN_09() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& res) {
            if (name != "MessageDialog") return false;
            res = {{"accepted", true}, {"button", int(QMessageBox::Ok)}};
            return true;
        });
        w->action("annotate.flatten")->trigger();
        QCOMPARE(all().size(), 0);
        w->action("edit.undo")->trigger();
        QCOMPARE(all().size(), 1);
        // declined: nothing happens
        MainWindow::setDialogHook([&](const QString&, const QVariantMap&, QVariantMap& res) { res = {{"accepted", false}, {"button", int(QMessageBox::Cancel)}}; return true; });
        w->action("annotate.flatten")->trigger();
        QCOMPARE(all().size(), 1);
    }
    void exportFlattenedCopy_FR_ANN_09() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        const QString out = QDir::temp().filePath("folio-annot-flat-copy.pdf");
        QFile::remove(out);
        MainWindow::setFileHook([&](const QString& kind, const QString&, const QString&) { return kind == "save" ? QStringList{out} : QStringList{}; });
        w->action("annotate.exportflat")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(out), 10000);
        QTest::qWait(200);
        QVERIFY(annfix::qpdfOk(out));
        QCOMPARE(all().size(), 1);                                          // the open document keeps its annotation
    }
    void authorCommand_FR_ANN_08() {
        openDoc();
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& res) {
            if (name != "InputDialog") return false;
            res = {{"accepted", true}, {"text", "Test Author"}};
            return true;
        });
        w->action("annotate.author")->trigger();
        QCOMPARE(author(), QString("Test Author"));
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QCOMPARE(all()[0].author, QString("Test Author"));
    }
    void keyboardToolShortcutsAndEscape_FR_ANN_06() {
        openDoc();
        QVERIFY(w->action("annotate.select")->isChecked());
        tool("rect");
        QVERIFY(w->action("annotate.rect")->isChecked());
        v->forceActiveFocus();
        QTest::keyClick(w->window(), Qt::Key_Escape);                          // Esc returns to Select
        QVERIFY(w->action("annotate.select")->isChecked());
        // the dropdown button shows the icon of its active tool
        tool("ellipse");
        auto* tb = w->toolbar(Mode::Annotate);
        QString icon;
        for (int i = 0; i < tb->rowCount(); ++i) if (tb->data(tb->index(i), ActionList::KindRole).toString() == "menu" && tb->data(tb->index(i), ActionList::TextRole).toString() == "Draw") icon = tb->data(tb->index(i), ActionList::IconRole).toString();
        QCOMPARE(icon, QString("circle"));
    }
    void toolbarColourButton_FR_ANN_01() {
        openDoc();
        tool("highlight");
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-colour-button"), 2000);
        clickItem(item("annot-colour-button"));
        QTest::qWait(250);
        QTest::keyClick(w->window(), Qt::Key_Escape);
        QCOMPARE(StyleState::instance().markupColor.name(), markupPalette()[0].name());
    }
    void screenshots_() {
        openDoc(2);
        auto lines = pg->doc()->textLines(0);
        pg->setSidebarVisible(false);
        tool("rect"); drag(0, {100, 300}, {260, 380});
        tool("ellipse"); drag(0, {300, 300}, {400, 360});
        tool("highlight");
        drag(0, lines[0].box.topLeft() + QPointF(1, 3), lines[0].box.bottomRight() - QPointF(1, 3), {}, 8);
        QTRY_COMPARE_WITH_TIMEOUT(all().size(), 3, 2000);
        tool("note"); click(0, {420, 120});
        QTRY_VERIFY_WITH_TIMEOUT(item("annot-note-edit"), 2000);
        item("annot-note-edit")->setProperty("text", "Please double-check this figure against the source.");
        QTest::keyClick(w->window(), Qt::Key_Return, Qt::ControlModifier);
        tool("select");
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                const QString nm = QString("%1x%2-%3").arg(s.width()).arg(s.height()).arg(sfx);
                w->resize(s.width(), s.height()); QTest::qWait(250);
                pg->setSidebarVisible(false);
                c->clearSelection(); tool("select");
                uishots::save(uishots::shoot(*w, s), "annotate-defaults-" + nm);
                click(0, {100, 340});                                          // rectangle selected: inspector with its properties
                QTest::qWait(150);
                uishots::save(uishots::shoot(*w, s), "annotate-selected-" + nm);
                // text box inspector + inline editor
                c->clearSelection(); tool("textbox");
                uishots::save(uishots::shoot(*w, s), "annotate-textbox-tool-" + nm);
                drag(0, {300, 450}, {480, 520});
                QTRY_VERIFY_WITH_TIMEOUT(item("annot-inline-edit"), 2000);
                item("annot-inline-edit")->setProperty("text", "Text box being typed");
                QTest::qWait(100);
                uishots::save(uishots::shoot(*w, s), "annotate-inline-" + nm);
                QTest::keyClick(w->window(), Qt::Key_Escape);
                // note popup
                c->clearSelection(); tool("select");
                for (const Spec& sp : all()) if (sp.type == Type::Text) emit c->noteEditRequested(refOf(sp));
                QTest::qWait(300);
                uishots::save(uishots::shoot(*w, s, 300), "annotate-note-" + nm);
                QTest::keyClick(w->window(), Qt::Key_Escape);
                QTest::qWait(100);
                // mini bar over a text selection
                tool("select");
                drag(0, lines[1].box.topLeft() + QPointF(1, 3), lines[1].box.bottomRight() - QPointF(1, 3), {}, 8);
                QTest::qWait(200);
                uishots::save(uishots::shoot(*w, s), "annotate-minibar-" + nm);
                pg->data<TextSelection>("text-selection")->clear();
                // annotations list in the sidebar, with a selection
                tool("select");
                pg->setSidebarVisible(true); pg->showSidebarTab("annotations");
                pg->data<AnnotListModel>("annotate-list")->rescanNow();
                pg->data<AnnotListModel>("annotate-list")->select(0);
                uishots::save(uishots::shoot(*w, s), "annotate-list-" + nm);
                c->clearSelection();
            }
        }
        ThemeState::instance().setDark(false);
    }
};
QTEST_MAIN(TestAnnotateGui)
#include "test_annotate_gui.moc"
