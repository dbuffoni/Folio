#include "core/profile_data.h"
#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>

namespace folio::profile {

static FieldDef t(const char* key, const char* label, const char* type, QStringList aliases, bool sens = false) { return {key, label, type, aliases, sens}; }

QStringList presetKeys() { return {"identity", "address", "contacts", "company", "bank", "dates"}; }
QStringList defaultPresets() { return {"identity", "address", "contacts"}; }
QList<FieldDef> preset(const QString& k) {
    if (k == "identity") return {
        t("first_name", "First name", "text", {"given name", "forename", "nome"}),
        t("last_name", "Last name", "text", {"surname", "family name", "cognome"}),
        t("full_name", "Full name", "text", {"name", "name and surname", "nome e cognome", "nominativo"}),
        t("birth_date", "Date of birth", "date", {"birth date", "dob", "born on", "data di nascita", "nato il"}),
        t("birth_place", "Place of birth", "text", {"birthplace", "born in", "luogo di nascita", "nato a"}),
        t("nationality", "Nationality", "text", {"citizenship", "cittadinanza", "nazionalità"}),
        t("tax_id", "Tax code", "text", {"tax id", "tax number", "fiscal code", "ssn", "tin", "codice fiscale"}, true),
        t("id_number", "ID document number", "text", {"passport number", "id card number", "document number", "numero documento", "carta d'identità"}, true)};
    if (k == "address") return {
        t("street", "Street address", "address", {"address", "address line 1", "street", "indirizzo", "via", "residenza"}),
        t("postal_code", "Postal code", "text", {"zip", "zip code", "postcode", "cap"}),
        t("city", "City", "text", {"town", "city / town", "comune", "città", "località"}),
        t("province", "Province / State", "text", {"state", "region", "county", "provincia", "prov"}),
        t("country", "Country", "text", {"nation", "paese", "stato", "nazione"})};
    if (k == "contacts") return {
        t("email", "Email", "email", {"e-mail", "email address", "posta elettronica", "indirizzo email"}),
        t("phone", "Phone", "phone", {"telephone", "phone number", "mobile", "cell", "telefono", "cellulare", "recapito telefonico"})};
    if (k == "company") return {
        t("company", "Company name", "text", {"organisation", "organization", "employer", "business name", "azienda", "società", "ragione sociale", "datore di lavoro"}),
        t("vat_number", "VAT number", "text", {"vat", "vat id", "partita iva", "p.iva", "p. iva"}),
        t("job_title", "Job title", "text", {"position", "role", "occupation", "profession", "professione", "qualifica", "mansione"})};
    if (k == "bank") return {
        t("iban", "IBAN", "text", {"bank account", "account number", "conto corrente", "coordinate bancarie"}, true),
        t("bic", "BIC / SWIFT", "text", {"swift", "swift code", "bic code"}),
        t("bank_name", "Bank name", "text", {"bank", "banca", "istituto di credito"})};
    if (k == "dates") return {t("today", "Today's date", "date", {"date", "data", "date of signature", "data odierna", "signed on", "lì"})};
    return {};
}

QString slugKey(const QString& raw) {
    QString s = raw.trimmed().toLower().normalized(QString::NormalizationForm_D);
    s.remove(QRegularExpression("[\\x{0300}-\\x{036f}]"));
    s.replace(QRegularExpression("[^a-z0-9]+"), "_");
    s.remove(QRegularExpression("^_+|_+$"));
    return s;
}
QString uniqueKey(const QString& label, const QStringList& taken) {
    QString base = slugKey(label);
    if (base.isEmpty()) base = "field";
    if (!taken.contains(base)) return base;
    for (int n = 2;; ++n) if (!taken.contains(base + "_" + QString::number(n))) return base + "_" + QString::number(n);
}
QString validate(const QString& type, const QString& value) {
    QString v = value.trimmed();
    if (v.isEmpty()) return {};
    if (type == "date") {
        QDate d = QDate::fromString(v, "yyyy-MM-dd");
        return d.isValid() ? QString() : QObject::tr("Enter a date as YYYY-MM-DD");
    }
    if (type == "email") return QRegularExpression("^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$").match(v).hasMatch() ? QString() : QObject::tr("Enter a valid e-mail address");
    if (type == "number") { bool ok; v.toDouble(&ok); return ok ? QString() : QObject::tr("Enter a number"); }
    if (type == "phone") return QRegularExpression("^[+()\\d\\s./-]{5,}$").match(v).hasMatch() ? QString() : QObject::tr("Enter a phone number");
    return {};
}

// ---------------------------------------------------------------- store
static Field readField(QSqlQuery& q) {
    Field f;
    f.id = q.value("id").toString(); f.key = q.value("key").toString(); f.label = q.value("label").toString();
    f.type = q.value("type").toString(); f.value = q.value("value").toString(); f.sensitive = q.value("sensitive").toInt() != 0;
    for (auto v : QJsonDocument::fromJson(q.value("aliases_json").toString().toUtf8()).array()) f.aliases << v.toString();
    f.sortOrder = q.value("sort_order").toInt();
    return f;
}
static void loadFields(QSqlDatabase& db, Profile& p) {
    QSqlQuery q(db);
    q.prepare("SELECT * FROM profile_fields WHERE profile_id = ? ORDER BY sort_order, rowid"); q.addBindValue(p.id);
    if (q.exec()) while (q.next()) p.fields << readField(q);
}
QList<Profile> Store::profiles() {
    QList<Profile> out;
    QSqlQuery q(m_db.handle());
    if (q.exec("SELECT id,name,is_default FROM profiles ORDER BY created_at, rowid"))
        while (q.next()) { Profile p; p.id = q.value(0).toString(); p.name = q.value(1).toString(); p.isDefault = q.value(2).toInt() != 0; out << p; }
    for (auto& p : out) loadFields(m_db.handle(), p);
    return out;
}
std::optional<Profile> Store::get(const QString& id) {
    for (auto& p : profiles()) if (p.id == id) return p;
    return std::nullopt;
}
std::optional<Profile> Store::defaultProfile() {
    auto l = profiles();
    for (auto& p : l) if (p.isDefault) return p;
    if (!l.isEmpty()) return l.first();
    return std::nullopt;
}
QString Store::create(const QString& name, const QStringList& presets) {
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    bool first = profiles().isEmpty();
    QSqlQuery q(m_db.handle());
    q.prepare("INSERT INTO profiles (id,name,is_default) VALUES (?,?,?)");
    q.addBindValue(id); q.addBindValue(name); q.addBindValue(first ? 1 : 0);
    if (!q.exec()) return {};
    for (const auto& k : presets) for (const auto& d : preset(k)) addField(id, d);
    return id;
}
void Store::rename(const QString& id, const QString& name) {
    QSqlQuery q(m_db.handle()); q.prepare("UPDATE profiles SET name = ? WHERE id = ?"); q.addBindValue(name); q.addBindValue(id); q.exec();
}
void Store::remove(const QString& id) {
    auto p = get(id);
    QSqlQuery q(m_db.handle()); q.prepare("DELETE FROM profiles WHERE id = ?"); q.addBindValue(id); q.exec();
    if (p && p->isDefault) { auto l = profiles(); if (!l.isEmpty()) setDefault(l.first().id); }
}
void Store::setDefault(const QString& id) {
    QSqlQuery a(m_db.handle()); a.exec("UPDATE profiles SET is_default = 0");
    QSqlQuery b(m_db.handle()); b.prepare("UPDATE profiles SET is_default = 1 WHERE id = ?"); b.addBindValue(id); b.exec();
}
void Store::setValue(const QString& pid, const QString& key, const QString& value) {
    QSqlQuery q(m_db.handle()); q.prepare("UPDATE profile_fields SET value = ? WHERE profile_id = ? AND key = ?");
    q.addBindValue(value); q.addBindValue(pid); q.addBindValue(key); q.exec();
}
QString Store::addField(const QString& pid, const FieldDef& d, const QString& value) {
    auto p = get(pid);
    QStringList taken; int order = 0;
    if (p) for (auto& f : p->fields) { taken << f.key; order = std::max(order, f.sortOrder + 1); }
    QString key = d.key.isEmpty() ? uniqueKey(d.label, taken) : (taken.contains(d.key) ? uniqueKey(d.key, taken) : d.key);
    QSqlQuery q(m_db.handle());
    q.prepare("INSERT INTO profile_fields (id,profile_id,key,label,type,value,sensitive,aliases_json,sort_order) VALUES (?,?,?,?,?,?,?,?,?)");
    q.addBindValue(QUuid::createUuid().toString(QUuid::WithoutBraces)); q.addBindValue(pid); q.addBindValue(key); q.addBindValue(d.label);
    q.addBindValue(d.type.isEmpty() ? "text" : d.type); q.addBindValue(value); q.addBindValue(d.sensitive ? 1 : 0);
    q.addBindValue(QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(d.aliases)).toJson(QJsonDocument::Compact))); q.addBindValue(order);
    return q.exec() ? key : QString();
}
void Store::removeField(const QString& pid, const QString& key) {
    QSqlQuery q(m_db.handle()); q.prepare("DELETE FROM profile_fields WHERE profile_id = ? AND key = ?"); q.addBindValue(pid); q.addBindValue(key); q.exec();
}
void Store::moveField(const QString& pid, const QString& key, int dir) {
    auto p = get(pid); if (!p) return;
    auto& l = p->fields;
    int i = -1; for (int k = 0; k < l.size(); ++k) if (l[k].key == key) i = k;
    int j = i + dir; if (i < 0 || j < 0 || j >= l.size()) return;
    l.swapItemsAt(i, j);
    for (int k = 0; k < l.size(); ++k) { QSqlQuery q(m_db.handle()); q.prepare("UPDATE profile_fields SET sort_order = ? WHERE id = ?"); q.addBindValue(k); q.addBindValue(l[k].id); q.exec(); }
}
bool Store::changeLabel(const QString& pid, const QString& key, const QString& label, const QStringList& aliases) {
    if (label.trimmed().isEmpty()) return false;
    QSqlQuery q(m_db.handle()); q.prepare("UPDATE profile_fields SET label = ?, aliases_json = ? WHERE profile_id = ? AND key = ?");
    q.addBindValue(label); q.addBindValue(QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(aliases)).toJson(QJsonDocument::Compact))); q.addBindValue(pid); q.addBindValue(key);
    return q.exec();
}

