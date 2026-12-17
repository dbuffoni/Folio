// Signature creation (draw / type / image), library management, the one-time visual-signature note, placement starters.
#include "features/fill_ctl.h"
#include "ui/icons.h"
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace folio::fillsign {
using namespace sign;

namespace {
QByteArray pngBytes(const QImage& im) {
    QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return b;
}
void checkerboard(QPainter& p, const QRect& r) {
    QColor a = QApplication::palette().color(QPalette::Base), b = QApplication::palette().color(QPalette::AlternateBase);
    if (a == b) b = a.darker(108);
    for (int y = r.top(); y < r.bottom(); y += 8)
        for (int x = r.left(); x < r.right(); x += 8) p.fillRect(QRect(x, y, 8, 8).intersected(r), ((x - r.left()) / 8 + (y - r.top()) / 8) % 2 ? b : a);
}

/// Freehand pad: mouse / pen / touch (tablet events fall back to mouse events).
class SignaturePad : public QWidget {
public:
    explicit SignaturePad(QWidget* p = nullptr) : QWidget(p) { setMinimumSize(420, 160); setObjectName("sig-pad"); setCursor(Qt::CrossCursor); setAccessibleName(tr("Signature drawing area")); }
    QVector<QVector<QPointF>> strokes;
    QColor color = Qt::black;
    std::function<void()> onChange;
    void undo() { if (!strokes.isEmpty()) { strokes.removeLast(); update(); if (onChange) onChange(); } }
    void clear() { strokes.clear(); update(); if (onChange) onChange(); }
protected:
    void mousePressEvent(QMouseEvent* e) override { if (e->button() == Qt::LeftButton) { strokes.push_back({e->position()}); update(); } }
    void mouseMoveEvent(QMouseEvent* e) override { if ((e->buttons() & Qt::LeftButton) && !strokes.isEmpty()) { strokes.last() << e->position(); update(); } }
    void mouseReleaseEvent(QMouseEvent*) override { if (onChange) onChange(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        checkerboard(p, rect());
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (const auto& s : strokes) {
            if (s.size() == 1) p.drawPoint(s[0]);
            else p.drawPolyline(QPolygonF(s));
        }
        p.setPen(QPen(palette().color(QPalette::Mid), 1, Qt::DashLine));
        p.drawLine(12, height() - 36, width() - 12, height() - 36);
    }
};

class ImagePreview : public QWidget {
public:
    explicit ImagePreview(QWidget* p = nullptr) : QWidget(p) { setMinimumSize(420, 140); setObjectName("sig-image-preview"); }
    QImage img;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        checkerboard(p, rect());
        if (img.isNull()) return;
        QSize s = img.size().scaled(size() - QSize(16, 16), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), img);
    }
};

QToolButton* colourButton(const QString& name, const QColor& c, QWidget* parent) {
    auto* b = new QToolButton(parent);
    QPixmap pm(16, 16); pm.fill(c);
    b->setIcon(QIcon(pm)); b->setText(name); b->setToolTip(name); b->setAccessibleName(name);
    b->setCheckable(true); b->setAutoRaise(true);
    return b;
}
} // namespace

Art artFor(const SignatureRec& r) {
    if (!r.svg.isEmpty()) return fromSvg(r.svg);
    QImage im = QImage::fromData(r.png);
    double h = r.height > 0 ? r.height : 40;
    return fromImage(im, h);
}

