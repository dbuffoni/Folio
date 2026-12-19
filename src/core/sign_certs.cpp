#include "core/sign_certs.h"
#include "core/secrets.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace folio::sign {

namespace {
const char* kService = "folio-certificate";
CertRec fromQuery(QSqlQuery& q) {
    CertRec r;
    r.id = q.value(0).toString(); r.name = q.value(1).toString(); r.commonName = q.value(2).toString();
    r.subject = q.value(3).toString(); r.issuer = q.value(4).toString(); r.fingerprint = q.value(5).toString();
    r.notAfter = QDateTime::fromSecsSinceEpoch(q.value(6).toLongLong(), Qt::UTC); r.selfSigned = q.value(7).toInt() != 0;
    return r;
}
}

CertStore::CertStore(Db& db) : m_db(db) {
    QSqlQuery q(m_db.handle());
    q.exec("CREATE TABLE IF NOT EXISTS signing_certs (id TEXT PRIMARY KEY, name TEXT NOT NULL, cn TEXT, subject TEXT, issuer TEXT, fingerprint TEXT, not_after INTEGER, self_signed INTEGER, created_at TEXT DEFAULT (datetime('now')))");
    q.exec("CREATE TABLE IF NOT EXISTS trusted_certs (fingerprint TEXT PRIMARY KEY, name TEXT, subject TEXT, not_after INTEGER, der BLOB NOT NULL)");
}

QList<CertRec> CertStore::certs() {
    QList<CertRec> out;
    QSqlQuery q(m_db.handle());
    q.exec("SELECT id,name,cn,subject,issuer,fingerprint,not_after,self_signed FROM signing_certs ORDER BY created_at, rowid");
    while (q.next()) out << fromQuery(q);
    return out;
}

std::optional<CertRec> CertStore::cert(const QString& id) {
    QSqlQuery q(m_db.handle());
    q.prepare("SELECT id,name,cn,subject,issuer,fingerprint,not_after,self_signed FROM signing_certs WHERE id=?");
    q.addBindValue(id);
    if (q.exec() && q.next()) return fromQuery(q);
    return std::nullopt;
}

QString CertStore::import(const QByteArray& p12, const QString& password, const QString& name, QString* error, bool* persisted) {
    pades::CertInfo ci;
    if (!pades::inspectPkcs12(p12, password, &ci, error)) return {};
    for (const auto& c : certs())
        if (c.fingerprint == ci.fingerprint) { if (error) *error = QObject::tr("This certificate is already in the list."); return {}; }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonObject o{{"p12", QString::fromLatin1(p12.toBase64())}, {"password", password}};
    const bool kept = secrets::store(kService, id, QJsonDocument(o).toJson(QJsonDocument::Compact));
    if (persisted) *persisted = kept;
    QSqlQuery q(m_db.handle());
    q.prepare("INSERT INTO signing_certs (id,name,cn,subject,issuer,fingerprint,not_after,self_signed) VALUES (?,?,?,?,?,?,?,?)");
    q.addBindValue(id); q.addBindValue(name.isEmpty() ? ci.commonName : name); q.addBindValue(ci.commonName); q.addBindValue(ci.subject);
    q.addBindValue(ci.issuer); q.addBindValue(ci.fingerprint); q.addBindValue(ci.notAfter.toSecsSinceEpoch()); q.addBindValue(ci.selfSigned ? 1 : 0);
    if (!q.exec()) { secrets::remove(kService, id); if (error) *error = q.lastError().text(); return {}; }
    return id;
}

std::optional<CertSecret> CertStore::secret(const QString& id) {
    auto v = secrets::load(kService, id);
    if (!v) return std::nullopt;
    const QJsonObject o = QJsonDocument::fromJson(*v).object();
    if (!o.contains("p12")) return std::nullopt;
    return CertSecret{QByteArray::fromBase64(o.value("p12").toString().toLatin1()), o.value("password").toString()};
}

void CertStore::remove(const QString& id) {
    secrets::remove(kService, id);
    QSqlQuery q(m_db.handle());
    q.prepare("DELETE FROM signing_certs WHERE id=?");
    q.addBindValue(id);
    q.exec();
}

QString CertStore::lastUsed() { return m_db.note("sign.cert.last"); }
void CertStore::setLastUsed(const QString& id) { m_db.setNote("sign.cert.last", id); }

QList<TrustedRec> CertStore::trusted() {
    QList<TrustedRec> out;
    QSqlQuery q(m_db.handle());
    q.exec("SELECT fingerprint,name,subject,not_after,der FROM trusted_certs ORDER BY name");
    while (q.next()) out << TrustedRec{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                                       QDateTime::fromSecsSinceEpoch(q.value(3).toLongLong(), Qt::UTC), q.value(4).toByteArray()};
    return out;
}

bool CertStore::isTrusted(const QString& fp) {
    QSqlQuery q(m_db.handle());
    q.prepare("SELECT 1 FROM trusted_certs WHERE fingerprint=?");
    q.addBindValue(fp);
    return q.exec() && q.next();
}

void CertStore::trust(const QByteArray& der, const QString& name) {
    const pades::CertInfo ci = pades::certInfoFromDer(der);
    if (ci.fingerprint.isEmpty()) return;
    QSqlQuery q(m_db.handle());
    q.prepare("INSERT OR REPLACE INTO trusted_certs (fingerprint,name,subject,not_after,der) VALUES (?,?,?,?,?)");
    q.addBindValue(ci.fingerprint); q.addBindValue(name.isEmpty() ? ci.commonName : name); q.addBindValue(ci.subject);
    q.addBindValue(ci.notAfter.toSecsSinceEpoch()); q.addBindValue(der);
    q.exec();
}

void CertStore::untrust(const QString& fp) {
    QSqlQuery q(m_db.handle());
    q.prepare("DELETE FROM trusted_certs WHERE fingerprint=?");
    q.addBindValue(fp);
    q.exec();
}

QList<QByteArray> CertStore::trustedDer() {
    QList<QByteArray> out;
    for (const auto& t : trusted()) out << t.der;
    return out;
}

} // namespace folio::sign
