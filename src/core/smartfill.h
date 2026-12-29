// Smart Fill (FR-AIF-02..04, 07..09, 12, 13) and Fill & Sign guidance (FR-FRM-15): the AI request/response contract, the local
// transforms, document classification, form fingerprints and remembered mappings. The model only ever gets field labels and
// profile *keys*; values are applied locally. No widgets.
#pragma once
#include "core/pdfdoc.h"
#include "core/profile_data.h"
#include "core/sign_db.h"
#include <QJsonObject>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QSet>
#include <QString>
#include <QStringList>

namespace folio::smartfill {

// ---- configuration (key in the keyring, the rest in settings) ----
struct AiConfig {
    // Defaults offered before anything is saved: Claude Haiku 5.5 through OpenRouter (as good as Sonnet 5.5 at finding fields, about a twelfth of the cost).
    // Nothing is contacted until the person adds a key and approves the server.
    QString baseUrl = QStringLiteral("https://openrouter.ai/api/v1");
    QString model = QStringLiteral("anthropic/claude-haiku-5.5");
    bool includeImage = false;      // send the page image (scans): off by default
    QString apiKey;                 // not stored with the rest
    bool local() const;             // loopback host: no key needed, data stays on this computer
    bool configured() const;
    QString endpoint() const;       // <baseUrl>/chat/completions
};
AiConfig loadConfig();
void saveConfig(const AiConfig& c);

// ---- the contract ----
struct FieldInfo { QString ref, label, type, context; QStringList options; int page = 0; };
struct Mapping { QString ref, profileKey, transform; double confidence = 0; };
struct Parsed { QList<Mapping> mappings; QString error; };

QStringList transformIds();
/// JSON body for /chat/completions: field labels and profile keys only (and the page image when given).
QByteArray buildRequest(const AiConfig& c, const QList<FieldInfo>& fields, const profile::Profile& p, const QByteArray& pagePng = {});
/// Validates the model's answer: unknown refs, keys and transforms are dropped, confidence is clamped.
Parsed parseResponse(const QByteArray& body, const QSet<QString>& refs, const profile::Profile& p);
QString applyTransform(const QString& transform, const QString& value);
/// What the pre-flight dialog shows: every label that will leave the computer.
QStringList preflightLabels(const QList<FieldInfo>& fields);

/// One blocking request to the model (worker thread). Returns the parsed mappings or an error text.
Parsed callModel(const AiConfig& c, const QList<FieldInfo>& fields, const profile::Profile& p, const QByteArray& pagePng = {});
// ---- locating the fields on a page picture (scans and photos: the local line detector is the first choice) ----
struct LocatedField { QString label, kind; QRectF box; };           // kind: "line", "dots", "box" or "checkbox"; box in page space (pt, y down)
struct Located { QList<LocatedField> fields; QString error; };
/// Request: the page picture (`px` is its size in pixels), asking for every blank with its label and a box in pixels. Nothing from the profile.
QByteArray buildLocateRequest(const AiConfig& c, const QByteArray& pagePng, const QSize& px);
/// Validates the answer: boxes are clamped to the picture, tiny or invalid ones dropped, pixels converted to page space.
Located parseLocate(const QByteArray& body, const QSize& px, const QSizeF& pageSize);
/// One blocking request (worker thread).
Located locateFields(const AiConfig& c, const QByteArray& pagePng, const QSize& px, const QSizeF& pageSize);

// ---- reading the text of a page picture (card 281: fallback when the local OCR found little) ----
struct TranscribedLine { QString text; QRectF box; };                     // box in page space (pt, y down)
struct Transcribed { QList<TranscribedLine> lines; QString error; };
/// Request: the page picture, asking for the text line by line with a box in pixels. Nothing from the profile.
QByteArray buildTranscribeRequest(const AiConfig& c, const QByteArray& pagePng, const QSize& px);
/// Validates the answer: boxes are clamped to the picture, empty or invalid lines dropped, pixels converted to page space.
Transcribed parseTranscribe(const QByteArray& body, const QSize& px, const QSizeF& pageSize);
/// One blocking request (worker thread).
Transcribed transcribePage(const AiConfig& c, const QByteArray& pagePng, const QSize& px, const QSizeF& pageSize);

/// Settings → AI → Test connection: a tiny request that must come back as JSON. Empty string = works.
QString testConnection(const AiConfig& c);

// ---- documents ----
enum class DocKind { Fillable, Flat, Scanned };
DocKind classify(PdfDoc& d, int page);
/// Stable id of a form: field names and types for fillable forms, normalised printed text for flat ones, a coarse image hash for scans.
QString fingerprint(PdfDoc& d);

// ---- remembered mappings (FR-AIF-08) ----
class MappingStore {
public:
    explicit MappingStore(sign::Db& db) : m_db(db) {}
    /// {fieldKey: {"k": profileKey, "t": transform}}
    void save(const QString& fingerprint, const QString& profileId, const QJsonObject& mapping, const QString& source);
    QJsonObject load(const QString& fingerprint, const QString& profileId, QString* source = nullptr);
    void forget(const QString& fingerprint);
    /// Forgets every mapping that uses a profile key (the key was renamed or removed).
    void forgetKey(const QString& profileKey);
private:
    sign::Db& m_db;
};

} // namespace folio::smartfill
