// Visual verification of the Fill & Sign screens at the four reference sizes, light and dark.
// `FOLIO_SHOTS_DIR=/tmp/shots-fillsign build/test_fillsign_shots` writes the PNGs.
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/themestate.h"
#include <QPainter>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

namespace folio::fillsign { sign::Art customStampArt(const sign::StampRec& r); }
class TestFillSignShots : public QObject {
    Q_OBJECT
    std::unique_ptr<MainWindow> w;
    QString suffix;
    QSize size;
    DocumentPage* openDoc(const QByteArray& pdf, const QString& name, Mode m) {
        for (auto* pg : w->pages()) w->closeDocument(pg, false);
        auto* p = w->openFile(testpdf::writeTemp(pdf, name));
        w->setMode(m);
        p->view()->setFitMode(DocView::FitMode::Width);
        return p;
    }
    void snap(const QString& name) {
        QImage img = uishots::shoot(*w, size, 500);
        QVERIFY2(uishots::looksPainted(img), qPrintable(name));
        uishots::save(img, QString("%1-%2x%3-%4").arg(name).arg(size.width()).arg(size.height()).arg(suffix));
    }
    /// Shoots `name` while the QML dialog (identified by an item inside it) is open, then closes it.
    struct Shot {
        TestFillSignShots* t; QString probe, name; std::function<void()> prep; QTimer timer; bool fired = false;
        Shot(TestFillSignShots* tt, const QString& pr, const QString& n, std::function<void()> p = {}) : t(tt), probe(pr), name(n), prep(std::move(p)) {
            QObject::connect(&timer, &QTimer::timeout, [this] {
                if (fired || !fstest::vis(*t->w, probe)) return;
                fired = true;
                QTimer::singleShot(200, [this] {
                    if (prep) prep();
                    t->snap(name);
                    if (!fstest::click(*t->w, "dialog-reject")) fstest::click(*t->w, "dialog-accept");
                });
            });
            timer.start(20);
        }
    };
    void drawStrokes() {
        auto* pad = fstest::vis(*w, "sig-pad");
        if (!pad) return;
        for (int s = 0; s < 2; ++s) {
            QPointF o = pad->mapToScene(QPointF(30, 50 + s * 45));
            QTest::mousePress(w->window(), Qt::LeftButton, {}, o.toPoint());
            for (int i = 1; i < 40; ++i) QTest::mouseMove(w->window(), (o + QPointF(i * 6, 18 * std::sin(i / 3.0 + s))).toPoint());
            QTest::mouseRelease(w->window(), Qt::LeftButton, {}, (o + QPointF(240, 0)).toPoint());
        }
    }
    /// Offscreen QTest::mouseMove does not produce hover events for Qt Quick items: send the hover to the canvas directly.
    static void hover(DocView* v, QPoint scenePos) {
        QPointF local = v->mapFromScene(scenePos);
        QHoverEvent he(QEvent::HoverMove, local, local, QPointF());
        QCoreApplication::sendEvent(v, &he);
    }
    static void seedDb() {
        for (auto& s : db().signatures()) db().removeSignature(s.id);
        for (auto& s : db().stamps()) db().removeStamp(s.id);
        for (const char* n : {"Ada Lovelace", "A.L."}) {
            sign::SignatureRec r; r.name = n; r.kind = QString(n) == "A.L." ? "initials" : "signature"; r.source = "typed";
            auto a = sign::fromText(n, sign::handwritingFonts().value(2), Qt::black, 40);
            r.svg = sign::toSvg(a);
            QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); sign::rasterize(a, 3).save(&buf, "PNG"); r.png = b;
            r.width = a.size.width(); r.height = a.size.height();
            db().addSignature(r);
        }
        sign::StampRec st; st.name = "RECEIVED"; st.kind = "text"; st.payload = QJsonObject{{"text", "RECEIVED"}};
        { QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); sign::rasterize(customStampArt(st), 3).save(&buf, "PNG"); st.png = b; }
        db().addStamp(st);
        db().setNote("visual-signature-note", "1");
        for (auto& p : profiles().profiles()) profiles().remove(p.id);
        QString id = profiles().create("Me", {"identity", "address", "contacts"});
        profiles().setValue(id, "full_name", "Ada Lovelace"); profiles().setValue(id, "first_name", "Ada");
        profiles().setValue(id, "last_name", "Lovelace"); profiles().setValue(id, "email", "ada@example.org"); profiles().setValue(id, "city", "London");
        invalidateProfile();
    }
