// Merge wizard (FR-MRG-01..03) and Images to PDF (FR-OPT-03, same engine, images only).
#pragma once
#include "core/merge_ops.h"
#include <QDialog>
#include <QHash>
#include <QPointer>
#include <atomic>
#include <memory>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;
class QDoubleSpinBox;
class QGroupBox;

namespace folio {
class MainWindow;

class MergeWizard : public QDialog {
    Q_OBJECT
public:
    enum Columns { ColName, ColPages, ColRange, ColSize, ColStatus };
    MergeWizard(MainWindow* win, bool imagesOnly = false);
    ~MergeWizard() override;

    // ---- list ----
    void addFiles(const QStringList& paths);         // PDFs and images; folders are expanded
    int rowCount() const;
    QString rowPath(int row) const;
    void setRowRange(int row, const QString& range);
    void setRowPassword(int row, const QString& pw);
    void moveRow(int from, int to);
    void removeRow(int row);
    void sortRows(bool byDate);
    bool ready() const;                              // all rows inspected, none with a problem, at least one page
    int totalPages() const;
    int problemRows() const;
    QString rowStatus(int row) const;
    bool busy() const { return m_busy; }

    // ---- options ----
    merge::Options options() const;
    void setOptions(bool bookmarks, bool keepForms, bool unify);
    void setImageOptions(const merge::ImagePageOptions& o);

    // ---- run ----
    /// Merge in the background. With an empty `savePath` the result opens in a new tab, otherwise it is written there.
    void start(const QString& savePath = {});
    void cancel();
    QTreeWidget* tree() const { return m_tree; }
    QPushButton* openButton() const { return m_open; }
    QPushButton* saveButton() const { return m_save; }
    QProgressBar* progressBar() const { return m_progress; }

signals:
    void merged(bool ok, const QString& path);       // after start(): finished (ok == false: error or cancelled)

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void reject() override;

private:
    struct Row { int id = 0; merge::Source src; merge::SourceInfo info; bool inspected = false; };
    QTreeWidgetItem* itemOf(int row) const;
    Row* rowOf(QTreeWidgetItem*);
    void addPath(const QString& path);
    void inspectRow(int id);
    void updateRow(QTreeWidgetItem* it);
    void refresh();
    void setBusy(bool b);
    void askPassword(QTreeWidgetItem* it);

    MainWindow* m_win;
    bool m_images;
    QTreeWidget* m_tree;
    QCheckBox *m_bookmarks, *m_forms, *m_unify;
    QGroupBox* m_imgBox;
    QComboBox *m_pageSize, *m_orient, *m_fit, *m_margin;
    QLabel* m_summary;
    QProgressBar* m_progress;
    QPushButton *m_open, *m_save, *m_add, *m_addFolder, *m_remove, *m_up, *m_down, *m_sortName, *m_sortDate, *m_pw;
    QHash<int, Row> m_rows;
    int m_nextId = 1;
    bool m_busy = false;
    std::shared_ptr<std::atomic<bool>> m_cancel;
};

} // namespace folio
