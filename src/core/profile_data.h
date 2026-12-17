// Profiles (FR-FRM-20, FR-FRM-10 local part): presets, storage and the local label matcher for Auto-fill.
#pragma once
#include "core/sign_db.h"
#include <QMap>
#include <QStringList>

namespace folio::profile {

struct FieldDef { QString key, label, type; QStringList aliases; bool sensitive = false; };
struct Field { QString id, key, label, type, value; bool sensitive = false; QStringList aliases; int sortOrder = 0; };
struct Profile { QString id, name; bool isDefault = false; QList<Field> fields;
    QString value(const QString& key) const { for (auto& f : fields) if (f.key == key) return f.value; return {}; } };

QStringList presetKeys();                       // identity address contacts company bank dates
QStringList defaultPresets();                   // identity address contacts
QList<FieldDef> preset(const QString& key);
QString slugKey(const QString& raw);
QString uniqueKey(const QString& label, const QStringList& taken);
/// Validation of a typed value: returns an empty string when fine, else a message (dates ISO, e-mail, number, phone).
QString validate(const QString& type, const QString& value);

class Store {
public:
    explicit Store(sign::Db& db) : m_db(db) {}
    QList<Profile> profiles();
    std::optional<Profile> get(const QString& id);
    std::optional<Profile> defaultProfile();
    QString create(const QString& name, const QStringList& presets);     // first profile becomes the default
    void rename(const QString& id, const QString& name);
    void remove(const QString& id);
    void setDefault(const QString& id);
    void setValue(const QString& profileId, const QString& key, const QString& value);
    QString addField(const QString& profileId, const FieldDef& def, const QString& value = {});   // returns the key used
    void removeField(const QString& profileId, const QString& key);
    void moveField(const QString& profileId, const QString& key, int direction);
    bool changeLabel(const QString& profileId, const QString& key, const QString& label, const QStringList& aliases);
private:
    sign::Db& m_db;
};

// ---- local matching (smartfill-match.ts) ----
QStringList tokens(const QString& s);
double tokenSetRatio(const QString& a, const QString& b);
double containsPhrase(const QString& label, const QString& name);
struct Candidate { QString ref; QString label; QString fieldType; /*text|date|checkbox|radio|choice|multiline|number*/ QStringList options; };
struct Match { QString ref; QString profileKey; double confidence = 0; QString value; QString level; /*high|medium|low*/ };
constexpr double kThreshold = 0.72;
/// Best profile entry per candidate by label/key/alias similarity. Checkbox/radio matches carry value "true"/option text.
QList<Match> match(const QList<Candidate>& candidates, const Profile& p);
bool truthy(const QString& v);
/// Date stored ISO, shown in the pattern hinted by the field label (dd/mm/yyyy, mm/dd/yyyy, yyyy-mm-dd), else unchanged.
QString formatDateFor(const QString& iso, const QString& labelHint);

} // namespace folio::profile
