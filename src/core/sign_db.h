// SQLite persistence (QtSql) for the signature library, stamp library and profiles (SPEC §9).
// Opened on settings::dataDir()/folio.db by the UI layer; tests use a temp file. No widgets.
#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <optional>

namespace folio::sign {

struct SignatureRec {
    QString id, name, kind /*signature|initials*/, source /*drawn|typed|image*/, svg;
    QByteArray png;                 // transparent raster at 3x
    double width = 0, height = 0;   // natural size, points
    bool isDefault = false;
    int sortOrder = 0;
};
struct StampRec {
    QString id, name, kind /*builtin|text|image|date|selection*/;
    QJsonObject payload;
    QByteArray png;
    int sortOrder = 0;
};

class Db {
public:
    /// Opens (and migrates) the database at `path`. ok() tells whether it worked.
    explicit Db(const QString& path);
    ~Db();
    Db(const Db&) = delete;
    bool ok() const { return m_ok; }
    QString lastError() const { return m_err; }
    QSqlDatabase& handle() { return m_db; }

    // ---- signatures (FR-STM-01) ----
    QList<SignatureRec> signatures(const QString& kind = {});
    std::optional<SignatureRec> signature(const QString& id);
    /// Adds (assigning id and sort order); the first of its kind becomes the default. Returns the id.
    QString addSignature(SignatureRec r);
    void renameSignature(const QString& id, const QString& name);
    void removeSignature(const QString& id);
    void setDefaultSignature(const QString& id);
    std::optional<SignatureRec> defaultSignature(const QString& kind);

    // ---- stamps (FR-STM-07) ----
    QList<StampRec> stamps();
    QString addStamp(StampRec r);
    void renameStamp(const QString& id, const QString& name);
    void removeStamp(const QString& id);
    void moveStamp(const QString& id, int direction);

    // ---- generic key/value for small UI state (table created here, own name) ----
    QString note(const QString& key, const QString& def = {});
    void setNote(const QString& key, const QString& value);

private:
    bool exec(const QString& sql);
    QSqlDatabase m_db;
    QString m_conn;
    bool m_ok = false;
    QString m_err;
};

} // namespace folio::sign