// ---------------------------------------------------------------- matching
QStringList tokens(const QString& in) {
    static const QSet<QString> stop = {"the", "of", "your", "di", "del", "della", "il", "la", "lo", "e", "and", "no", "n", "nr", "num", "numero", "number", "please", "enter", "inserire"};
    QString s = in.normalized(QString::NormalizationForm_D);
    s.remove(QRegularExpression("[\\x{0300}-\\x{036f}]"));
    s.replace(QRegularExpression("([a-z])([A-Z])"), "\\1 \\2");
    s = s.toLower();
    s.replace(QRegularExpression("[^a-z0-9]+"), " ");
    QStringList raw = s.split(' ', Qt::SkipEmptyParts), out;
    for (auto& t : raw) if (t.size() > 1 || t[0].isDigit()) out << t;
    QStringList filtered;
    for (auto& t : out) if (!stop.contains(t) || out.size() == 1) filtered << t;
    return filtered;
}
static int editDistance(const QString& a, const QString& b) {
    QVector<int> prev(b.size() + 1);
    for (int i = 0; i <= b.size(); ++i) prev[i] = i;
    for (int i = 1; i <= a.size(); ++i) {
        int last = prev[0]; prev[0] = i;
        for (int j = 1; j <= b.size(); ++j) {
            int cur = prev[j];
            prev[j] = std::min({prev[j] + 1, prev[j - 1] + 1, last + (a[i - 1] == b[j - 1] ? 0 : 1)});
            last = cur;
        }
    }
    return prev[b.size()];
}
static double tokenMatch(const QString& a, const QString& b) {
    if (a == b) return 1;
    if (a.size() >= 4 && b.size() >= 4) {
        if (a.startsWith(b) || b.startsWith(a)) return 0.85;
        if (editDistance(a, b) <= 1) return 0.8;
    }
    return 0;
}
double tokenSetRatio(const QString& a, const QString& b) {
    auto ta = tokens(a), tb = tokens(b);
    if (ta.isEmpty() || tb.isEmpty()) return 0;
    auto cover = [](const QStringList& xs, const QStringList& ys) {
        double sum = 0;
        for (auto& x : xs) { double best = 0; for (auto& y : ys) best = std::max(best, tokenMatch(x, y)); sum += best; }
        return sum / xs.size();
    };
    double ab = cover(ta, tb), ba = cover(tb, ta);
    return (ab == 0 || ba == 0) ? 0 : 2 * ab * ba / (ab + ba);
}
double containsPhrase(const QString& label, const QString& name) {
    auto tn = tokens(name);
    if (tn.size() < 2) return 0;
    auto tl = tokens(label);
    for (auto& t : tn) { bool ok = false; for (auto& l : tl) if (tokenMatch(t, l) >= 0.85) ok = true; if (!ok) return 0; }
    return 0.8;
}
bool truthy(const QString& v) { return QRegularExpression("^(true|yes|y|si|sì|x|1|on)$", QRegularExpression::CaseInsensitiveOption).match(v.trimmed()).hasMatch(); }

