#include "core/fill_form.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fill;

class TestFillForm : public QObject {
    Q_OBJECT
    static const FormField* byName(const QVector<FormField>& v, const QString& n, int nth = 0) {
        for (const auto& f : v) if (f.name == n && nth-- == 0) return &f;
        return nullptr;
    }
    static double ink(const QImage& im) { qint64 n = 0; for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) if (qGray(im.pixel(x, y)) < 200) ++n; return double(n); }
private slots:
    void listsAllFieldTypes_FR_FRM_01() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        QVERIFY(d);
        auto f = listFields(*d);
        QCOMPARE(f.size(), 8);
        QCOMPARE(byName(f, "name")->type, FieldType::Text);
        QCOMPARE(byName(f, "name")->maxLen, 10);
        QCOMPARE(byName(f, "name")->tooltip, QString("Your full name"));
        QVERIFY(byName(f, "notes")->multiline);
        QCOMPARE(byName(f, "agree")->type, FieldType::Checkbox);
        QCOMPARE(byName(f, "agree")->exportValue, QString("Yes"));
        QCOMPARE(byName(f, "size")->type, FieldType::Radio);
        QCOMPARE(byName(f, "size", 1)->exportValue, QString("M"));
        auto* c = byName(f, "country");
        QCOMPARE(c->type, FieldType::Combo);
        QCOMPARE(c->options.size(), 3);
        QCOMPARE(c->options[2].value, QString("DE"));
        QCOMPARE(c->options[2].label, QString("Germany"));
        QCOMPARE(byName(f, "colors")->type, FieldType::List);
        QCOMPARE(byName(f, "go")->type, FieldType::Button);
        QCOMPARE(fieldCount(f), 7);
    }
    void fillTextAndUndo_FR_FRM_01() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        auto f = *byName(listFields(*d), "name");
        RenderOptions ro; ro.scale = 1.0;
        double before = ink(d->render(0, ro));
        QVERIFY(setValue(*d, f, "Alexander the Great"));   // maxlen 10 -> "Alexander "
        QCOMPARE(findField(*d, f.id)->value, QString("Alexander "));
        QVERIFY(ink(d->render(0, ro)) > before + 30);      // appearance regenerated
        QCOMPARE(d->undoLabel(), QString("Fill field"));
        d->undo();
        QCOMPARE(findField(*d, f.id)->value, QString());
        QVERIFY(!d->canUndo());
    }
    void checkboxRadioChoice_FR_FRM_01() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        auto all = listFields(*d);
        QVERIFY(setValue(*d, *byName(all, "agree"), "On"));
        QVERIFY(findField(*d, byName(all, "agree")->id)->checked);
        QVERIFY(setValue(*d, *byName(all, "size", 1), "M"));
        all = listFields(*d);
        QVERIFY(!byName(all, "size", 0)->checked);
        QVERIFY(byName(all, "size", 1)->checked);
        QVERIFY(setValue(*d, *byName(all, "size", 0), "S"));
        all = listFields(*d);
        QVERIFY(byName(all, "size", 0)->checked && !byName(all, "size", 1)->checked);
        QVERIFY(setValue(*d, *byName(all, "country"), "DE"));
        QCOMPARE(byName(listFields(*d), "country")->value, QString("DE"));
        QVERIFY(setValue(*d, *byName(all, "colors"), "Green"));
        QCOMPARE(byName(listFields(*d), "colors")->values, QStringList{"Green"});
        QVERIFY(!setValue(*d, *byName(all, "go"), "x"));   // push buttons are display only
    }
    void exportImportReset_FR_FRM_05() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        auto all = listFields(*d);
        setValues(*d, {{byName(all, "name")->id, "Ada"}, {byName(all, "agree")->id, "On"}, {byName(all, "size", 1)->id, "M"}}, "x");
        int steps = d->historyPosition();
        QCOMPARE(steps, 1);                                 // several fields = one undo step
        QJsonObject j = exportData(listFields(*d));
        QCOMPARE(j["version"].toInt(), 1);
        QCOMPARE(j["fields"].toObject()["name"].toString(), QString("Ada"));
        QCOMPARE(j["fields"].toObject()["agree"].toBool(), true);
        resetForm(*d);
        QCOMPARE(byName(listFields(*d), "name")->value, QString());
        QVERIFY(!byName(listFields(*d), "agree")->checked);
        auto r = importData(*d, j);
        QVERIFY(r.ok);
        QCOMPARE(r.applied, 3);
        QCOMPARE(byName(listFields(*d), "name")->value, QString("Ada"));
        QJsonObject bad; bad["version"] = 2;
        QVERIFY(!importData(*d, bad).ok);
        QJsonObject unk = j; QJsonObject fo = j["fields"].toObject(); fo["nope"] = "x"; unk["fields"] = fo;
        QVERIFY(importData(*d, unk).skipped.contains("nope"));
    }
    void flattenRemovesWidgets_FR_FRM_05() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        auto all = listFields(*d);
        setValue(*d, *byName(all, "name"), "Flat");
        setValue(*d, *byName(all, "agree"), "On");
        RenderOptions ro; ro.scale = 1.5;
        QImage before = d->render(0, ro);
        flatten(*d);
        QVERIFY(listFields(*d).isEmpty());
        QString out = QDir::tempPath() + "/fill-flat.pdf";
        QString err; QVERIFY(d->save(out, {}, &err));
        QImage after = d->render(0, ro);
        qInfo() << ink(before) << ink(after); QVERIFY(qAbs(ink(after) - ink(before)) / ink(before) < 0.15);   // looks the same
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QCOMPARE(q.exitCode(), 0);
        QProcess t; t.start("pdftotext", {out, "-"}); t.waitForFinished();
        QVERIFY(t.readAllStandardOutput().contains("Name"));
        d->undo();
        QCOMPARE(listFields(*d).size(), 8);
    }
    void rotatedPageGeometry_FR_FRM_01() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf(90)));
        auto f = *byName(listFields(*d), "name");
        // rotated 90: page space is 842 wide x 595 high; the field must lie inside it
        QVERIFY(QRectF(0, 0, 842, 595).contains(f.rect));
        QVERIFY(f.rect.width() < f.rect.height() + 1 || f.rect.height() < f.rect.width());
        QCOMPARE(qRound(f.rect.height()), 180);
    }
    void fixedFontSizeOnCreatedTextFields_FR_FRM_08() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 5)));
        auto mk = [&](const QString& nm, QRectF r, double fs) { FieldSpec s; s.tool = Tool::Text; s.page = 0; s.rect = r; s.name = nm; s.fontSize = fs; return s; };
        createField(*d, mk("Fixed", {100, 100, 200, 13}, 10));
        createField(*d, mk("Auto", {100, 130, 200, 13}, 0));
        const QString out = QDir::tempPath() + "/fill-fixed-font.pdf";
        QString err; QVERIFY(d->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--qdf", "--object-streams=disable", out, "-"}); QVERIFY(q.waitForFinished());
        const QByteArray bytes = q.readAllStandardOutput();
        QVERIFY(bytes.contains("/Helv 10 Tf"));                                // the fixed one keeps its size whatever the box height
        QVERIFY(bytes.contains("/Helv 0 Tf"));                                 // the other still follows the box
    }
    void authoringAllTools_FR_FRM_08_11_16() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 5)));
        QSet<QString> taken;
        auto mk = [&](Tool t, QRectF r, const QString& nm) { FieldSpec s; s.tool = t; s.page = 0; s.rect = r; s.name = nm; return s; };
        FieldSpec text = mk(Tool::Text, {100, 100, 160, 22}, "First"); text.tooltip = "tip";
        qint64 idText = createField(*d, text);
        QVERIFY(idText);
        FieldSpec dd = mk(Tool::Dropdown, {100, 140, 160, 22}, "Dd"); dd.options = {{"A", "a"}, {"B", "b"}};
        createField(*d, dd);
        FieldSpec ls = mk(Tool::Listbox, {100, 180, 140, 70}, "Ls"); ls.options = {{"X", "x"}, {"Y", "y"}};
        createField(*d, ls);
        createField(*d, mk(Tool::Checkbox, {100, 270, 16, 16}, "Chk"));
        createField(*d, mk(Tool::Radio, {100, 300, 16, 16}, "Grp"));
        createField(*d, mk(Tool::Radio, {130, 300, 16, 16}, "Grp"));
        createField(*d, mk(Tool::Button, {100, 330, 90, 26}, "Btn"));
        createField(*d, mk(Tool::Signature, {100, 370, 200, 50}, "Sig"));
        createField(*d, mk(Tool::Multiline, {100, 440, 200, 60}, "Ml"));
        auto all = listFields(*d);
        QCOMPARE(all.size(), 9);
        QCOMPARE(byName(all, "First")->tooltip, QString("tip"));
        QCOMPARE(byName(all, "Dd")->type, FieldType::Combo);
        QCOMPARE(byName(all, "Dd")->options.size(), 2);
        QCOMPARE(byName(all, "Ls")->type, FieldType::List);
        QCOMPARE(byName(all, "Grp", 0)->type, FieldType::Radio);
        QVERIFY(byName(all, "Grp", 1));
        QCOMPARE(byName(all, "Grp", 1)->exportValue, QString("Choice2"));
        QCOMPARE(byName(all, "Sig")->type, FieldType::Signature);
        QVERIFY(byName(all, "Ml")->multiline);
        QVERIFY(qAbs(byName(all, "First")->rect.x() - 100) < 0.5 && qAbs(byName(all, "First")->rect.y() - 100) < 0.5);
        QVERIFY(qAbs(byName(all, "First")->rect.height() - 22) < 0.5);
        // appearance rendered (border ink exists in the field area)
        RenderOptions ro; ro.scale = 2; ro.clip = QRectF(95, 95, 170, 32);
        QVERIFY(ink(d->render(0, ro)) > 50);
        // fill + persist + reopen
        QVERIFY(setValue(*d, *byName(all, "First"), "Hello"));
        QVERIFY(setValue(*d, *byName(all, "Chk"), "On"));
        QVERIFY(setValue(*d, *byName(all, "Grp", 1), "Choice2"));
        QString out = QDir::tempPath() + "/fill-author.pdf";
        QString err; QVERIFY(d->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QVERIFY2(q.exitCode() == 0, q.readAllStandardOutput() + q.readAllStandardError());
        QProcess m; m.start("mutool", {"info", out}); m.waitForFinished();
        QVERIFY(m.exitCode() == 0);
        QString e2; std::unique_ptr<PdfDoc> d2(PdfDoc::open(out, {}, &e2));
        QVERIFY(d2);
        auto a2 = listFields(*d2);
        QCOMPARE(a2.size(), 9);
        QCOMPARE(byName(a2, "First")->value, QString("Hello"));
        QVERIFY(byName(a2, "Chk")->checked);
        QVERIFY(byName(a2, "Grp", 1)->checked);
        // names
        QSet<QString> t = takenNames(*d);
        QCOMPARE(autoName(Tool::Text, "Date of birth:", t), QString("DateOfBirth"));
        QCOMPARE(autoName(Tool::Text, "", t), QString("Text1"));
        QCOMPARE(autoName(Tool::Text, "First", t), QString("First_2"));
        QString err2;
        QVERIFY(validName("First", t, "", &err2).isEmpty());
        QVERIFY(validName("a..b", t, "", &err2).isEmpty());
        QCOMPARE(validName(" New ", t, "", &err2), QString("New"));
    }
    void editExistingFields_FR_FRM_16() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        auto f = *byName(listFields(*d), "name");
        FieldPatch p; p.tooltip = QString("New tip"); p.required = true; p.maxLen = 5; p.readOnly = false;
        updateField(*d, f.id, p);
        auto g = *findField(*d, f.id);
        QCOMPARE(g.tooltip, QString("New tip"));
        QVERIFY(g.required);
        QCOMPARE(g.maxLen, 5);
        QString err;
        QVERIFY(!renameField(*d, f.id, "notes", &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(renameField(*d, f.id, "fullname", &err));
        QCOMPARE(findField(*d, f.id)->name, QString("fullname"));
        moveWidget(*d, f.id, QRectF(50, 60, 100, 30));
        auto m = *findField(*d, f.id);
        QVERIFY(qAbs(m.rect.x() - 50) < 0.5 && qAbs(m.rect.y() - 60) < 0.5 && qAbs(m.rect.width() - 100) < 0.5);
        FieldPatch q; q.multiline = true;
        updateField(*d, f.id, q);
        QVERIFY(findField(*d, f.id)->multiline);
        FieldPatch ch; ch.options = QVector<Option>{{"One", "1"}, {"Two", "2"}};
        auto c = *byName(listFields(*d), "country");
        updateField(*d, c.id, ch);
        QCOMPARE(findField(*d, c.id)->options.size(), 2);
        auto before = listFields(*d).size();
        auto rad = *byName(listFields(*d), "size", 1);
        deleteWidget(*d, rad.id);
        QCOMPARE(listFields(*d).size(), before - 1);
        QVERIFY(byName(listFields(*d), "size"));
        deleteWidget(*d, f.id);
        QVERIFY(!byName(listFields(*d), "fullname"));
        QString out = QDir::tempPath() + "/fill-edit.pdf";
        QVERIFY(d->save(out, {}, &err));
        QProcess qp; qp.start("qpdf", {"--check", out}); qp.waitForFinished();
        QVERIFY2(qp.exitCode() == 0, qp.readAllStandardOutput() + qp.readAllStandardError());
        for (int i = 0; i < 7; ++i) d->undo();
    }
    void tabOrderAndNav_FR_FRM_02() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::formPdf()));
        auto stops = tabOrder(listFields(*d));
        QStringList names; for (auto& s : stops) names << s.name;
        QCOMPARE(names, (QStringList{"name", "notes", "agree", "size", "country", "colors"}));   // top to bottom; radio once; button skipped
        QCOMPARE(nextStop(6, 5, 1), 0);
        QCOMPARE(nextStop(6, 0, -1), 5);
        QCOMPARE(nextStop(6, -1, -1), 5);
    }
};
QTEST_GUILESS_MAIN(TestFillForm)
#include "test_fill_form.moc"
