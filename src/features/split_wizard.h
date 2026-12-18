// Split wizard (FR-MRG-04..06): controller of qml/organise/SplitDialog.qml.
#pragma once
#include "core/split_ops.h"
#include "features/organise_dialogs.h"
#include <QPointer>
#include <QVariantList>
#include <atomic>
#include <memory>

namespace folio {
class DocumentPage;
class ProgressTask;

class SplitController : public DialogCtl {
    Q_OBJECT
    Q_PROPERTY(QString sourcePath READ sourcePath WRITE setSourceFile NOTIFY changed)
    Q_PROPERTY(int sourcePages READ sourcePages NOTIFY changed)
    Q_PROPERTY(int mode READ mode WRITE setModeInt NOTIFY changed)               // 0 ranges, 1 every N, 2 each page
    Q_PROPERTY(QStringList ranges READ ranges WRITE setRanges NOTIFY changed)
    Q_PROPERTY(int everyN READ everyN WRITE setEveryN NOTIFY changed)
    Q_PROPERTY(QString nameTemplate READ nameTemplate WRITE setTemplate NOTIFY changed)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY changed)
    Q_PROPERTY(int conflict READ conflictInt WRITE setConflictInt NOTIFY changed)   // 0 ask, 1 overwrite, 2 number
    Q_PROPERTY(QVariantList preview READ preview NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool canStart READ canStart NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    SplitController(MainWindow* win, DocumentPage* source = nullptr);
    ~SplitController() override;

    QString sourcePath() const { return m_srcPath; }
    bool setSourceFile(const QString& path);          // opens it (password prompt when needed); false on failure
    int sourcePages() const { return m_pages; }
    int mode() const { return int(m_mode); }
    void setModeInt(int m) { m_mode = split::Mode(m); replan(); }
    void setMode(split::Mode m) { m_mode = m; replan(); }
    QStringList ranges() const { return m_ranges; }
    void setRanges(const QStringList& r) { m_ranges = r; if (m_mode != split::Mode::Ranges) m_mode = split::Mode::Ranges; replan(); }
    Q_INVOKABLE void addRange() { m_ranges << QString(); m_mode = split::Mode::Ranges; replan(); }
    Q_INVOKABLE void removeRange(int i) { if (i >= 0 && i < m_ranges.size()) { m_ranges.removeAt(i); replan(); } }
    Q_INVOKABLE void setRange(int i, const QString& t) { if (i >= 0 && i < m_ranges.size() && m_ranges[i] != t) { m_ranges[i] = t; replan(); } }
    int everyN() const { return m_every; }
    void setEveryN(int n) { m_every = std::max(1, n); m_mode = split::Mode::EveryN; replan(); }
    QString nameTemplate() const { return m_template; }
    void setTemplate(const QString& t) { m_template = t; replan(); }
    QString folder() const { return m_folder; }
    void setFolder(const QString& f) { m_folder = f; replan(); }
    int conflictInt() const { return int(m_conflict); }
    void setConflictInt(int c) { m_conflict = split::Conflict(c); replan(); }
    void setConflict(split::Conflict c) { m_conflict = c; replan(); }

    QVariantList preview() const;
    int previewCount() const { return int(m_plan.size()); }
    QString previewName(int i) const { return m_plan.value(i).name; }
    bool previewConflict(int i) const { return m_plan.value(i).conflict; }
    QString info() const;
    QString error() const { return m_error; }
    bool canStart() const { return !m_busy && !m_plan.isEmpty() && m_error.isEmpty() && !m_folder.isEmpty(); }
    bool busy() const { return m_busy; }
    /// Runs in a worker; `task` (optional) shows progress and can cancel. Asks what to do about existing files when the policy is "ask".
    Q_INVOKABLE void start(folio::ProgressTask* task = nullptr);
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void finished(const QStringList& written, const QStringList& skipped, bool cancelled, const QString& error);

private:
    void replan();
    DocumentPage* m_page;
    split::Mode m_mode = split::Mode::EveryN;
    QStringList m_ranges{QString()};
    int m_every = 1;
    QString m_template = QString::fromLatin1(split::kDefaultTemplate), m_folder;
    split::Conflict m_conflict = split::Conflict::Ask;
    std::unique_ptr<PdfDoc> m_doc;
    QString m_srcPath;
    int m_pages = 0;
    QList<split::PlannedFile> m_plan;
    QString m_error;
    bool m_busy = false;
    bool m_useDocBytes = false;
    std::shared_ptr<std::atomic<bool>> m_cancel;
};

void showSplitWizard(MainWindow& w, DocumentPage* source = nullptr);

} // namespace folio
