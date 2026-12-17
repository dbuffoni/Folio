#include "core/sign_db.h"
#include <QAtomicInt>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace folio::sign {

static QAtomicInt g_conn;

Db::Db(const QString& path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    m_conn = QString("folio-sign-%1").arg(g_conn.fetchAndAddRelaxed(1));
    m_db = QSqlDatabase::addDatabase("QSQLITE", m_conn);
    m_db.setDatabaseName(path);
    if (!m_db.open()) { m_err = m_db.lastError().text(); return; }
    exec("PRAGMA foreign_keys = ON");
    exec("PRAGMA journal_mode = WAL");
    exec("PRAGMA busy_timeout = 3000");
    bool ok = true;
    ok &= exec("CREATE TABLE IF NOT EXISTS signatures (id TEXT PRIMARY KEY, name TEXT NOT NULL, kind TEXT NOT NULL CHECK (kind IN ('signature','initials')), "
               "source TEXT NOT NULL CHECK (source IN ('drawn','typed','image')), svg TEXT, png BLOB NOT NULL, width REAL NOT NULL, height REAL NOT NULL, "
               "encrypted INTEGER NOT NULL DEFAULT 0, is_default INTEGER NOT NULL DEFAULT 0, sort_order INTEGER NOT NULL DEFAULT 0, created_at TEXT NOT NULL DEFAULT (datetime('now')))");
    ok &= exec("CREATE TABLE IF NOT EXISTS stamps (id TEXT PRIMARY KEY, name TEXT NOT NULL, kind TEXT NOT NULL CHECK (kind IN ('builtin','text','image','date','selection')), "
               "payload_json TEXT NOT NULL, png BLOB, sort_order INTEGER NOT NULL DEFAULT 0, created_at TEXT NOT NULL DEFAULT (datetime('now')))");
    ok &= exec("CREATE TABLE IF NOT EXISTS profiles (id TEXT PRIMARY KEY, name TEXT NOT NULL, is_default INTEGER NOT NULL DEFAULT 0, signature_id TEXT, created_at TEXT NOT NULL DEFAULT (datetime('now')))");
    ok &= exec("CREATE TABLE IF NOT EXISTS profile_fields (id TEXT PRIMARY KEY, profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE, key TEXT NOT NULL, label TEXT NOT NULL, "
               "type TEXT NOT NULL CHECK (type IN ('text','date','number','phone','email','address','choice','multiline')), value TEXT, sensitive INTEGER NOT NULL DEFAULT 0, "
               "aliases_json TEXT NOT NULL DEFAULT '[]', sort_order INTEGER NOT NULL DEFAULT 0, UNIQUE(profile_id, key))");
    ok &= exec("CREATE TABLE IF NOT EXISTS form_mappings (id TEXT PRIMARY KEY, doc_fingerprint TEXT NOT NULL, profile_id TEXT REFERENCES profiles(id) ON DELETE SET NULL, "
               "mapping_json TEXT NOT NULL, source TEXT NOT NULL CHECK (source IN ('ai','heuristic','manual')), created_at TEXT NOT NULL DEFAULT (datetime('now')), UNIQUE(doc_fingerprint, profile_id))");
    ok &= exec("CREATE TABLE IF NOT EXISTS fill_notes (key TEXT PRIMARY KEY, value TEXT)");
    m_ok = ok;
}
Db::~Db() {
    if (m_db.isOpen()) m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_conn);
}
bool Db::exec(const QString& sql) {
    QSqlQuery q(m_db);
    if (!q.exec(sql)) { m_err = q.lastError().text(); return false; }
    return true;
}

