// Signature creation (draw / type / image), library management, text stamps, the one-time visual-signature note,
// placement starters. The dialogs are QML (qml/fillsign/Fill*Dialog.qml); the classes here are their controllers.
#include "features/fill_ctl.h"
#include "ui/textselect.h"
#include <QBuffer>
#include <QJsonObject>
#include <QPainter>

namespace folio::fillsign {
using namespace sign;

Art customStampArt(const StampRec& r);

namespace {
QByteArray pngBytes(const QImage& im) {
    QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return b;
}
QImage thumbOf(const QByteArray& png, int h) {
    QImage im = QImage::fromData(png);
    return im.isNull() ? im : im.scaledToHeight(h, Qt::SmoothTransformation);
}
QImage processImage(const QString& path, int threshold, bool crop) {
    QImage im(path);
    if (im.isNull()) return {};
    im = im.convertToFormat(QImage::Format_ARGB32);
    if (threshold > 0) im = removeBackground(im, threshold);
    return crop ? cropToContent(im) : im;
}

/// Controller shared by the signature and text-stamp dialogs: previews, image picking.
class SignDialogCtl : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
    Q_PROPERTY(QString imagePath READ imagePath WRITE setImagePath NOTIFY imageChanged)
    Q_PROPERTY(int threshold READ threshold WRITE setThreshold NOTIFY imageChanged)
    Q_PROPERTY(bool crop READ crop WRITE setCrop NOTIFY imageChanged)
    Q_PROPERTY(QString imagePreview READ imagePreview NOTIFY imageChanged)
    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageChanged)
public:
    SignDialogCtl(MainWindow* w, QObject* parent = nullptr) : QObject(parent), m_win(w) { setActiveDialog("signature", this); }
    QStringList fonts() const { return handwritingFonts(); }
    QString imagePath() const { return m_path; }
    void setImagePath(const QString& p) { m_path = p; refresh(); }
    int threshold() const { return m_thr; }
    void setThreshold(int t) { m_thr = t; refresh(); }
    bool crop() const { return m_crop; }
    void setCrop(bool c) { m_crop = c; refresh(); }
    QString imagePreview() const { return m_preview; }
    bool hasImage() const { return !m_proc.isNull(); }
    Q_INVOKABLE QString pickImage() {
        QString f = m_win->openFileName(tr("Choose an image"), tr("Images (*.png *.jpg *.jpeg)"));
        if (!f.isEmpty()) setImagePath(f);
        return f;
    }
    Q_INVOKABLE QString typedPreview(const QString& text, const QString& font, const QString& color) {
        if (text.trimmed().isEmpty()) return {};
        Art a = fromText(text.trimmed(), font, QColor(color), 40);
        return a.isEmpty() ? QString() : imageDataUrl(rasterize(a, 2));
    }
    Q_INVOKABLE QString stampPreview(const QString& text, const QString& color, bool bold, bool border) {
        if (text.trimmed().isEmpty()) return {};
        return imageDataUrl(rasterize(textStamp(text.trimmed(), QColor(color), bold, border, 30), 2));
    }
signals:
    void imageChanged();
private:
    void refresh() {
        m_proc = m_path.isEmpty() ? QImage() : processImage(m_path, m_thr, m_crop);
        m_preview = imageDataUrl(m_proc.isNull() ? QImage() : (m_proc.width() > 600 ? m_proc.scaledToWidth(600, Qt::SmoothTransformation) : m_proc));
        emit imageChanged();
    }
    MainWindow* m_win;
    QString m_path, m_preview;
    int m_thr = 0;
    bool m_crop = true;
    QImage m_proc;
};

/// Saved signatures / initials (manage dialog).
class SignatureLibrary : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, KindRole, DefaultRole, ThumbRole, LabelRole };
    explicit SignatureLibrary(MainWindow* w) : m_win(w) { reload(); setActiveDialog("signatures", this); }
    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex& i, int role) const override {
        if (!i.isValid() || i.row() >= m_rows.size()) return {};
        const auto& r = m_rows[i.row()];
        switch (role) {
        case IdRole: return r.id;
        case NameRole: return r.name;
        case KindRole: return r.kind;
        case DefaultRole: return r.isDefault;
        case ThumbRole: return imageDataUrl(thumbOf(r.png, 56));
        case LabelRole: return QStringLiteral("%1 \u2013 %2%3").arg(r.name, r.kind == "initials" ? tr("initials") : tr("signature"), r.isDefault ? tr(" (default)") : QString());
        }
        return {};
    }
    QHash<int, QByteArray> roleNames() const override {
        return {{IdRole, "sigId"}, {NameRole, "sigName"}, {KindRole, "sigKind"}, {DefaultRole, "isDefault"}, {ThumbRole, "thumb"}, {LabelRole, "label"}};
    }
    Q_INVOKABLE void add(const QString& kind) { createSignatureDialog(*m_win, kind); reload(); }
    Q_INVOKABLE void rename(int row) {
        if (row < 0 || row >= m_rows.size()) return;
        bool ok = false;
        QString n = m_win->inputText(tr("Rename"), tr("Name"), m_rows[row].name, false, &ok);
        if (ok && !n.trimmed().isEmpty()) { db().renameSignature(m_rows[row].id, n.trimmed()); reload(); }
    }
    Q_INVOKABLE void makeDefault(int row) { if (row >= 0 && row < m_rows.size()) { db().setDefaultSignature(m_rows[row].id); reload(); } }
    Q_INVOKABLE void remove(int row) { if (row >= 0 && row < m_rows.size()) { db().removeSignature(m_rows[row].id); reload(); } }
private:
    void reload() { beginResetModel(); m_rows = db().signatures(); endResetModel(); }
    MainWindow* m_win;
    QList<SignatureRec> m_rows;
};

