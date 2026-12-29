// The ONE banner on the canvas (cards 343, 342, FR-FRM-15): what this page is and the single next step. It replaces the Fill & Sign guide,
// the "This form has N fields" strip and the generic OCR banner: never two banners at once. Priority: a blocking problem (XFA), then the
// "Try with AI" offer after a poor local step, then the next pipeline step (information, such as the field count, is part of its text).
#pragma once
#include "core/smartfill.h"
#include <QObject>
#include <QHash>
#include <QSet>
#include <QTimer>

namespace folio {
class DocumentPage;
class MainWindow;
namespace fillsign {

class GuideController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY changed)             // "fillable", "flat", "scanned", "ai" (the offer), "blocked", "scan" (other modes)
    Q_PROPERTY(QString state READ state NOTIFY changed)           // pipeline state: fillable / flat / scan-no-text / scan-text / detected / matched
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString actionText READ actionText NOTIFY changed)  // empty: nothing to offer
    Q_PROPERTY(QString secondaryText READ secondaryText NOTIFY changed)   // Skip reading / Detect fields; empty: none
    Q_PROPERTY(QString secondary2Text READ secondary2Text NOTIFY changed) // scans without text: Detect fields next to Skip reading
    Q_PROPERTY(QObject* offer READ offerObj CONSTANT)
public:
    GuideController(DocumentPage* p, MainWindow* w);
    bool shown() const { return m_shown; }
    QString kind() const { return m_kind; }
    QString state() const { return m_state; }
    QString text() const { return m_text; }
    QString actionText() const { return m_action; }
    QString secondaryText() const { return m_secondary; }
    QString secondary2Text() const { return m_secondary2; }
    QObject* offerObj() const;
    /// The primary action. Fill & Sign: Auto-fill (a scan is read first, fields are detected where there are none, the values are matched,
    /// ONE review list opens). The offer: Try with AI. Other modes: Read text (OCR).
    Q_INVOKABLE void run();
    Q_INVOKABLE void skip();              // scans: go on without reading the text; flat pages: Detect fields only
    Q_INVOKABLE void secondary2();        // scans without text: Detect fields only (reads the text first unless skipped)
    Q_INVOKABLE void dismiss();
    void refresh();                       // evaluate now (tests)
signals:
    void changed();
private:
    QString stateKey(int page) const;
    void detectOnly();
    bool d_hasText(int pg) const;
    DocumentPage* m_page;
    MainWindow* m_win;
    QTimer m_timer;
    QHash<int, QString> m_dismissed;      // page -> the state it was dismissed in; the banner returns only when the page state changes
    QHash<int, int> m_acted;              // pages where Auto-fill was pressed -> whether they had text then: the banner returns only for the offer or when that changes
    bool m_shown = false;
    QString m_kind, m_state, m_text, m_action, m_secondary, m_secondary2;
};

} // namespace fillsign
} // namespace folio
