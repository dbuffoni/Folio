// Auto-recovery (FR-APP-06): while a document has unsaved changes a snapshot is written every N seconds
// (settings: recovery/interval, default 30) to <dataDir>/recovery; the next start offers to restore them.
#pragma once
#include "core/app_recovery.h"
#include <QObject>
#include <QTimer>
#include <QVariantList>

namespace folio {
class DocumentPage;
class MainWindow;

class RecoveryController : public QObject {
    Q_OBJECT
public:
    explicit RecoveryController(DocumentPage* page);
    QString id() const { return m_id; }
    void snapshotNow();                     // write a snapshot if the document changed since the last one
    void discard();                         // remove the snapshot file(s)
    int snapshotsWritten() const { return m_written; }
    void setInterval(int seconds);
private:
    void onDirty(bool dirty);
    DocumentPage* m_page;
    QString m_id;
    QTimer m_timer;
    quint64 m_lastGen = 0;
    int m_written = 0;
};

namespace recoveryui {
QString dir();                                           // <dataDir>/recovery
/// Open a snapshot as a new, unsaved-changes document in `w` and drop the snapshot. Returns the page or nullptr.
DocumentPage* restore(MainWindow& w, const recovery::Entry& e);
/// Show the (QML dialog qml/app/AppRecoveryDialog.qml) "restore unsaved changes" prompt for the snapshots on disk (no-op when there are none).
void offer(MainWindow& w);
QVariantList entryRows(const QList<recovery::Entry>& entries);   // dialog rows (tests)
/// Flush the single-threaded writer queue (tests).
void waitIdle();
}
}