static SignatureRec readSig(QSqlQuery& q) {
    SignatureRec r;
    r.id = q.value("id").toString(); r.name = q.value("name").toString(); r.kind = q.value("kind").toString();
    r.source = q.value("source").toString(); r.svg = q.value("svg").toString(); r.png = q.value("png").toByteArray();
    r.width = q.value("width").toDouble(); r.height = q.value("height").toDouble();
    r.isDefault = q.value("is_default").toInt() != 0; r.sortOrder = q.value("sort_order").toInt();
    return r;
}
QList<SignatureRec> Db::signatures(const QString& kind) {
    QList<SignatureRec> out;
    QSqlQuery q(m_db);
    if (kind.isEmpty()) q.prepare("SELECT * FROM signatures ORDER BY sort_order, created_at, rowid");
    else { q.prepare("SELECT * FROM signatures WHERE kind = ? ORDER BY sort_order, created_at, rowid"); q.addBindValue(kind); }
    if (q.exec()) while (q.next()) out << readSig(q);
    return out;
}
std::optional<SignatureRec> Db::signature(const QString& id) {
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM signatures WHERE id = ?"); q.addBindValue(id);
    if (q.exec() && q.next()) return readSig(q);
    return std::nullopt;
}
QString Db::addSignature(SignatureRec r) {
    if (r.id.isEmpty()) r.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    bool first = signatures(r.kind).isEmpty();
    QSqlQuery m(m_db);
    m.exec("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM signatures");
    int order = m.next() ? m.value(0).toInt() : 0;
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO signatures (id,name,kind,source,svg,png,width,height,is_default,sort_order) VALUES (?,?,?,?,?,?,?,?,?,?)");
    q.addBindValue(r.id); q.addBindValue(r.name); q.addBindValue(r.kind); q.addBindValue(r.source);
    q.addBindValue(r.svg.isEmpty() ? QVariant() : QVariant(r.svg)); q.addBindValue(r.png);
    q.addBindValue(r.width); q.addBindValue(r.height); q.addBindValue(first || r.isDefault ? 1 : 0); q.addBindValue(order);
    if (!q.exec()) { m_err = q.lastError().text(); return {}; }
    if (r.isDefault && !first) setDefaultSignature(r.id);
    return r.id;
}
void Db::renameSignature(const QString& id, const QString& name) {
    QSqlQuery q(m_db); q.prepare("UPDATE signatures SET name = ? WHERE id = ?"); q.addBindValue(name); q.addBindValue(id); q.exec();
}
void Db::removeSignature(const QString& id) {
    auto s = signature(id);
    if (!s) return;
    QSqlQuery q(m_db); q.prepare("DELETE FROM signatures WHERE id = ?"); q.addBindValue(id); q.exec();
    if (s->isDefault) { auto rest = signatures(s->kind); if (!rest.isEmpty()) setDefaultSignature(rest.first().id); }
}
void Db::setDefaultSignature(const QString& id) {
    auto s = signature(id);
    if (!s) return;
    QSqlQuery a(m_db); a.prepare("UPDATE signatures SET is_default = 0 WHERE kind = ?"); a.addBindValue(s->kind); a.exec();
    QSqlQuery b(m_db); b.prepare("UPDATE signatures SET is_default = 1 WHERE id = ?"); b.addBindValue(id); b.exec();
}
std::optional<SignatureRec> Db::defaultSignature(const QString& kind) {
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM signatures WHERE kind = ? ORDER BY is_default DESC, sort_order LIMIT 1"); q.addBindValue(kind);
    if (q.exec() && q.next()) return readSig(q);
    return std::nullopt;
}

static StampRec readStamp(QSqlQuery& q) {
    StampRec r;
    r.id = q.value("id").toString(); r.name = q.value("name").toString(); r.kind = q.value("kind").toString();
    r.payload = QJsonDocument::fromJson(q.value("payload_json").toString().toUtf8()).object();
    r.png = q.value("png").toByteArray(); r.sortOrder = q.value("sort_order").toInt();
    return r;
}
QList<StampRec> Db::stamps() {
    QList<StampRec> out;
    QSqlQuery q(m_db);
    if (q.exec("SELECT * FROM stamps ORDER BY sort_order, rowid")) while (q.next()) out << readStamp(q);
    return out;
}
QString Db::addStamp(StampRec r) {
    if (r.id.isEmpty()) r.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlQuery m(m_db); m.exec("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM stamps");
    int order = m.next() ? m.value(0).toInt() : 0;
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO stamps (id,name,kind,payload_json,png,sort_order) VALUES (?,?,?,?,?,?)");
    q.addBindValue(r.id); q.addBindValue(r.name); q.addBindValue(r.kind);
    q.addBindValue(QString::fromUtf8(QJsonDocument(r.payload).toJson(QJsonDocument::Compact)));
    q.addBindValue(r.png.isEmpty() ? QVariant() : QVariant(r.png)); q.addBindValue(order);
    if (!q.exec()) { m_err = q.lastError().text(); return {}; }
    return r.id;
}
void Db::renameStamp(const QString& id, const QString& name) {
    QSqlQuery q(m_db); q.prepare("UPDATE stamps SET name = ? WHERE id = ?"); q.addBindValue(name); q.addBindValue(id); q.exec();
}
void Db::removeStamp(const QString& id) {
    QSqlQuery q(m_db); q.prepare("DELETE FROM stamps WHERE id = ?"); q.addBindValue(id); q.exec();
}
void Db::moveStamp(const QString& id, int dir) {
    auto l = stamps();
    int i = -1;
    for (int k = 0; k < l.size(); ++k) if (l[k].id == id) i = k;
    int j = i + dir;
    if (i < 0 || j < 0 || j >= l.size()) return;
    std::swap(l[i], l[j]);
    for (int k = 0; k < l.size(); ++k) {
        QSqlQuery q(m_db); q.prepare("UPDATE stamps SET sort_order = ? WHERE id = ?"); q.addBindValue(k); q.addBindValue(l[k].id); q.exec();
    }
}
QString Db::note(const QString& key, const QString& def) {
    QSqlQuery q(m_db); q.prepare("SELECT value FROM fill_notes WHERE key = ?"); q.addBindValue(key);
    return (q.exec() && q.next()) ? q.value(0).toString() : def;
}
void Db::setNote(const QString& key, const QString& value) {
    QSqlQuery q(m_db); q.prepare("INSERT INTO fill_notes (key,value) VALUES (?,?) ON CONFLICT(key) DO UPDATE SET value = excluded.value");
    q.addBindValue(key); q.addBindValue(value); q.exec();
}

} // namespace folio::sign
