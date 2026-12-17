// Sign / Initials / Date / Stamp toolbar groups, the custom-stamp library and its dialogs.
#include "features/fill_ctl.h"
#include "ui/icons.h"
#include "ui/textselect.h"
#include <QBuffer>
#include <QCheckBox>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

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
Art customArt(const StampRec& r) {
    if (r.kind == "text") {
        const auto& p = r.payload;
        return textStamp(p.value("text").toString(), QColor(p.value("color").toString("#000000")), p.value("bold").toBool(true), p.value("border").toBool(true), 30);
    }
    return fromImage(QImage::fromData(r.png), r.payload.value("height").toDouble(30));
}
FillController* cur(MainWindow& w) { return controller(w.current()); }
}

void createTextStampDialog(QWidget* parent) {
    QDialog dlg(parent);
    dlg.setObjectName("stamp-text-dialog");
    dlg.setWindowTitle(QObject::tr("New text stamp"));
    auto* f = new QFormLayout(&dlg);
    auto* text = new QLineEdit; text->setObjectName("stamp-text"); text->setAccessibleName(QObject::tr("Stamp text"));
    auto* bold = new QCheckBox(QObject::tr("&Bold")); bold->setChecked(true);
    auto* border = new QCheckBox(QObject::tr("B&order")); border->setChecked(true);
    QColor color(190, 30, 30);
    auto* colBtn = new QPushButton(QObject::tr("C&olour\u2026")); colBtn->setObjectName("stamp-colour");
    auto* preview = new QLabel; preview->setMinimumHeight(60); preview->setAlignment(Qt::AlignCenter);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Save)->setObjectName("stamp-save");
    f->addRow(QObject::tr("&Text"), text); f->addRow(bold); f->addRow(border); f->addRow(colBtn); f->addRow(preview); f->addRow(bb);
    auto upd = [&] {
        bool ok = !text->text().trimmed().isEmpty();
        bb->button(QDialogButtonBox::Save)->setEnabled(ok);
        if (!ok) { preview->setPixmap({}); return; }
        preview->setPixmap(QPixmap::fromImage(rasterize(textStamp(text->text().trimmed(), color, bold->isChecked(), border->isChecked(), 30), 2)));
    };
    upd();
    QObject::connect(text, &QLineEdit::textChanged, &dlg, [&](const QString&) { upd(); });
    QObject::connect(bold, &QCheckBox::toggled, &dlg, [&](bool) { upd(); });
    QObject::connect(border, &QCheckBox::toggled, &dlg, [&](bool) { upd(); });
    QObject::connect(colBtn, &QPushButton::clicked, &dlg, [&] { QColor c = QColorDialog::getColor(color, &dlg); if (c.isValid()) { color = c; upd(); } });
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    StampRec r;
    r.name = text->text().trimmed(); r.kind = "text";
    r.payload = QJsonObject{{"text", r.name}, {"color", color.name()}, {"bold", bold->isChecked()}, {"border", border->isChecked()}};
    r.png = pngOf(rasterize(customArt(r), 3));
    db().addStamp(r);
}