QString formatDateFor(const QString& iso, const QString& hintIn) {
    QDate d = QDate::fromString(iso.trimmed(), "yyyy-MM-dd");
    if (!d.isValid()) return iso;
    QString hint = hintIn.toLower();
    if (QRegularExpression("mm[/.-]dd").match(hint).hasMatch()) return d.toString("MM/dd/yyyy");
    if (QRegularExpression("yyyy[/.-]mm").match(hint).hasMatch()) return d.toString("yyyy-MM-dd");
    if (QRegularExpression("(dd|gg)[/.-]mm").match(hint).hasMatch()) return d.toString("dd/MM/yyyy");
    return iso;
}

QList<Match> match(const QList<Candidate>& cands, const Profile& p) {
    QList<Match> out;
    for (const auto& c : cands) {
        Match m; m.ref = c.ref;
        double best = 0; const Field* bf = nullptr;
        for (const auto& f : p.fields) {
            QStringList names = QStringList{f.label, QString(f.key).replace('_', ' ')} + f.aliases;
            double score = 0;
            for (auto& n : names) score = std::max({score, tokenSetRatio(c.label, n), containsPhrase(c.label, n)});
            if (score > best) { best = score; bf = &f; }
        }
        if (bf && best >= kThreshold) {
            m.profileKey = bf->key; m.confidence = best;
            if (c.fieldType == "date" || bf->type == "date") m.value = formatDateFor(bf->value, c.label);
            else m.value = bf->value;
            if (c.fieldType == "checkbox") m.value = truthy(bf->value) ? "true" : "false";
            if (c.fieldType == "choice" || c.fieldType == "radio") {
                QString pick;
                for (auto& o : c.options) if (o.compare(bf->value, Qt::CaseInsensitive) == 0 || tokenSetRatio(o, bf->value) >= 0.8) { pick = o; break; }
                m.value = pick;
                if (pick.isEmpty()) { m.profileKey.clear(); m.confidence = best * 0.5; }
            }
            if (bf && bf->value.isEmpty()) { m.profileKey.clear(); m.value.clear(); }
        } else m.confidence = best * 0.5;
        m.level = m.confidence >= 0.85 ? "high" : m.confidence >= 0.6 ? "medium" : "low";
        out << m;
    }
    return out;
}

} // namespace folio::profile