private slots:
    void initTestCase() { registerQmlTypes(); w = std::make_unique<MainWindow>(); w->show(); }
    void cleanupTestCase() { ThemeState::instance().setDark(false); w.reset(); }

    void screens() {
        seedDb();
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            suffix = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                size = s;
                w->resize(s.width(), s.height());
                // 1. filling an AcroForm: in-place editor
                {
                    auto* p = openDoc(fillfx::formPdf(), "shots-form.pdf", Mode::FillSign);
                    auto* c = controller(p);
                    QTest::qWait(300); c->form->refreshNow();
                    snap("fill-form");
                    fill::FormField nf; for (auto& f : c->form->allFields()) if (f.name == "name") nf = f;
                    QTest::mouseClick(w->window(), Qt::LeftButton, {}, p->view()->mapToScene(p->view()->toViewport(nf.page, nf.rect.center())).toPoint());
                    QTest::qWait(200);
                    for (QChar ch : QString("Ada Lov")) QTest::keyClick(w->window(), ch.toLatin1());
                    snap("fill-editor");
                    c->form->closeEditor(false);
                    // 2. auto-fill panel
                    w->action("profile.autofill")->trigger();
                    QTest::qWait(200);
                    snap("fill-autofill");
                }
                // 3. place a signature
                {
                    auto* p = openDoc(testpdf::simple(2, 20), "shots-sign.pdf", Mode::FillSign);
                    auto* c = controller(p);
                    QTest::qWait(300);
                    beginSignature(c, db().signatures()[0].id);
                    QSizeF ps = p->doc()->pageSize(0);
                    QPoint g = p->view()->mapToScene(p->view()->toViewport(0, QPointF(ps.width() * 0.4, ps.height() * 0.3))).toPoint();
                    hover(p->view(), g);
                    QTest::qWait(100);
                    snap("sign-ghost");
                    QTest::mouseClick(w->window(), Qt::LeftButton, {}, p->view()->mapToScene(p->view()->toViewport(0, QPointF(ps.width() * 0.45, ps.height() * 0.35))).toPoint());
                    QTest::qWait(150);
                    snap("sign-placed");
                    c->place->cancel();
                }
                // 4. authoring: properties of a selected field, and detection on a flat form
                {
                    auto* p = openDoc(fillfx::flatFormPdf(), "shots-flat.pdf", Mode::Edit);
                    auto* c = controller(p);
                    QTest::qWait(300);
                    w->action("author.detect")->trigger();
                    QTest::qWait(300);
                    snap("author-detect");
                    c->author->createProposals({0, 1});
                    c->form->refreshNow();
                    auto fs = c->form->allFields();
                    if (!fs.isEmpty()) c->author->select(fs[0].id);
                    QTest::qWait(300);
                    snap("author-props");
                    w->action("author.toggle")->setChecked(false);
                }
                // 5. dialogs
                {
                    openDoc(testpdf::simple(1, 10), "shots-dlg.pdf", Mode::FillSign);
                    QTest::qWait(200);
                    { Shot s(this, "sig-tab-draw", "dlg-signature-draw", [this] { drawStrokes(); QTest::qWait(150); }); createSignatureDialog(*w, "signature"); }
                    { Shot s(this, "sig-tab-draw", "dlg-signature-type", [this] { fstest::click(*w, "sig-tab-type"); auto* t = fstest::vis(*w, "sig-type-text"); if (t) t->setProperty("text", "Ada Lovelace"); QTest::qWait(200); }); createSignatureDialog(*w, "signature"); }
                    { Shot s(this, "sig-tab-draw", "dlg-signature-image", [this] { fstest::click(*w, "sig-tab-image"); QTest::qWait(150); }); createSignatureDialog(*w, "initials"); }
                    { Shot s(this, "sig-list", "dlg-signatures", {}); manageSignaturesDialog(*w); }
                    { Shot s(this, "stamp-text", "dlg-stamp-text", [this] { auto* t = fstest::vis(*w, "stamp-text"); if (t) t->setProperty("text", "RECEIVED"); QTest::qWait(200); }); createTextStampDialog(*w); }
                    { Shot s(this, "stamp-list", "dlg-stamps", {}); manageStampsDialog(*w); }
                    { Shot s(this, "profile-list", "dlg-profiles", {}); editProfilesDialog(*w); }
                }
            }
        }
    }
};
QTEST_MAIN(TestFillSignShots)
#include "test_fillsign_shots.moc"