QString createSignatureDialog(QWidget* parent, const QString& kind) {
    const bool initials = kind == "initials";
    QDialog dlg(parent);
    dlg.setObjectName("sig-dialog");
    dlg.setWindowTitle(initials ? QObject::tr("Create initials") : QObject::tr("Create signature"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* tabs = new QTabWidget; tabs->setObjectName("sig-tabs");
    lay->addWidget(tabs);

    // ---- colour row shared by draw and type ----
    QColor ink = Qt::black;
    // Draw
    auto* drawPage = new QWidget; auto* dl = new QVBoxLayout(drawPage);
    auto* pad = new SignaturePad;
    dl->addWidget(pad);
    auto* row = new QHBoxLayout;
    auto* grp = new QButtonGroup(&dlg);
    auto* bBlack = colourButton(QObject::tr("Black"), Qt::black, &dlg);
    auto* bBlue = colourButton(QObject::tr("Blue"), QColor(0, 40, 160), &dlg);
    auto* bCustom = colourButton(QObject::tr("Custom colour\u2026"), QColor(120, 120, 120), &dlg);
    bBlack->setObjectName("sig-ink-black"); bBlue->setObjectName("sig-ink-blue"); bCustom->setObjectName("sig-ink-custom");
    for (auto* b : {bBlack, bBlue, bCustom}) { grp->addButton(b); row->addWidget(b); }
    bBlack->setChecked(true);
    row->addStretch();
    auto* undo = new QPushButton(QObject::tr("&Undo stroke")); undo->setObjectName("sig-undo");
    auto* clr = new QPushButton(QObject::tr("C&lear")); clr->setObjectName("sig-clear");
    row->addWidget(undo); row->addWidget(clr);
    dl->addLayout(row);
    tabs->addTab(drawPage, QObject::tr("&Draw"));

    // Type
    auto* typePage = new QWidget; auto* tl = new QFormLayout(typePage);
    auto* text = new QLineEdit; text->setObjectName("sig-type-text"); text->setPlaceholderText(initials ? QObject::tr("Your initials") : QObject::tr("Your name"));
    auto* font = new QComboBox; font->setObjectName("sig-font"); font->addItems(handwritingFonts());
    font->setAccessibleName(QObject::tr("Handwriting font"));
    auto* typePreview = new QLabel; typePreview->setObjectName("sig-type-preview"); typePreview->setMinimumHeight(90);
    typePreview->setAlignment(Qt::AlignCenter); typePreview->setAutoFillBackground(true);
    tl->addRow(QObject::tr("&Text"), text);
    tl->addRow(QObject::tr("&Font"), font);
    tl->addRow(typePreview);
    tabs->addTab(typePage, QObject::tr("&Type"));

    // Image
    auto* imgPage = new QWidget; auto* il = new QVBoxLayout(imgPage);
    auto* pathRow = new QHBoxLayout;
    auto* path = new QLineEdit; path->setObjectName("sig-image-path"); path->setPlaceholderText(QObject::tr("PNG or JPG file")); path->setAccessibleName(QObject::tr("Image file"));
    auto* browse = new QPushButton(QObject::tr("&Choose image\u2026")); browse->setObjectName("sig-image-browse");
    pathRow->addWidget(path, 1); pathRow->addWidget(browse);
    auto* thr = new QSlider(Qt::Horizontal); thr->setObjectName("sig-threshold"); thr->setRange(0, 255); thr->setValue(0);
    thr->setToolTip(QObject::tr("Background removal: lighter pixels become transparent (0 = off)")); thr->setAccessibleName(QObject::tr("Background removal threshold"));
    auto* crop = new QCheckBox(QObject::tr("Crop to &content")); crop->setObjectName("sig-crop"); crop->setChecked(true);
    auto* prev = new ImagePreview;
    il->addLayout(pathRow);
    il->addWidget(new QLabel(QObject::tr("Background removal")));
    il->addWidget(thr); il->addWidget(crop); il->addWidget(prev);
    tabs->addTab(imgPage, QObject::tr("&Image"));

    auto* meta = new QFormLayout;
    auto* name = new QLineEdit; name->setObjectName("sig-name"); name->setAccessibleName(QObject::tr("Name"));
    name->setText(initials ? QObject::tr("Initials %1").arg(db().signatures("initials").size() + 1) : QObject::tr("Signature %1").arg(db().signatures("signature").size() + 1));
    auto* mkDefault = new QCheckBox(QObject::tr("Use as &default")); mkDefault->setObjectName("sig-default");
    meta->addRow(QObject::tr("&Name"), name);
    meta->addRow(mkDefault);
    lay->addLayout(meta);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Save)->setObjectName("sig-save");
    bb->button(QDialogButtonBox::Save)->setEnabled(false);
    lay->addWidget(bb);

    QImage srcImage, procImage;
    auto currentArt = [&]() -> Art {
        const double h = initials ? 30 : 40;
        switch (tabs->currentIndex()) {
        case 0: return fromStrokes(pad->strokes, pad->color, 1.6, h);
        case 1: return text->text().trimmed().isEmpty() ? Art() : fromText(text->text().trimmed(), font->currentText(), pad->color, h);
        default: return procImage.isNull() ? Art() : fromImage(procImage, h);
        }
    };
    auto refresh = [&] {
        if (!srcImage.isNull()) {
            QImage im = thr->value() > 0 ? removeBackground(srcImage, thr->value()) : srcImage.convertToFormat(QImage::Format_ARGB32);
            procImage = crop->isChecked() ? cropToContent(im) : im;
            prev->img = procImage; prev->update();
        }
        Art a = currentArt();
        if (tabs->currentIndex() == 1) {
            if (a.isEmpty()) typePreview->setPixmap({});
            else { QImage r = rasterize(a, 2); typePreview->setPixmap(QPixmap::fromImage(r).scaled(typePreview->width() - 10, 84, Qt::KeepAspectRatio, Qt::SmoothTransformation)); }
        }
        bb->button(QDialogButtonBox::Save)->setEnabled(!a.isEmpty() && !name->text().trimmed().isEmpty());
    };
    pad->onChange = refresh;
    auto setInk = [&](const QColor& c) { pad->color = c; ink = c; pad->update(); refresh(); };
    QObject::connect(bBlack, &QToolButton::clicked, &dlg, [&] { setInk(Qt::black); });
    QObject::connect(bBlue, &QToolButton::clicked, &dlg, [&] { setInk(QColor(0, 40, 160)); });
    QObject::connect(bCustom, &QToolButton::clicked, &dlg, [&] {
        QColor c = QColorDialog::getColor(ink, &dlg, QObject::tr("Ink colour"));
        if (c.isValid()) setInk(c);
    });
    QObject::connect(undo, &QPushButton::clicked, &dlg, [&] { pad->undo(); });
    QObject::connect(clr, &QPushButton::clicked, &dlg, [&] { pad->clear(); });
    QObject::connect(text, &QLineEdit::textChanged, &dlg, [&](const QString&) { refresh(); });
    QObject::connect(name, &QLineEdit::textChanged, &dlg, [&](const QString&) { refresh(); });
    QObject::connect(font, &QComboBox::currentIndexChanged, &dlg, [&](int) { refresh(); });
    QObject::connect(tabs, &QTabWidget::currentChanged, &dlg, [&](int) { refresh(); });
    QObject::connect(thr, &QSlider::valueChanged, &dlg, [&](int) { refresh(); });
    QObject::connect(crop, &QCheckBox::toggled, &dlg, [&](bool) { refresh(); });
    auto loadImage = [&] {
        QImage im(path->text());
        srcImage = im.isNull() ? QImage() : im.convertToFormat(QImage::Format_ARGB32);
        if (srcImage.isNull()) { procImage = QImage(); prev->img = QImage(); prev->update(); }
        refresh();
    };
    QObject::connect(path, &QLineEdit::textChanged, &dlg, [&](const QString&) { loadImage(); });
    QObject::connect(browse, &QPushButton::clicked, &dlg, [&] {
        QString f = QFileDialog::getOpenFileName(&dlg, QObject::tr("Choose an image"), QString(), QObject::tr("Images (*.png *.jpg *.jpeg)"));
        if (!f.isEmpty()) path->setText(f);
    });
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return {};

    Art a = currentArt();
    if (a.isEmpty()) return {};
    SignatureRec r;
    r.name = name->text().trimmed();
    r.kind = initials ? "initials" : "signature";
    r.source = tabs->currentIndex() == 0 ? "drawn" : tabs->currentIndex() == 1 ? "typed" : "image";
    r.svg = a.isRaster() ? QString() : toSvg(a);
    r.png = pngBytes(rasterize(a, 3));
    r.width = a.size.width(); r.height = a.size.height();
    QString id = db().addSignature(r);
    if (mkDefault->isChecked()) db().setDefaultSignature(id);
    return id;
}

void manageSignaturesDialog(QWidget* parent) {
    QDialog dlg(parent);
    dlg.setObjectName("sig-manage");
    dlg.setWindowTitle(QObject::tr("Signatures and initials"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* list = new QListWidget; list->setObjectName("sig-list"); list->setIconSize(QSize(160, 48));
    list->setAccessibleName(QObject::tr("Saved signatures"));
    lay->addWidget(list);
    auto* row = new QHBoxLayout;
    auto* addSig = new QPushButton(QObject::tr("Add &signature\u2026")); addSig->setObjectName("sig-add");
    auto* addIni = new QPushButton(QObject::tr("Add &initials\u2026")); addIni->setObjectName("sig-add-initials");
    auto* ren = new QPushButton(QObject::tr("&Rename\u2026")); ren->setObjectName("sig-rename");
    auto* def = new QPushButton(QObject::tr("Make &default")); def->setObjectName("sig-make-default");
    auto* del = new QPushButton(QObject::tr("&Delete")); del->setObjectName("sig-delete");
    for (auto* b : {addSig, addIni, ren, def, del}) row->addWidget(b);
    lay->addLayout(row);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(close, &QDialogButtonBox::rejected, &dlg, &QDialog::accept);
    QObject::connect(close, &QDialogButtonBox::clicked, &dlg, &QDialog::accept);
    lay->addWidget(close);
    auto fill = [&] {
        list->clear();
        for (const auto& r : db().signatures()) {
            auto* it = new QListWidgetItem(QIcon(QPixmap::fromImage(QImage::fromData(r.png))), QString("%1 \u2013 %2%3").arg(r.name, r.kind == "initials" ? QObject::tr("initials") : QObject::tr("signature"), r.isDefault ? QObject::tr(" (default)") : QString()));
            it->setData(Qt::UserRole, r.id);
            list->addItem(it);
        }
        bool has = list->count() > 0;
        for (auto* b : {ren, def, del}) b->setEnabled(has);
        if (has) list->setCurrentRow(0);
    };
    fill();
    auto cur = [&]() { auto* it = list->currentItem(); return it ? it->data(Qt::UserRole).toString() : QString(); };
    QObject::connect(addSig, &QPushButton::clicked, &dlg, [&] { createSignatureDialog(&dlg, "signature"); fill(); });
    QObject::connect(addIni, &QPushButton::clicked, &dlg, [&] { createSignatureDialog(&dlg, "initials"); fill(); });
    QObject::connect(ren, &QPushButton::clicked, &dlg, [&] {
        QString id = cur(); if (id.isEmpty()) return;
        auto r = db().signature(id);
        bool ok = false;
        QString n = QInputDialog::getText(&dlg, QObject::tr("Rename"), QObject::tr("Name"), QLineEdit::Normal, r ? r->name : QString(), &ok);
        if (ok && !n.trimmed().isEmpty()) { db().renameSignature(id, n.trimmed()); fill(); }
    });
    QObject::connect(def, &QPushButton::clicked, &dlg, [&] { QString id = cur(); if (!id.isEmpty()) { db().setDefaultSignature(id); fill(); } });
    QObject::connect(del, &QPushButton::clicked, &dlg, [&] { QString id = cur(); if (!id.isEmpty()) { db().removeSignature(id); fill(); } });
    dlg.exec();
}

bool showVisualSignatureNote(QWidget* parent) {
    if (db().note("visual-signature-note") == "1") return true;
    db().setNote("visual-signature-note", "1");
    QMessageBox box(QMessageBox::Information, QObject::tr("Visual signature"),
                    QObject::tr("This adds a visual signature. It is not a certificate-based digital signature."), QMessageBox::Ok, parent);
    box.setObjectName("sig-note");
    box.exec();
    return true;
}

void beginSignature(FillController* c, const QString& sigId) {
    auto r = db().signature(sigId);
    if (!r) return;
    showVisualSignatureNote(c->win);
    Art a = artFor(*r);
    if (a.isEmpty()) return;
    c->useTool(c->place);
    c->place->begin(a, r->kind == "initials" ? "Initials" : "Signature", r->name, r->kind == "initials" ? Kind::Initials : Kind::Signature);
}

void beginStamp(FillController* c, const Art& art, const QString& name, const QString& contents) {
    if (art.isEmpty()) return;
    c->useTool(c->place);
    c->place->begin(art, name, contents, name == "Date" ? Kind::Date : Kind::Stamp);
}

} // namespace folio::fillsign
