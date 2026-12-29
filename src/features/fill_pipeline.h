// The OCR -> Detect -> Auto-fill -> AI pipeline of Fill & Sign (release 0.3.8, cards 342, 281, 343): the pieces every step shares.
//   (a) AreaCache   one function per page and document generation that returns the detected areas (Detect, Auto-fill, Cover and type)
//   (b) fieldSpec   one function that turns an area into a real form field (Detect > Create, Auto-fill > Apply, Cover and type)
//   (c) AI service  one set of reason texts, ONE permission dialog and ONE cost estimate for every "with AI" step (aiAuthorize),
//                   and the two vision requests (aiLocate: where the blanks are, aiReadText: the page text)
//   (d) PipeState   what the page is, published for the banner
#pragma once
#include "core/fill_detect.h"
#include "core/fill_form.h"
#include "core/smartfill.h"
#include "ui/documentpage.h"
#include <QHash>
#include <QObject>
#include <QSet>
#include <QVariantList>
#include <functional>

namespace folio {
class MainWindow;
namespace fillsign {

// ---- (a) -------------------------------------------------------------------------------------------------------
/// Detected areas per page, valid for one document generation. The detector is `fill::detectPage`, the same one Detect fields uses.
class AreaCache : public QObject {
    Q_OBJECT
public:
    struct Entry { quint64 gen = ~quint64(0); QVector<fill::Area> areas; QVector<TextLine> lines; bool picture = false; };
    explicit AreaCache(DocumentPage* p);
    /// Computes now when the page is not cached for the current generation. Never call it from a paint or mouse handler: use cached()/warm().
    const Entry& get(int page);
    /// The entry for the current generation, or nullptr (geometry for mouse handlers: they never wait for the detector).
    const Entry* cached(int page) const;
    /// Computes the page right after the current event (one at a time per page); `warmed` follows.
    void warm(int page);
signals:
    void warmed(int page);
private:
    DocumentPage* m_page;
    QHash<int, Entry> m_cache;
    QSet<int> m_pending;
};

// ---- (b) -------------------------------------------------------------------------------------------------------
/// The form field made from an area: kind, comb cells, name from the label (unique among `taken`, which is updated), tooltip = label.
/// `rect` and `fontSize` are what the caller decided (field size choice); `value` fills the new field (Auto-fill).
fill::FieldSpec fieldSpec(const fill::Area& a, const QRectF& rect, double fontSize, QSet<QString>& taken, const QString& value = {});

// ---- (c) -------------------------------------------------------------------------------------------------------
enum class AiStep { ReadText, DetectFields, MatchValues };
/// Full names, for menu, palette and the permission dialog ("Read text with AI", "Detect fields with AI", "Auto-fill with AI").
QString aiStepName(AiStep s);
/// The one set of reason texts. Detect/match reasons come from fill::aiReasonFor*.
QString aiReasonText(AiStep s, fill::AiReason r);
/// Notice text for a recognition that read little (few words, or low confidence).
QString aiReasonReadText();

struct AiPlan {
    QList<AiStep> steps;
    int pages = 1;
    QStringList labels, keys;     // MatchValues: what leaves the computer besides the picture
    int count = 0;                // number of labels
    bool image = false;           // the page picture is sent (ReadText, DetectFields, or a scan for MatchValues)
    QString reason;
};
/// The AI service is configured (asks to open the settings when it is not), ONE permission dialog for all the steps with one cost
/// estimate, and the host approval. false = declined or not set up: nothing was sent.
bool aiAuthorize(MainWindow& w, const AiPlan& plan, smartfill::AiConfig* cfgOut = nullptr);
double aiCostPerPage(const QString& model);

struct AiLocateResult { QVector<fill::Area> areas; QString error; bool cancelled = false; int done = 0; };
/// Detect fields with AI: one request per page with its picture; the boxes the model drew snap onto whole local lines. `covered` tells
/// which areas already hold a form field (they are left out). Progress card with Cancel; the GUI stays alive.
AiLocateResult aiLocate(MainWindow& w, PdfDoc& d, const QList<int>& pages, const smartfill::AiConfig& cfg, const std::function<bool(int, const QRectF&)>& covered);
struct AiReadResult { int words = 0; QString error; bool cancelled = false; };
/// Read text with AI: one request per page; the lines become words of the invisible text layer (one undo step). The field boxes are
/// always computed locally from that text afterwards.
AiReadResult aiReadText(MainWindow& w, DocumentPage* page, const QList<int>& pages, const smartfill::AiConfig& cfg);

/// What the banner and the Auto-fill panel offer after a local step came out poor: one notice, a tick per failed step.
class AiOffer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QVariantList steps READ stepList NOTIFY changed)       // [{label, checked}]
    Q_PROPERTY(bool aiReady READ aiReady NOTIFY changed)
public:
    explicit AiOffer(QObject* parent = nullptr) : QObject(parent) {}
    bool active() const { return !m_steps.isEmpty(); }
    QString text() const;
    QVariantList stepList() const;
    bool aiReady() const;
    /// A local step failed: it joins the offer (replacing its earlier reason). `page` is where it happened.
    void fail(AiStep s, const QString& reason, int page);
    /// The step came out well now (or the user started it): it leaves the offer.
    void clear(AiStep s);
    void clearAll();
    int page() const { return m_page; }
    bool has(AiStep s) const { return m_steps.contains(s); }
    QString reason(AiStep s) const { return m_reasons.value(int(s)); }
    QList<AiStep> checked() const;
    Q_INVOKABLE void setChecked(int i, bool on);
    Q_INVOKABLE void run();                                           // "Try with AI": the ticked steps, one permission
    std::function<void(const QList<AiStep>&)> runner;                 // set by the controller
signals:
    void changed();
private:
    QList<AiStep> m_steps;
    QHash<int, QString> m_reasons;
    QSet<int> m_unchecked;
    int m_page = -1;
};

// ---- (d) -------------------------------------------------------------------------------------------------------
enum class PipeState { Fillable, Flat, ScanNoText, ScanText, Detected, Matched };
QString pipeStateName(PipeState s);

} // namespace fillsign
} // namespace folio
