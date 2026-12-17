#include "core/profile_data.h"
#include "core/sign_db.h"
#include <QTemporaryDir>
#include <QtTest>
using namespace folio;
using namespace folio::sign;
using namespace folio::profile;

class TestSignDb : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
private slots:
    void signatureLibrary_FR_STM_01() {
        Db db(dir.filePath("a/folio.db"));
        QVERIFY2(db.ok(), qPrintable(db.lastError()));
        SignatureRec r; r.name = "Mine"; r.kind = "signature"; r.source = "drawn"; r.svg = "<svg/>"; r.png = "PNGDATA"; r.width = 120; r.height = 40;
        QString a = db.addSignature(r);
        r.name = "Second"; r.source = "typed"; r.svg.clear();
        QString b = db.addSignature(r);
        r.name = "JD"; r.kind = "initials";
        QString c = db.addSignature(r);
        QCOMPARE(db.signatures().size(), 3);
        QCOMPARE(db.signatures("signature").size(), 2);
        QVERIFY(db.defaultSignature("signature")->id == a);        // first of its kind is the default
        QVERIFY(db.defaultSignature("initials")->id == c);
        db.setDefaultSignature(b);
        QVERIFY(db.signature(b)->isDefault && !db.signature(a)->isDefault);
        QVERIFY(db.signature(c)->isDefault);                        // other kind untouched
        db.renameSignature(a, "Work");
        QCOMPARE(db.signature(a)->name, QString("Work"));
        QCOMPARE(db.signature(a)->png, QByteArray("PNGDATA"));
        db.removeSignature(b);
        QVERIFY(db.defaultSignature("signature")->id == a);         // default moves on
        // persists across reopen
        { Db again(dir.filePath("a/folio.db")); QCOMPARE(again.signatures().size(), 2); }
    }
    void stampLibrary_FR_STM_07() {
        Db db(dir.filePath("b.db"));
        StampRec s; s.name = "Urgent"; s.kind = "text"; s.payload["text"] = "URGENT";
        QString a = db.addStamp(s); s.name = "Seen"; QString b = db.addStamp(s);
        QCOMPARE(db.stamps().size(), 2);
        db.moveStamp(b, -1);
        QCOMPARE(db.stamps().first().id, b);
        db.renameStamp(a, "Rush");
        QCOMPARE(db.stamps().last().name, QString("Rush"));
        QCOMPARE(db.stamps().last().payload["text"].toString(), QString("URGENT"));
        db.removeStamp(a);
        QCOMPARE(db.stamps().size(), 1);
        db.setNote("sigNote", "1"); QCOMPARE(db.note("sigNote"), QString("1"));
    }
    void profileStore_FR_FRM_20() {
        Db db(dir.filePath("c.db"));
        Store st(db);
        QString id = st.create("Personal", defaultPresets());
        auto p = *st.get(id);
        QVERIFY(p.isDefault);
        QVERIFY(p.fields.size() >= 15);
        st.setValue(id, "first_name", "Ada");
        st.setValue(id, "birth_date", "1815-12-10");
        QCOMPARE(st.get(id)->value("first_name"), QString("Ada"));
        FieldDef d; d.label = "Date of birth"; d.type = "date";
        QString key = st.addField(id, d, "x");
        QCOMPARE(key, QString("date_of_birth"));
        QCOMPARE(st.addField(id, d), QString("date_of_birth_2"));
        st.moveField(id, "first_name", 1);
        QCOMPARE(st.get(id)->fields[1].key, QString("first_name"));
        QString id2 = st.create("Company", {"company"});
        QVERIFY(!st.get(id2)->isDefault);
        st.setDefault(id2);
        QVERIFY(st.defaultProfile()->id == id2);
        st.remove(id2);
        QVERIFY(st.defaultProfile()->id == id);                      // default falls back
        QVERIFY(validate("date", "1815-13-40") != "");
        QVERIFY(validate("date", "1815-12-10").isEmpty());
        QVERIFY(validate("email", "a@b.co").isEmpty() && !validate("email", "ab").isEmpty());
    }
    void localAutofillMatching_FR_FRM_10() {
        Db db(dir.filePath("d.db"));
        Store st(db);
        QString id = st.create("P", defaultPresets());
        st.setValue(id, "first_name", "Ada"); st.setValue(id, "last_name", "Lovelace"); st.setValue(id, "birth_date", "1815-12-10");
        st.setValue(id, "postal_code", "20100"); st.setValue(id, "email", "ada@example.org"); st.setValue(id, "country", "Italy");
        auto p = *st.get(id);
        QList<Candidate> c = {
            {"a", "Given name", "text", {}}, {"b", "Cognome", "text", {}}, {"c", "Date of birth (dd/mm/yyyy)", "date", {}},
            {"d", "ZIP code", "text", {}}, {"e", "E-mail address", "text", {}}, {"f", "Favourite colour", "text", {}},
            {"g", "Country", "choice", {"France", "Italy"}}, {"h", "Surname of the applicant", "text", {}}};
        auto m = match(c, p);
        QCOMPARE(m[0].profileKey, QString("first_name")); QCOMPARE(m[0].value, QString("Ada"));
        QCOMPARE(m[1].profileKey, QString("last_name"));
        QCOMPARE(m[2].profileKey, QString("birth_date")); QCOMPARE(m[2].value, QString("10/12/1815"));
        QCOMPARE(m[3].value, QString("20100"));
        QCOMPARE(m[4].value, QString("ada@example.org"));
        QVERIFY(m[5].profileKey.isEmpty()); QVERIFY(m[5].confidence < kThreshold);
        QCOMPARE(m[6].value, QString("Italy"));
        QVERIFY(m[0].level == "high");
        QCOMPARE(tokens("firstName_2"), (QStringList{"first", "name"}));
    }
};
QTEST_GUILESS_MAIN(TestSignDb)
#include "test_sign_db.moc"
