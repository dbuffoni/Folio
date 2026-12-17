#include "annotate_fixtures.h"
#include "features/annotate_ctrl.h"
#include "features/annotate_panels.h"
#include "features/annotate_tools.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/textselect.h"
#include <QApplication>
#include <QClipboard>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QToolButton>
#include <QSlider>
#include <QLineEdit>
#include <QMessageBox>
#include <QtTest>
using namespace folio;
using namespace folio::annot;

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
        QTest::qWait(150);
    }
    QPoint vp(int page, QPointF pt) { return v->toViewport(page, pt).toPoint(); }
    void drag(int page, QPointF a, QPointF b, Qt::KeyboardModifiers m = {}, int steps = 6, int wait = 0) {
        QWidget* q = v->viewport();
        QTest::mousePress(q, Qt::LeftButton, m, vp(page, a));
        for (int i = 1; i <= steps; ++i) { QTest::mouseMove(q, vp(page, a + (b - a) * (double(i) / steps))); if (wait) QTest::qWait(wait); }
        QTest::mouseRelease(q, Qt::LeftButton, m, vp(page, b));
    }
    void click(int page, QPointF a, Qt::KeyboardModifiers m = {}) {
        QWidget* q = v->viewport();
        QTest::mouseClick(q, Qt::LeftButton, m, vp(page, a));
    }
    void tool(const char* id) { w->action(QString("annotate.") + id)->trigger(); }
    QVector<Spec> all(int page = 0) { return list(*pg->doc(), page); }
    template <class W> W* findTop(const char* name) {
        for (QWidget* t : QApplication::allWidgets()) if (t->objectName() == name && t->isVisible()) if (auto* r = qobject_cast<W*>(t)) return r;
        return nullptr;
    }
