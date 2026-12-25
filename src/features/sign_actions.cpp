// Sign / Initials / Date / Stamp toolbar groups and the custom-stamp library (dialogs are QML: qml/fillsign/).
#include "core/sign_library.h"
#include <QDir>
#include "features/fill_ctl.h"
#include "ui/textselect.h"
#include <QBuffer>
#include <QFileInfo>
#include <QJsonObject>

namespace folio::fillsign {
using namespace sign;

namespace {
QByteArray pngOf(const QImage& im) { QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return b; }

struct Builtin { const char* id; const char* en; QColor color; bool mark; };
const QList<Builtin>& builtins() {
    static const QList<Builtin> l = {
        {"approved", QT_TR_NOOP("APPROVED"), QColor(20, 120, 40), false}, {"rejected", QT_TR_NOOP("REJECTED"), QColor(190, 30, 30), false},
        {"draft", QT_TR_NOOP("DRAFT"), QColor(90, 90, 90), false}, {"confidential", QT_TR_NOOP("CONFIDENTIAL"), QColor(190, 30, 30), false},
        {"paid", QT_TR_NOOP("PAID"), QColor(20, 120, 40), false}, {"copy", QT_TR_NOOP("COPY"), QColor(30, 70, 170), false},
        {"final", QT_TR_NOOP("FINAL"), QColor(30, 70, 170), false}, {"notapproved", QT_TR_NOOP("NOT APPROVED"), QColor(190, 30, 30), false},
        {"check", QT_TR_NOOP("Check mark"), QColor(17, 17, 17), true}, {"cross", QT_TR_NOOP("Cross"), QColor(17, 17, 17), true},
        {"dot", QT_TR_NOOP("Dot"), QColor(17, 17, 17), true}};
    return l;
}
Art builtinArt(const Builtin& b) {
    if (b.mark) return mark(b.id, b.color, 14);
    return textStamp(QObject::tr(b.en), b.color, true, true, 30);
}
FillController* cur(MainWindow& w) { return controller(w.current()); }
}

Art customStampArt(const StampRec& r) {
    if (r.kind == "text") {
        const auto& p = r.payload;
        return textStamp(p.value("text").toString(), QColor(p.value("color").toString("#000000")), p.value("bold").toBool(true), p.value("border").toBool(true), 30);
    }
    return fromImage(QImage::fromData(r.png), r.payload.value("height").toDouble(30));
}

void stampFromImageFile(MainWindow& w, const QString& file) {
    QImage im(file);
    if (im.isNull()) { w.error(QObject::tr("The image could not be read.")); return; }
    im = cropToContent(im.convertToFormat(QImage::Format_ARGB32));
    StampRec r; r.name = QFileInfo(file).completeBaseName(); r.kind = "image";
    r.payload = QJsonObject{{"height", 40}};
    r.png = pngOf(im);
    db().addStamp(r);
    w.toast(QObject::tr("Stamp \u201c%1\u201d saved.").arg(r.name));
}

bool stampFromSelection(MainWindow& w, FillController* c) {
    auto* sel = c->page->data<TextSelection>("text-selection");
    QList<SelectedPage> pages = sel ? sel->pages() : QList<SelectedPage>();
    if (pages.isEmpty() || pages[0].rects.isEmpty()) { w.toast(QObject::tr("Select some text on the page first.")); return false; }
    QRectF u;
    for (const QRectF& r : pages[0].rects) u = u.isNull() ? r : u.united(r);
    u.adjust(-2, -2, 2, 2);
    RenderOptions ro; ro.scale = 4; ro.clip = u; ro.annotations = false;
    QImage im = c->page->doc()->render(pages[0].page, ro);
    im = removeBackground(im, 235);
    StampRec r; r.name = pages[0].text.simplified().left(24); if (r.name.isEmpty()) r.name = QObject::tr("Selection");
    r.kind = "selection";
    r.payload = QJsonObject{{"height", qMin(60.0, u.height())}};
    r.png = pngOf(cropToContent(im));
    db().addStamp(r);
    w.toast(QObject::tr("Stamp \u201c%1\u201d saved.").arg(r.name));
    return true;
}

void installSignActions(MainWindow& w, ActionList* signMenu, ActionList* dateMenu, ActionList* stampsMenu) {
    ActionList* tools = w.menu("tools");
    auto ks = [](Qt::Key k) { return QKeySequence(Qt::CTRL | Qt::ALT | k); };
    auto mk = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, const QString& tip, ActionList* menu) {
        QAction* a = w.addCommand(id, text, icon, sc, menu ? menu : tools);
        a->setToolTip(sc.isEmpty() ? tip : tip + " (" + sc.toString(QKeySequence::NativeText) + ")");
        return a;
    };
    // ---- Sign / Initials (one click = default signature; first use creates one, FR-STM-09) ----
    QAction* sig[2] = {nullptr, nullptr};
    int n = 0;
    for (QString kind : {QString("signature"), QString("initials")}) {
        const bool ini = kind == "initials";
        QAction* a = mk(ini ? "sign.initials" : "sign.sign", ini ? QObject::tr("&Initials") : QObject::tr("&Sign"), ini ? "pen-line" : "signature",
                        ks(ini ? Qt::Key_N : Qt::Key_S), ini ? QObject::tr("Place your initials (first use creates them)") : QObject::tr("Place your signature (first use creates one)"), nullptr);
        QObject::connect(a, &QAction::triggered, &w, [&w, kind] {
            auto* c = cur(w); if (!c) return;
            auto def = db().defaultSignature(kind);
            if (!def) {
                QString id = createSignatureDialog(w, kind);
                if (id.isEmpty()) return;
                beginSignature(c, id);
            } else beginSignature(c, def->id);
        });
        sig[n++] = a;
    }
    // saved signatures: pick one, create, manage
    {
        ActionList* menu = signMenu;
        menu->setObjectName("sign-menu");
        QAction* s0 = sig[0]; QAction* s1 = sig[1];
        auto* holder = new QObject(&w);
        QObject::connect(menu, &ActionList::aboutToShow, &w, [&w, menu, holder, s0, s1] {
            menu->clear();
            qDeleteAll(holder->children());
            menu->addAction(s0); menu->addAction(s1); menu->addSeparator();
            auto add = [&](const QString& text, const QString& icon, std::function<void()> fn, const QString& id = {}) {
                auto* a = new QAction(text, holder);
                if (!icon.isEmpty()) a->setProperty("iconName", icon);
                if (!id.isEmpty()) a->setObjectName(id);
                QObject::connect(a, &QAction::triggered, &w, fn);
                menu->addAction(a);
            };
            for (const auto& r : db().signatures())
                add(r.isDefault ? QObject::tr("%1 (default)").arg(r.name) : r.name, r.kind == "initials" ? "pen-line" : "signature",
                    [&w, id = r.id] { if (auto* c = cur(w)) beginSignature(c, id); });
            if (!menu->isEmpty()) menu->addSeparator();
            add(QObject::tr("Create signature\u2026"), "plus", [&w] {
                QString id = createSignatureDialog(w, "signature");
                if (!id.isEmpty()) if (auto* c = cur(w)) beginSignature(c, id);
            });
            add(QObject::tr("Create initials\u2026"), "plus", [&w] {
                QString id = createSignatureDialog(w, "initials");
                if (!id.isEmpty()) if (auto* c = cur(w)) beginSignature(c, id);
            });
            add(QObject::tr("Manage signatures\u2026"), "settings", [&w] { manageSignaturesDialog(w); });
            add(QObject::tr("Import library\u2026"), "upload", [&w] { if (auto* a = w.action("sign.import")) a->trigger(); });
            add(QObject::tr("Export library\u2026"), "download", [&w] { if (auto* a = w.action("sign.export")) a->trigger(); });
        });
        menu->prepare();
        // every entry is also a command (palette)
        QAction* mng = w.addCommand("sign.manage", QObject::tr("Manage &signatures\u2026"), "settings", QKeySequence(), tools, false);
        QObject::connect(mng, &QAction::triggered, &w, [&w] { manageSignaturesDialog(w); });
        QAction* exp = w.addCommand("sign.export", QObject::tr("E&xport signature library\u2026"), "download", QKeySequence(), tools, false);
        QObject::connect(exp, &QAction::triggered, &w, [&w] {
            const QString f = w.saveFileName(QObject::tr("Export signature library"), QDir::homePath() + "/folio-signatures.json", QObject::tr("Folio signature library (*.json)"));
            if (f.isEmpty()) return;
            QString err;
            if (!sign::exportLibrary(db(), f, &err)) w.error(QObject::tr("Folio could not write the library."), err);
            else w.toast(QObject::tr("Signature library exported"));
        });
        QAction* imp = w.addCommand("sign.import", QObject::tr("&Import signature library\u2026"), "upload", QKeySequence(), tools, false);
        QObject::connect(imp, &QAction::triggered, &w, [&w] {
            const QString f = w.openFileName(QObject::tr("Import signature library"), QObject::tr("Folio signature library (*.json)"));
            if (f.isEmpty()) return;
            QString err; sign::LibraryCounts c;
            if (!sign::importLibrary(db(), f, &c, &err)) { w.error(QObject::tr("Folio could not import the library."), err); return; }
            w.toast(QObject::tr("Imported %1 signatures and %2 stamps (%3 already there)").arg(c.signatures).arg(c.stamps).arg(c.skipped));
        });
        QAction* cs = w.addCommand("sign.create", QObject::tr("&Create signature\u2026"), "plus", QKeySequence(), tools);
        QObject::connect(cs, &QAction::triggered, &w, [&w] { QString id = createSignatureDialog(w, "signature"); if (!id.isEmpty()) if (auto* c = cur(w)) beginSignature(c, id); });
        QAction* ci = w.addCommand("sign.createinitials", QObject::tr("Create &initials\u2026"), "plus", QKeySequence(), tools);
        QObject::connect(ci, &QAction::triggered, &w, [&w] { QString id = createSignatureDialog(w, "initials"); if (!id.isEmpty()) if (auto* c = cur(w)) beginSignature(c, id); });
    }
    // ---- Date ----
    {
        QAction* a = mk("sign.date", QObject::tr("&Date"), "calendar-days", ks(Qt::Key_E), QObject::tr("Place today's date"), nullptr);
        ActionList* menu = dateMenu;
        menu->addAction(a);
        menu->addSeparator();
        struct F { const char* id; DateFormat f; QString name; };
        QList<F> fs = {{"iso", DateFormat::Iso, QObject::tr("ISO (2025-03-31)")}, {"dmy", DateFormat::Dmy, QObject::tr("DD/MM/YYYY")},
                       {"mdy", DateFormat::Mdy, QObject::tr("MM/DD/YYYY")}, {"long", DateFormat::Long, QObject::tr("Long (31 March 2025)")}};
        auto place = [&w](DateFormat f) {
            auto* c = cur(w); if (!c) return;
            QString t = dateText(QDate::currentDate(), f);
            db().setNote("date-format", QString::number(int(f)));
            beginStamp(c, textStamp(t, QColor(17, 17, 17), false, false, 20), "Date", t);
        };
        for (const auto& f : fs) {
            QAction* it = mk(QString("sign.date.") + f.id, f.name, "calendar-days", QKeySequence(), QObject::tr("Place today's date as %1").arg(f.name), menu);
            QObject::connect(it, &QAction::triggered, &w, [place, fmt = f.f] { place(fmt); });
        }
        QObject::connect(a, &QAction::triggered, &w, [place] { place(DateFormat(db().note("date-format", "0").toInt())); });
    }
    // ---- Stamps ----
    {
        ActionList* menu = stampsMenu;                // a top-level menu of the Fill & Sign toolbar
        menu->setObjectName("sign-stamp-menu");
        for (const auto& b : builtins()) {
            QAction* it = mk(QString("stamp.") + b.id, QObject::tr(b.en), b.mark ? (QString(b.id) == "check" ? "check" : QString(b.id) == "cross" ? "x" : "circle") : "stamp", QKeySequence(), QObject::tr("Place the stamp %1").arg(QObject::tr(b.en)), menu);
            QObject::connect(it, &QAction::triggered, &w, [&w, b] {
                if (auto* c = cur(w)) { db().setNote("last-stamp", QString("b:") + b.id); beginStamp(c, builtinArt(b), "Stamp", QObject::tr(b.en)); }
            });
        }
        menu->addSeparator();
        QAction* t = mk("stamp.newtext", QObject::tr("New text stamp\u2026"), "type", QKeySequence(), QObject::tr("Create a custom text stamp"), menu);
        QObject::connect(t, &QAction::triggered, &w, [&w] { createTextStampDialog(w); });
        QAction* im = mk("stamp.newimage", QObject::tr("Stamp from image\u2026"), "image", QKeySequence(), QObject::tr("Create a custom stamp from an image file"), menu);
        QObject::connect(im, &QAction::triggered, &w, [&w] {
            QString f = w.openFileName(QObject::tr("Choose an image"), QObject::tr("Images (*.png *.jpg *.jpeg)"));
            if (!f.isEmpty()) stampFromImageFile(w, f);
        });
        QAction* se = mk("stamp.newselection", QObject::tr("Save selection as stamp"), "scissors", QKeySequence(), QObject::tr("Turn the selected text of the page into a custom stamp"), menu);
        QObject::connect(se, &QAction::triggered, &w, [&w] { if (auto* c = cur(w)) stampFromSelection(w, c); });
        QAction* mg = mk("stamp.manage", QObject::tr("Manage stamps\u2026"), "settings", QKeySequence(), QObject::tr("Rename, delete or reorder custom stamps"), menu);
        QObject::connect(mg, &QAction::triggered, &w, [&w] { manageStampsDialog(w); });
        menu->addSeparator();
        // custom stamps are appended each time the menu opens
        auto* holder = new QObject(&w);
        auto dyn = std::make_shared<QList<QPointer<QAction>>>();
        QObject::connect(menu, &ActionList::aboutToShow, &w, [&w, menu, holder, dyn] {
            for (auto& a : *dyn) if (a) { menu->removeAction(a); a->deleteLater(); }
            dyn->clear();
            for (const auto& r : db().stamps()) {
                auto* it = new QAction(r.name, holder);
                it->setProperty("iconName", "stamp");
                QObject::connect(it, &QAction::triggered, &w, [&w, r] { if (auto* c = cur(w)) { db().setNote("last-stamp", "c:" + r.id); beginStamp(c, customStampArt(r), "Stamp", r.name); } });
                menu->addAction(it);
                dyn->append(it);
            }
        });
        // Ctrl+Alt+M places the stamp used last (APPROVED the first time)
        QAction* a = mk("sign.stamp", QObject::tr("Sta&mp (last used)"), "stamp", ks(Qt::Key_M), QObject::tr("Place the stamp used last"), nullptr);
        QObject::connect(a, &QAction::triggered, &w, [&w] {
            auto* c = cur(w); if (!c) return;
            const QString last = db().note("last-stamp", "b:approved");
            if (last.startsWith("c:")) for (const auto& r : db().stamps()) if (r.id == last.mid(2)) { beginStamp(c, customStampArt(r), "Stamp", r.name); return; }
            for (const auto& b : builtins()) if (last == QString("b:") + b.id) { beginStamp(c, builtinArt(b), "Stamp", QObject::tr(b.en)); return; }
            beginStamp(c, builtinArt(builtins().first()), "Stamp", QObject::tr(builtins().first().en));
        });
    }
}

} // namespace folio::fillsign
