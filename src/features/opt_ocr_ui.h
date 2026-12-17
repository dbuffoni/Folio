// OCR (FR-OCR-01..06, 09): dialog, progress and the "this page is a scan" banner (qml/app/AppOcrDialog.qml, AppOcrBanner.qml).
#pragma once
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace folio {
class DocumentPage;
class MainWindow;
namespace opt {
void showOcr(MainWindow& w);
/// Recognise `pages` in a worker thread (progress + cancel), then write the text layer as one undo step.
bool runOcr(MainWindow& w, DocumentPage* page, const QList<int>& pages, const QStringList& langs, int dpi);

/// Per document: is the current page a scan (no text layer)? Drives the banner above the canvas.
class OcrBannerController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)
public:
    OcrBannerController(DocumentPage* page, MainWindow* w);
    bool shown() const { return m_shown; }
    Q_INVOKABLE void run();
    Q_INVOKABLE void dismiss();
    void refresh();                         // evaluate now (tests)
signals:
    void shownChanged();
private:
    DocumentPage* m_page; MainWindow* m_win; QTimer m_timer; QSet<int> m_dismissed; bool m_shown = false;
};
} // namespace opt
} // namespace folio