void manageStampsDialog(QWidget* parent) {
    QDialog dlg(parent);
    dlg.setObjectName("stamp-manage");
    dlg.setWindowTitle(QObject::tr("Custom stamps"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* list = new QListWidget; list->setObjectName("stamp-list"); list->setIconSize(QSize(160, 40)); list->setAccessibleName(QObject::tr("Custom stamps"));
    lay->addWidget(list);
    auto* row = new QHBoxLayout;
    QPushButton *ren = new QPushButton(QObject::tr("&Rename\u2026")), *del = new QPushButton(QObject::tr("&Delete")),
                *up = new QPushButton(QObject::tr("Move &up")), *dn = new QPushButton(QObject::tr("Move do&wn"));
    ren->setObjectName("stamp-rename"); del->setObjectName("stamp-delete"); up->setObjectName("stamp-up"); dn->setObjectName("stamp-down");
    for (auto* b : {ren, del, up, dn}) row->addWidget(b);
    lay->addLayout(row);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(close, &QDialogButtonBox::clicked, &dlg, &QDialog::accept);
    lay->addWidget(close);
    auto fill = [&](const QString& select = {}) {
        list->clear();
        for (const auto& r : db().stamps()) {
            auto* it = new QListWidgetItem(QIcon(QPixmap::fromImage(QImage::fromData(r.png))), r.name);
            it->setData(Qt::UserRole, r.id); list->addItem(it);
            if (r.id == select) list->setCurrentItem(it);
        }
        if (!list->currentItem() && list->count()) list->setCurrentRow(0);
        for (auto* b : {ren, del, up, dn}) b->setEnabled(list->count() > 0);
    };
    fill();
    auto id = [&]() { auto* it = list->currentItem(); return it ? it->data(Qt::UserRole).toString() : QString(); };
    QObject::connect(ren, &QPushButton::clicked, &dlg, [&] {
        bool ok = false; QString i = id(); if (i.isEmpty()) return;
        QString n = QInputDialog::getText(&dlg, QObject::tr("Rename"), QObject::tr("Name"), QLineEdit::Normal, list->currentItem()->text(), &ok);
        if (ok && !n.trimmed().isEmpty()) { db().renameStamp(i, n.trimmed()); fill(i); }
    });
    QObject::connect(del, &QPushButton::clicked, &dlg, [&] { QString i = id(); if (!i.isEmpty()) { db().removeStamp(i); fill(); } });
    QObject::connect(up, &QPushButton::clicked, &dlg, [&] { QString i = id(); if (!i.isEmpty()) { db().moveStamp(i, -1); fill(i); } });
    QObject::connect(dn, &QPushButton::clicked, &dlg, [&] { QString i = id(); if (!i.isEmpty()) { db().moveStamp(i, 1); fill(i); } });
    dlg.exec();
}

namespace {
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
}

void installSignActions(MainWindow& w, QToolBar* tb) {
    QMenu* tools = w.menu("tools");
    auto ks = [](Qt::Key k) { return QKeySequence(Qt::ALT | Qt::SHIFT | k); };
    auto mk = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, const QString& tip, QMenu* menu) {
        QAction* a = w.addCommand(id, text, icon, sc, menu ? menu : tools);
        a->setToolTip(sc.isEmpty() ? tip : tip + " (" + sc.toString(QKeySequence::NativeText) + ")");
        return a;
    };
    auto splitButton = [&](QAction* a, QMenu* m) {
        auto* b = new QToolButton;
        b->setDefaultAction(a); b->setMenu(m);
        b->setPopupMode(QToolButton::MenuButtonPopup);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setAccessibleName(a->text().remove('&'));
        tb->addWidget(b);
    };
    // ---- Sign / Initials ----
    for (QString kind : {QString("signature"), QString("initials")}) {
        const bool ini = kind == "initials";
        QAction* a = mk(ini ? "sign.initials" : "sign.sign", ini ? QObject::tr("&Initials") : QObject::tr("&Sign"), ini ? "pen-line" : "signature",
                        ks(ini ? Qt::Key_I : Qt::Key_S), ini ? QObject::tr("Place your initials (first use creates them)") : QObject::tr("Place your signature (first use creates one)"), nullptr);
        auto* menu = new QMenu(&w);
        menu->setObjectName(ini ? "sign-initials-menu" : "sign-menu");
        QObject::connect(menu, &QMenu::aboutToShow, &w, [&w, menu, kind, ini] {
            menu->clear();
            for (const auto& r : db().signatures(kind)) {
                QAction* it = menu->addAction(QIcon(QPixmap::fromImage(QImage::fromData(r.png).scaledToHeight(24, Qt::SmoothTransformation))), r.isDefault ? QObject::tr("%1 (default)").arg(r.name) : r.name);
                QObject::connect(it, &QAction::triggered, &w, [&w, id = r.id] { if (auto* c = cur(w)) beginSignature(c, id); });
            }
            if (!menu->isEmpty()) menu->addSeparator();
            QAction* create = menu->addAction(ini ? QObject::tr("Create initials\u2026") : QObject::tr("Create signature\u2026"));
            QObject::connect(create, &QAction::triggered, &w, [&w, kind] {
                QString id = createSignatureDialog(&w, kind);
                if (!id.isEmpty()) if (auto* c = cur(w)) beginSignature(c, id);
            });
            QAction* manage = menu->addAction(QObject::tr("Manage signatures\u2026"));
            QObject::connect(manage, &QAction::triggered, &w, [&w] { manageSignaturesDialog(&w); });
        });
        QObject::connect(a, &QAction::triggered, &w, [&w, kind] {
            auto* c = cur(w); if (!c) return;
            auto def = db().defaultSignature(kind);
            if (!def) {   // zero-friction onboarding (FR-STM-09)
                QString id = createSignatureDialog(&w, kind);
                if (id.isEmpty()) return;
                beginSignature(c, id);
            } else beginSignature(c, def->id);
        });
        splitButton(a, menu);
    }
    // ---- Date ----
    {
        QAction* a = mk("sign.date", QObject::tr("&Date"), "calendar-days", ks(Qt::Key_E), QObject::tr("Place today's date"), nullptr);
        auto* menu = new QMenu(&w); menu->setObjectName("sign-date-menu");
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
        splitButton(a, menu);
    }
    // ---- Stamps ----
    {
        QAction* a = mk("sign.stamp", QObject::tr("Sta&mps"), "stamp", ks(Qt::Key_M), QObject::tr("Place a stamp"), nullptr);
        auto* menu = new QMenu(&w); menu->setObjectName("sign-stamp-menu");
        for (const auto& b : builtins()) {
            QAction* it = mk(QString("stamp.") + b.id, QObject::tr(b.en), b.mark ? (QString(b.id) == "check" ? "check" : QString(b.id) == "cross" ? "x" : "circle") : "stamp", QKeySequence(), QObject::tr("Place the stamp %1").arg(QObject::tr(b.en)), menu);
            QObject::connect(it, &QAction::triggered, &w, [&w, b] { if (auto* c = cur(w)) beginStamp(c, builtinArt(b), "Stamp", QObject::tr(b.en)); });
        }
        menu->addSeparator();
        QAction* t = mk("stamp.newtext", QObject::tr("New text stamp\u2026"), "type", QKeySequence(), QObject::tr("Create a custom text stamp"), menu);
        QObject::connect(t, &QAction::triggered, &w, [&w] { createTextStampDialog(&w); });
        QAction* im = mk("stamp.newimage", QObject::tr("Stamp from image\u2026"), "image", QKeySequence(), QObject::tr("Create a custom stamp from an image file"), menu);
        QObject::connect(im, &QAction::triggered, &w, [&w] {
            QString f = QFileDialog::getOpenFileName(&w, QObject::tr("Choose an image"), QString(), QObject::tr("Images (*.png *.jpg *.jpeg)"));
            if (!f.isEmpty()) stampFromImageFile(w, f);
        });
        QAction* se = mk("stamp.newselection", QObject::tr("Save selection as stamp"), "scissors", QKeySequence(), QObject::tr("Turn the selected text of the page into a custom stamp"), menu);
        QObject::connect(se, &QAction::triggered, &w, [&w] { if (auto* c = cur(w)) stampFromSelection(w, c); });
        QAction* mg = mk("stamp.manage", QObject::tr("Manage stamps\u2026"), "settings", QKeySequence(), QObject::tr("Rename, delete or reorder custom stamps"), menu);
        QObject::connect(mg, &QAction::triggered, &w, [&w] { manageStampsDialog(&w); });
        QAction* marker = menu->addSeparator();
        QObject::connect(menu, &QMenu::aboutToShow, &w, [&w, menu, marker] {
            QList<QAction*> acts = menu->actions();
            for (int i = acts.indexOf(marker) + 1; i < acts.size(); ++i) { menu->removeAction(acts[i]); acts[i]->deleteLater(); }
            for (const auto& r : db().stamps()) {
                QAction* it = menu->addAction(QIcon(QPixmap::fromImage(QImage::fromData(r.png).scaledToHeight(20, Qt::SmoothTransformation))), r.name);
                QObject::connect(it, &QAction::triggered, &w, [&w, r] { if (auto* c = cur(w)) beginStamp(c, customArt(r), "Stamp", r.name); });
            }
        });
        // the default click opens the menu (there is no single obvious stamp)
        QObject::connect(a, &QAction::triggered, &w, [&w, menu] {
            if (auto* tbn = w.toolbar(Mode::FillSign)->findChild<QToolButton*>("sign-stamp-button")) tbn->showMenu();
        });
        splitButton(a, menu);
        if (auto* b = tb->findChildren<QToolButton*>().last()) b->setObjectName("sign-stamp-button");
    }
}

} // namespace folio::fillsign