class StampLibrary : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, ThumbRole };
    explicit StampLibrary(MainWindow* w) : m_win(w) { reload(); setActiveDialog("stamps", this); }
    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex& i, int role) const override {
        if (!i.isValid() || i.row() >= m_rows.size()) return {};
        const auto& r = m_rows[i.row()];
        switch (role) {
        case IdRole: return r.id;
        case NameRole: return r.name;
        case ThumbRole: return imageDataUrl(thumbOf(r.png, 40));
        }
        return {};
    }
    QHash<int, QByteArray> roleNames() const override { return {{IdRole, "stampId"}, {NameRole, "stampName"}, {ThumbRole, "thumb"}}; }
    Q_INVOKABLE void rename(int row) {
        if (row < 0 || row >= m_rows.size()) return;
        bool ok = false;
        QString n = m_win->inputText(tr("Rename"), tr("Name"), m_rows[row].name, false, &ok);
        if (ok && !n.trimmed().isEmpty()) { db().renameStamp(m_rows[row].id, n.trimmed()); reload(); }
    }
    Q_INVOKABLE void remove(int row) { if (row >= 0 && row < m_rows.size()) { db().removeStamp(m_rows[row].id); reload(); } }
    Q_INVOKABLE int move(int row, int dir) {
        if (row < 0 || row >= m_rows.size()) return row;
        db().moveStamp(m_rows[row].id, dir); reload();
        return qBound(0, row + dir, int(m_rows.size()) - 1);
    }
private:
    void reload() { beginResetModel(); m_rows = db().stamps(); endResetModel(); }
    MainWindow* m_win;
    QList<StampRec> m_rows;
};
} // namespace

Art artFor(const SignatureRec& r) {
    if (!r.svg.isEmpty()) return fromSvg(r.svg);
    QImage im = QImage::fromData(r.png);
    double h = r.height > 0 ? r.height : 40;
    return fromImage(im, h);
}

QString createSignatureDialog(MainWindow& w, const QString& kind) {
    const bool initials = kind == "initials";
    SignDialogCtl ctl(&w);
    const QString defName = initials ? QObject::tr("Initials %1").arg(db().signatures("initials").size() + 1)
                                     : QObject::tr("Signature %1").arg(db().signatures("signature").size() + 1);
    QVariantMap res = w.execDialog("fillsign/FillSignatureDialog", {{"initials", initials}, {"defaultName", defName}}, &ctl);
    if (!res.value("accepted").toBool()) return {};

    const double h = initials ? 30 : 40;
    const int tab = res.value("tab").toInt();
    const QColor ink(res.value("ink", "#000000").toString());
    Art a;
    if (tab == 0) {
        QVector<QVector<QPointF>> strokes;
        for (const QVariant& sv : res.value("strokes").toList()) {
            QVector<QPointF> s;
            for (const QVariant& pv : sv.toList()) { const QVariantMap m = pv.toMap(); s << QPointF(m.value("x").toDouble(), m.value("y").toDouble()); }
            if (!s.isEmpty()) strokes << s;
        }
        if (!strokes.isEmpty()) a = fromStrokes(strokes, ink, 1.6, h);
    } else if (tab == 1) {
        const QString t = res.value("text").toString().trimmed();
        if (!t.isEmpty()) a = fromText(t, res.value("font").toString(), ink, h);
    } else {
        QImage im = processImage(res.value("imagePath").toString(), res.value("threshold").toInt(), res.value("crop", true).toBool());
        if (!im.isNull()) a = fromImage(im, h);
    }
    if (a.isEmpty()) return {};
    SignatureRec r;
    r.name = res.value("name", defName).toString().trimmed();
    if (r.name.isEmpty()) r.name = defName;
    r.kind = initials ? "initials" : "signature";
    r.source = tab == 0 ? "drawn" : tab == 1 ? "typed" : "image";
    r.svg = a.isRaster() ? QString() : toSvg(a);
    r.png = pngBytes(rasterize(a, 3));
    r.width = a.size.width(); r.height = a.size.height();
    QString id = db().addSignature(r);
    if (res.value("makeDefault").toBool()) db().setDefaultSignature(id);
    return id;
}

void manageSignaturesDialog(MainWindow& w) {
    SignatureLibrary lib(&w);
    w.execDialog("fillsign/FillManageSignaturesDialog", {}, &lib);
}

void createTextStampDialog(MainWindow& w) {
    SignDialogCtl ctl(&w);
    QVariantMap res = w.execDialog("fillsign/FillTextStampDialog", {}, &ctl);
    const QString text = res.value("text").toString().trimmed();
    if (!res.value("accepted").toBool() || text.isEmpty()) return;
    const QColor color(res.value("color", "#be1e1e").toString());
    StampRec r;
    r.name = text; r.kind = "text";
    r.payload = QJsonObject{{"text", text}, {"color", color.name()}, {"bold", res.value("bold", true).toBool()}, {"border", res.value("border", true).toBool()}};
    r.png = pngBytes(rasterize(customStampArt(r), 3));
    db().addStamp(r);
}

void manageStampsDialog(MainWindow& w) {
    StampLibrary lib(&w);
    w.execDialog("fillsign/FillManageStampsDialog", {}, &lib);
}

bool showVisualSignatureNote(MainWindow& w) {
    if (db().note("visual-signature-note") == "1") return true;
    db().setNote("visual-signature-note", "1");
    w.message(QObject::tr("Visual signature"), QObject::tr("This adds a visual signature. It is not a certificate-based digital signature."), QMessageBox::Ok);
    return true;
}

void beginSignature(FillController* c, const QString& sigId) {
    auto r = db().signature(sigId);
    if (!r) return;
    showVisualSignatureNote(*c->win);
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

#include "sign_dialogs.moc"
