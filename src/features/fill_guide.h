// Fill & Sign guidance (FR-FRM-15, card 261): what kind of document this is (fillable, flat, scanned) and one clear next step.
#pragma once
#include "core/smartfill.h"
#include <QObject>
#include <QSet>
#include <QTimer>

namespace folio {
class DocumentPage;
class MainWindow;
namespace fillsign {

class GuideController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY changed)             // "fillable", "flat", "scanned"
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString actionText READ actionText NOTIFY changed)  // empty: nothing to offer
    Q_PROPERTY(QString secondaryText READ secondaryText NOTIFY changed)   // empty: no second choice (scans: skip reading)
public:
    GuideController(DocumentPage* p, MainWindow* w);
    bool shown() const { return m_shown; }
    QString kind() const { return m_kind; }
    QString text() const { return m_text; }
    QString actionText() const { return m_action; }
    QString secondaryText() const { return m_secondary; }
    /// The next step. Forms: create a profile if there is none, then open the Auto-fill review. Scans, in order: read the text (OCR),
    /// then find the fields (editable in the panel); once they exist the page is a form and the next step is Auto-fill.
    Q_INVOKABLE void run();
    Q_INVOKABLE void skip();              // scans: go on to finding the fields without reading the text
    Q_INVOKABLE void dismiss();
    void refresh();                       // evaluate now (tests)
signals:
    void changed();
private:
    DocumentPage* m_page;
    MainWindow* m_win;
    QTimer m_timer;
    QSet<int> m_dismissed, m_skipped;
    bool m_shown = false;
    QString m_kind, m_text, m_action, m_secondary;
};

} // namespace fillsign
} // namespace folio
