// Certificate-based PDF signatures (PAdES baseline B-B, B-T and B-LT) on OpenSSL 3 (SPEC §6.13, FR-SIG-01..08).
// No widgets, no Qt network: every request to a server goes through the caller's Transport, so the shell can ask the
// user before a host is contacted and tests can answer without a network.
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace folio {
class PdfDoc;
}
namespace folio::pades {

struct CertInfo {
    QString subject, commonName, issuer, serial, fingerprint;   // fingerprint: SHA-256 of the DER, hex with colons
    QDateTime notBefore, notAfter;
    bool selfSigned = false;
    bool hasPrivateKey = false;
    QByteArray der;
};

/// Reads a PKCS#12 file (also the old 3DES/RC2/SHA-1 kind). On failure `error` says whether the password was wrong.
bool inspectPkcs12(const QByteArray& p12, const QString& password, CertInfo* signer, QString* error, QList<CertInfo>* chain = nullptr);
CertInfo certInfoFromDer(const QByteArray& der);

/// POSTs (or GETs when body is empty) `url`; returns the answer body, or an empty array and `*error`.
using Transport = std::function<QByteArray(const QString& url, const QByteArray& body, const QString& contentType, QString* error)>;

struct SignOptions {
    QByteArray pkcs12;
    QString password;
    int page = 0;
    QRectF rect;                  // page space; empty = invisible signature
    QString fieldName;            // an empty unsigned signature field of that name is signed in place; else a new field is made
    QString reason, location, contact;
    QByteArray picture;           // optional PNG shown in the box (from the signature library)
    QString tsaUrl;               // non-empty (and a transport) adds an RFC 3161 token (B-T)
    bool embedValidation = false; // B-LT: certificates, OCSP answers and CRLs in /DSS (needs the transport)
    bool checkRevocation = false; // refuse a revoked signing certificate (needs the transport)
    Transport transport;
    QDateTime when;               // default now
};
struct SignResult { bool ok = false; QString error, fieldName; bool timestamped = false, hasDss = false; QString revocation; };

/// Signs `inPath` and writes the result to `outPath` (same path allowed). The change is appended to the file, so
/// earlier signatures stay valid. A file with unsaved changes must be saved first.
SignResult signFile(const QString& inPath, const QString& outPath, const SignOptions& o);

enum class Status { Valid, ValidUntrusted, Invalid, Unchecked };
struct SigInfo {
    QString field, signer, reason, location, contact, detail;
    QDateTime time;
    Status status = Status::Unchecked;
    bool intact = false;          // the signed bytes still hash to the signed digest
    bool coversWholeFile = false; // nothing was appended after this signature
    bool changedAfter = false;    // the file was changed after signing
    bool timestamped = false;
    QDateTime timestampTime;
    bool hasValidationData = false;
    int byteRange[4] = {0, 0, 0, 0};
    CertInfo cert;
};
/// Names of the signature fields of `d` that are still empty.
QStringList emptySignatureFields(PdfDoc& d);
/// OCSP and CRL addresses named by a certificate (hosts the shell must ask about before contacting).
QStringList revocationUrls(const QByteArray& certDer);

/// Reads every signature of `file`. `trusted` are DER certificates the user trusts (roots or signers).
QVector<SigInfo> checkFile(const QString& path, const QList<QByteArray>& trusted);
QVector<SigInfo> checkBytes(const QByteArray& file, const QList<QByteArray>& trusted);

/// Revocation of one certificate: OCSP first, CRL as the fallback. `issuerDer` is needed for OCSP.
struct Revocation { enum State { Good, Revoked, Unknown } state = Unknown; QString detail; QByteArray ocsp, crl; };
Revocation checkRevocation(const QByteArray& certDer, const QByteArray& issuerDer, const Transport& t);

} // namespace folio::pades
