// Repeated outline edits and undo/redo must keep the document consistent (FR-EDT-11).
#include "core/edit_outline.h"
#include "edit_fixtures.h"
#include <QtTest>
using namespace folio;
using namespace folio::edit;

class TestEditStress : public QObject {
    Q_OBJECT
private slots:
    void outlineUndoLoop() {
        for (int it = 0; it < 40; ++it) {
            std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(4, 2)));
            QVector<BNode> t;
            Path p;
            p = addNode(t, p, "One", 0); saveOutline(*d, t); t = loadOutline(*d);
            p = addNode(t, {0}, "Two", 1); saveOutline(*d, t); t = loadOutline(*d);
            p = addNode(t, {1}, "Three", 2); saveOutline(*d, t); t = loadOutline(*d);
            Path q{1}; QVERIFY(indentNode(t, q)); saveOutline(*d, t); t = loadOutline(*d);
            q = {1}; QVERIFY(moveNode(t, q, -1)); saveOutline(*d, t); t = loadOutline(*d);
            QVERIFY(removeNode(t, {0})); saveOutline(*d, t);
            QCOMPARE(countAll(loadOutline(*d)), 2);
            d->undo();
            QCOMPARE(countAll(loadOutline(*d)), 3);
            d->undo(); d->undo();
            d->redo(); d->redo();
            QString f = editfx::tmpPath("s.pdf");
            QVERIFY(editfx::saveTo(d.get(), f));
            QVERIFY2(editfx::qpdfOk(f), qPrintable(QString("iteration %1").arg(it)));
        }
    }
};
QTEST_GUILESS_MAIN(TestEditStress)
#include "test_edit_stress.moc"
