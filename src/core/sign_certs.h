// Signing certificates and the user's trusted certificates (SPEC §6.13, FR-SIG-01/05). The PKCS#12 file and its
// password live in the keyring (core/secrets.h); the database holds only public data. No widgets.
#pragma once
#include "core/pades.h"
#include "core/sign_db.h"
#include <QList>
#include <QString>
#include <optional>

namespace folio::sign {

struct CertRec {
    QString id, name;
    QString commonName, subject, issuer, fingerprint;
    QDateTime notAfter;
    bool selfSigned = false;
};
struct TrustedRec { QString fingerprint, name, subject; QDateTime notAfter; QByteArray der; };
struct CertSecret { QByteArray pkcs12; QString password; };

class CertStore {
public:
    explicit CertStore(Db& db);
    QList<CertRec> certs();
    std::optional<CertRec> cert(const QString& id);
    /// Reads and stores a certificate file. Returns the id, or an empty string with `error`. `*persisted` says whether
    /// the key reached the keyring (false: kept in memory for this session only).
    QString import(const QByteArray& pkcs12, const QString& password, const QString& name, QString* error, bool* persisted = nullptr);
    std::optional<CertSecret> secret(const QString& id);
    void remove(const QString& id);
    QString lastUsed();
    void setLastUsed(const QString& id);

    QList<TrustedRec> trusted();
    bool isTrusted(const QString& fingerprint);
    void trust(const QByteArray& der, const QString& name = {});
    void untrust(const QString& fingerprint);
    QList<QByteArray> trustedDer();

private:
    Db& m_db;
};

} // namespace folio::sign
