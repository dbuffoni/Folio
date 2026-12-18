// Merge wizard (FR-MRG-01..03) and Images to PDF (FR-OPT-03, same engine, images only): controller of
// qml/organise/MergeDialog.qml. The list of sources is a model; inspection, merging and cancelling run off the GUI thread.
#pragma once
#include "core/merge_ops.h"
#include "features/organise_dialogs.h"
#include <QAbstractListModel>
#include <QPointer>
#include <atomic>
#include <memory>

namespace folio {
class ProgressTask;

class MergeController : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool imagesOnly READ imagesOnly CONSTANT)
    Q_PROPERTY(bool showPictureOptions READ showPictureOptions NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(int totalPages READ totalPages NOTIFY changed)
    Q_PROPERTY(int problemRows READ problemRows NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(bool bookmarks READ bookmarks WRITE setBookmarks NOTIFY changed)
    Q_PROPERTY(bool keepForms READ keepForms WRITE setKeepForms NOTIFY changed)
    Q_PROPERTY(bool unify READ unify WRITE setUnify NOTIFY changed)
    Q_PROPERTY(int pageSize READ pageSize WRITE setPageSize NOTIFY changed)
    Q_PROPERTY(int orientation READ orientation WRITE setOrientation NOTIFY changed)
    Q_PROPERTY(int fit READ fit WRITE setFit NOTIFY changed)
    Q_PROPERTY(int margin READ margin WRITE setMargin NOTIFY changed)
public:
    enum Role { NameRole = Qt::UserRole + 1, PathRole, PagesRole, RangeRole, SizeRole, StatusRole, ProblemRole, ThumbRole, EditableRole, NeedsPasswordRole };
    MergeController(MainWindow* win, bool imagesOnly = false);
    ~MergeController() override;

    int rowCount(const QModelIndex& = {}) const override { return int(m_rows.size()); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool imagesOnly() const { return m_images; }
    bool showPictureOptions() const;
    // ---- list ----
    Q_INVOKABLE void addFiles(const QStringList& paths);        // PDFs and images; folders are expanded
    Q_INVOKABLE void addUrls(const QList<QUrl>& urls);
    int count() const { return int(m_rows.size()); }
    QString rowPath(int row) const { return m_rows.value(row).src.path; }
    QString rowStatus(int row) const;
    Q_INVOKABLE QStringList pickFiles(const QString& title, const QString& filter);
    Q_INVOKABLE QString pickFolder(const QString& title);
    Q_INVOKABLE void setRowRange(int row, const QString& range);
    Q_INVOKABLE void setRowPassword(int row, const QString& pw);
    Q_INVOKABLE void askPassword(int row);
    Q_INVOKABLE void moveRow(int from, int to);
    Q_INVOKABLE void removeRow(int row);
    Q_INVOKABLE void sortRows(bool byDate);
    Q_INVOKABLE void waitForInspection();
    bool ready() const;
    bool busy() const { return m_busy; }
    int totalPages() const;
    int problemRows() const;
    QString summary() const;

    // ---- options ----
    merge::Options options() const;
    void setOptions(bool bookmarks, bool keepForms, bool unify);
    void setImageOptions(const merge::ImagePageOptions& o);
    bool bookmarks() const { return m_bookmarks; }
    void setBookmarks(bool v) { m_bookmarks = v; emit changed(); }
    bool keepForms() const { return m_forms; }
    void setKeepForms(bool v) { m_forms = v; emit changed(); }
    bool unify() const { return m_unify; }
    void setUnify(bool v) { m_unify = v; emit changed(); }
    int pageSize() const { return m_pageSize; }
    void setPageSize(int v) { m_pageSize = v; emit changed(); }
    int orientation() const { return m_orient; }
    void setOrientation(int v) { m_orient = v; emit changed(); }
    int fit() const { return m_fit; }
    void setFit(int v) { m_fit = v; emit changed(); }
    int margin() const { return m_margin; }
    void setMargin(int v) { m_margin = v; emit changed(); }

    // ---- run ----
    /// Merge in the background. With an empty `savePath` the result opens in a new tab, otherwise it is written there.
    /// `task` (optional) receives progress and cancel requests.
    Q_INVOKABLE void start(const QString& savePath = {}, folio::ProgressTask* task = nullptr);
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void merged(bool ok, const QString& path);       // after start(): finished (ok == false: error or cancelled)

private:
    struct Row { int id = 0; merge::Source src; merge::SourceInfo info; bool inspected = false; QString thumbKey; };
    int indexOfId(int id) const;
    void addPath(const QString& path);
    void inspectRow(int id);
    QString problemText(const Row& r) const;
    MainWindow* m_win;
    bool m_images;
    QVector<Row> m_rows;
    int m_nextId = 1;
    bool m_busy = false;
    bool m_bookmarks = true, m_forms = true, m_unify = false;
    int m_pageSize = int(merge::PageSize::A4), m_orient = int(merge::Orientation::Auto), m_fit = int(merge::Fit::Fit), m_margin = 2;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QString m_key;
};

/// The one merge/images-to-PDF flow used by the menu, the Home tiles and the tests' dialog hooks.
void showMergeWizard(MainWindow& w, const QStringList& files = {});
void showImagesToPdf(MainWindow& w, const QStringList& files = {});

} // namespace folio
