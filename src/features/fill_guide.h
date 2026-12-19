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
public:
    GuideController(DocumentPage* p, MainWindow* w);
    bool shown() const { return m_shown; }
    QString kind() const { return m_kind; }
    QString text() const { return m_text; }
    QString actionText() const { return m_action; }
    /// The next step: create a profile if there is none, read a scan (OCR), then open the Auto-fill review.
    Q_INVOKABLE void run();
    Q_INVOKABLE void dismiss();
    void refresh();                       // evaluate now (tests)
signals:
    void changed();
private:
    DocumentPage* m_page;
    MainWindow* m_win;
    QTimer m_timer;
    QSet<int> m_dismissed;
    bool m_shown = false;
    QString m_kind, m_text, m_action;
};

} // namespace fillsign
} // namespace folio