private slots:
    void init() { w = new MainWindow; w->resize(1200, 900); w->show(); QVERIFY(QTest::qWaitForWindowExposed(w)); perf::LatencyMeter::instance().reset(); }
    void cleanup() { for (auto* p : w->pages()) w->closeDocument(p, false); delete w; w = nullptr; }

    void commandsAndPanes_FR_ANN_all() {
        openDoc();
        for (const char* id : {"select", "highlight", "underline", "strikeout", "squiggly", "note", "textbox", "rect", "ellipse", "line", "arrow", "polyline", "pen", "marker", "link", "cut", "paste", "delete", "front", "forward", "backward", "back", "rotate", "flatten", "exportflat", "author", "list"})
            QVERIFY2(w->action(QString("annotate.") + id), id);
        QCOMPARE(pg->activeInspector(), QString("annotate"));
        QVERIFY(pg->sidebarTab("annotations"));
        QVERIFY(!w->action("annotate.rect")->shortcut().isEmpty());
        QVERIFY(!w->action("annotate.rect")->toolTip().isEmpty());
        QVERIFY(v->tool());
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
            // Shift constrains to a square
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
        QTest::mouseDClick(v->viewport(), Qt::LeftButton, {}, vp(0, {260, 340}));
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
    void selectMoveResizeDelete_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QCOMPARE(all().size(), 1);
        tool("select");
        c->clearSelection();
        const int hist = pg->doc()->historyPosition();
        // click on the border selects
        click(0, {125, 300});
        QCOMPARE(c->selection().size(), 1);
        // drag-move by (40, 30)
        perf::LatencyMeter::instance().reset();
        drag(0, {125, 300}, {165, 330}, {}, 24, 10);
        QCOMPARE(pg->doc()->historyPosition(), hist + 1);             // exactly one edit for the whole drag
        auto l = all();
        QVERIFY2(qAbs(l[0].rect.left() - 140) < 2 && qAbs(l[0].rect.top() - 330) < 2, qPrintable(QString("%1,%2").arg(l[0].rect.left()).arg(l[0].rect.top())));
        auto st = perf::LatencyMeter::instance().stats("annot");
        QVERIFY(st.count >= 10);
        qInfo() << "annot drag p95 ms" << st.p95 << "max" << st.max;
        QVERIFY2(st.p95 < 16.0, qPrintable(QString("p95 %1").arg(st.p95)));
        // resize with the bottom-right handle
        QRectF r = l[0].rect;
        QPointF br = r.bottomRight() + QPointF(1, 1);
        drag(0, br, br + QPointF(40, 20), {}, 10);
        l = all();
        QVERIFY2(qAbs(l[0].rect.width() - (r.width() + 40)) < 3 && qAbs(l[0].rect.height() - (r.height() + 20)) < 3, qPrintable(QString("%1x%2").arg(l[0].rect.width()).arg(l[0].rect.height())));
        // keyboard: nudge then delete
        QTest::keyClick(v->viewport(), Qt::Key_Right);
        QTest::keyClick(v->viewport(), Qt::Key_Delete);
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
        // rubber band with Ctrl
        drag(0, {50, 250}, {450, 400}, Qt::ControlModifier);
        QCOMPARE(c->selection().size(), 2);
        c->rotateSelected();
        QCOMPARE(c->selection().size(), 2);
    }
    void markupFromSelection_FR_ANN_01() {
        openDoc();
        auto* ts = pg->data<TextSelection>("text-selection");
        auto lines = pg->doc()->textLines(0);
        QVERIFY(lines.size() >= 2);
        // select line 1 with the mouse (tool = Select -> empty space drag falls through to text selection)
        drag(0, lines[0].box.topLeft() + QPointF(1, 3), lines[0].box.bottomRight() - QPointF(1, 3), {}, 8);
        QVERIFY(ts->hasSelection());
        QTRY_VERIFY_WITH_TIMEOUT(findTop<QFrame>("annot-minibar"), 2000);              // floating mini-toolbar
        auto* mb = findTop<QFrame>("annot-minibar");
        auto* btn = mb->findChild<QToolButton*>("mini-underline");
        QVERIFY(btn);
        btn->click();
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::Underline);
        QVERIFY(l[0].quads[0].boundingRect().intersects(lines[0].box));
        QVERIFY(!ts->hasSelection());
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
        auto* ed = findTop<QPlainTextEdit>("annot-note-edit");
        QVERIFY(ed);
        ed->setPlainText("Check this paragraph");
        QTest::keyClick(ed, Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(all()[0].contents, QString("Check this paragraph"), 2000);
        QVERIFY(all()[0].modified.isValid());
    }
    void textBox_FR_ANN_03() {
        openDoc();
        tool("textbox");
        drag(0, {100, 300}, {320, 360});
        auto* ed = findTop<QPlainTextEdit>("annot-inline-edit");
        QVERIFY(ed);
        QCOMPARE(all().size(), 0);                                      // nothing stored until the text is committed
        ed->setPlainText("Typed into the box");
        QTest::keyClick(ed, Qt::Key_Return, Qt::ControlModifier);
        auto l = all();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::FreeText);
        QCOMPARE(l[0].contents, QString("Typed into the box"));
        // double-click re-opens, Esc cancels
        tool("select");
        click(0, {200, 330});
        QTest::mouseDClick(v->viewport(), Qt::LeftButton, {}, vp(0, {200, 330}));
        ed = findTop<QPlainTextEdit>("annot-inline-edit");
        QVERIFY(ed);
        ed->setPlainText("changed");
        QTest::keyClick(ed, Qt::Key_Escape);
        QCOMPARE(all()[0].contents, QString("Typed into the box"));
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
        // paste again in the same document: offset copy
        w->action("annotate.paste")->trigger();
        QCOMPARE(all().size(), 2);
        QVERIFY(all()[1].rect.topLeft() != all()[0].rect.topLeft());
    }
    void annotationsList_FR_ANN_07() {
        openDoc(3);
        tool("rect"); drag(0, {100, 300}, {200, 360});
        tool("ellipse"); drag(1, {100, 300}, {200, 360});
        tool("rect"); drag(2, {100, 300}, {200, 360});
        auto* lp = pg->sidebarTab("annotations")->findChild<QTreeWidget*>("annot-tree");
        QVERIFY(lp);
        auto* list = qobject_cast<AnnotListPane*>(pg->sidebarTab("annotations"));
        QVERIFY(list);
        QTRY_VERIFY_WITH_TIMEOUT(!list->scanning() && list->totalCount() == 3, 3000);
        QCOMPARE(list->rowCount(), 3);
        list->setFilters("circle", QString(), 0);
        QCOMPARE(list->rowCount(), 1);
        list->setFilters(QString(), QString(), 3);
        QCOMPARE(list->rowCount(), 1);
        list->setFilters(QString(), QString(), 0);
        // click a row: jumps and selects
        lp->topLevelItem(2)->setSelected(true);
        QCOMPARE(c->selection().size(), 1);
        QCOMPARE(c->selection()[0].page, 2);
        // bulk delete
        lp->selectAll();
        QCOMPARE(c->selection().size(), 3);
        for (auto* b : list->findChildren<QPushButton*>()) if (b->text().contains("Delete")) b->click();
        QCOMPARE(all(0).size() + all(1).size() + all(2).size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(list->totalCount(), 0, 3000);
    }
    void inspector_FR_ANN_06() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        auto* insp = pg->findChild<InspectorPane*>("annot-inspector");
        QVERIFY(insp);
        QVERIFY(insp->isVisible());
        // swatch click recolours the selection
        auto sw = insp->findChildren<QToolButton*>("annot-swatch");
        QCOMPARE(sw.size(), 6);
        sw[2]->click();
        QCOMPARE(all()[0].color.name(), markupPalette()[2].name());
        // opacity slider
        for (auto* s : insp->findChildren<QSlider*>()) s->setValue(40);
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(all()[0].opacity - 0.4) < 0.02, 2000);
        // contents
        auto* te = insp->findChild<QPlainTextEdit*>("annot-inspector-text");
        te->setPlainText("A comment");
        QTRY_COMPARE_WITH_TIMEOUT(all()[0].contents, QString("A comment"), 3000);
    }
    void linkTool_FR_ANN_10() {
        openDoc(2);
        QTimer::singleShot(300, [] { if (auto* d = QApplication::activeModalWidget()) { for (auto* e : d->findChildren<QLineEdit*>()) e->setText("example.org"); QMetaObject::invokeMethod(d, "accept"); } });
        tool("link");
        drag(0, {100, 300}, {220, 330});
        QTRY_VERIFY_WITH_TIMEOUT(all().size() == 1, 3000);
        QCOMPARE(all()[0].type, Type::Link);
        QCOMPARE(all()[0].uri, QString("https://example.org"));
    }
    void flattenCommand_FR_ANN_09() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {200, 360});
        QTimer::singleShot(300, [] { if (auto* d = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) d->button(QMessageBox::Yes)->click(); });
        w->action("annotate.flatten")->trigger();
        QCOMPARE(all().size(), 0);
        w->action("edit.undo")->trigger();
        QCOMPARE(all().size(), 1);
    }
    void screenshots_() {
        openDoc();
        tool("rect"); drag(0, {100, 300}, {260, 380});
        tool("highlight");
        auto lines = pg->doc()->textLines(0);
        drag(0, lines[0].box.topLeft() + QPointF(1, 3), lines[0].box.bottomRight() - QPointF(1, 3), {}, 8);
        QTest::qWait(200);
        tool("select");
        click(0, {100, 340});
        for (QSize s : {QSize(800, 600), QSize(1024, 700), QSize(1360, 860), QSize(1920, 1080)}) {
            w->resize(s); QTest::qWait(250);
            QVERIFY(w->grab().save(QString("/tmp/folio-annotate-%1x%2.png").arg(s.width()).arg(s.height())));
        }
    }
};
QTEST_MAIN(TestAnnotateGui)
#include "test_annotate_gui.moc"
