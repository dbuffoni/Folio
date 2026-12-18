#include "core/sign_library.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace folio::sign {
namespace {
constexpr auto kFormat = "folio-signature-library";
QString b64(const QByteArray& b) { return QString::fromLatin1(b.toBase64()); }
QByteArray unb64(const QJsonValue& v) { return QByteArray::fromBase64(v.toString().toLatin1()); }
}

bool exportLibrary(Db& db, const QString& path, QString* err) {
    QJsonArray sigs, stamps;
    for (const SignatureRec& s : db.signatures())
        sigs.append(QJsonObject{{"name", s.name}, {"kind", s.kind}, {"source", s.source}, {"svg", s.svg}, {"png", b64(s.png)},
                                {"width", s.width}, {"height", s.height}, {"default", s.isDefault}});
    for (const StampRec& s : db.stamps())
        stamps.append(QJsonObject{{"name", s.name}, {"kind", s.kind}, {"payload", s.payload}, {"png", b64(s.png)}});
    const QJsonObject root{{"format", kFormat}, {"version", 1}, {"signatures", sigs}, {"stamps", stamps}};
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0 || !f.commit()) {
        if (err) *err = f.errorString();
        return false;
    }
    return true;
}

bool importLibrary(Db& db, const QString& path, LibraryCounts* counts, QString* err) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { if (err) *err = f.errorString(); return false; }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    const QJsonObject root = doc.object();
    if (pe.error != QJsonParseError::NoError || root.value("format").toString() != kFormat) {
        if (err) *err = QObject::tr("This is not a Folio signature library.");
        return false;
    }
    LibraryCounts c;
    const QList<SignatureRec> have = db.signatures();
    for (const QJsonValue& v : root.value("signatures").toArray()) {
        const QJsonObject o = v.toObject();
        SignatureRec r;
        r.name = o.value("name").toString(); r.kind = o.value("kind").toString() == "initials" ? "initials" : "signature";
        r.source = o.value("source").toString(); r.svg = o.value("svg").toString(); r.png = unb64(o.value("png"));
        r.width = o.value("width").toDouble(); r.height = o.value("height").toDouble();
        if (r.name.isEmpty() || r.png.isEmpty()) { ++c.skipped; continue; }
        bool dup = false;
        for (const SignatureRec& h : have) if (h.kind == r.kind && h.name == r.name && h.png == r.png) dup = true;
        if (dup) { ++c.skipped; continue; }
        const QString id = db.addSignature(r);      // the first of its kind becomes the default; an imported default does not displace yours
        Q_UNUSED(id)
        ++c.signatures;
    }
    const QList<StampRec> haveStamps = db.stamps();
    for (const QJsonValue& v : root.value("stamps").toArray()) {
        const QJsonObject o = v.toObject();
        StampRec r;
        r.name = o.value("name").toString(); r.kind = o.value("kind").toString(); r.payload = o.value("payload").toObject(); r.png = unb64(o.value("png"));
        if (r.name.isEmpty() || r.kind.isEmpty()) { ++c.skipped; continue; }
        bool dup = false;
        for (const StampRec& h : haveStamps) if (h.kind == r.kind && h.name == r.name && h.payload == r.payload && h.png == r.png) dup = true;
        if (dup) { ++c.skipped; continue; }
        db.addStamp(r);
        ++c.stamps;
    }
    if (counts) *counts = c;
    return true;
}

}
