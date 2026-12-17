// Split wizard (FR-MRG-04..06).
#pragma once
#include "core/split_ops.h"
#include <QDialog>
#include <QPointer>
#include <atomic>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTreeWidget;
class QStackedWidget;

namespace folio {
class MainWindow;
class DocumentPage;
class PdfDoc;
class FilePicker;

class SplitWizard : public QDialog {
    Q_OBJECT
public:
    SplitWizard(MainWindow* win, DocumentPage* source = nullptr);
    ~SplitWizard() override;

    bool setSourceFile(const QString& path);          // opens it (password prompt when needed); false on failure
    int sourcePages() const { return m_pages; }
    void setMode(split::Mode m);
    void setRanges(const QStringList& ranges);
    void setEveryN(int n);
    void setTemplate(const QString& t);
    void setFolder(const QString& f);
    void setConflict(split::Conflict c);

    int previewCount() const;
    QString previewName(int i) const;
    bool previewConflict(int i) const;
    QString error() const { return m_error; }
    bool canStart() const;
    bool busy() const { return m_busy; }
    void start();
    void cancel();
    QPushButton* startButton() const { return m_start; }
    QProgressBar* progressBar() const { return m_progress; }
    QTreeWidget* preview() const { return m_preview; }
    QTreeWidget* rangeTable() const { return m_ranges; }

signals:
    void finished(const QStringList& written, const QStringList& skipped, bool cancelled, const QString& error);

protected:
    void reject() override;

private:
    void replan();
    void addRangeRow(const QString& text = {});
    QStringList rangeRows() const;
    MainWindow* m_win;
    DocumentPage* m_page;
    FilePicker* m_file;
    QRadioButton *m_modeRanges, *m_modeEvery, *m_modeSingle;
    QTreeWidget* m_ranges;
    QSpinBox* m_every;
    QLineEdit *m_template;
    FilePicker* m_folder;
    QComboBox* m_conflict;
    QTreeWidget* m_preview;
    QLabel *m_info, *m_err;
    QProgressBar* m_progress;
    QPushButton *m_start, *m_addRange, *m_delRange;
    std::unique_ptr<PdfDoc> m_doc;
    QString m_srcPath, m_password;
    int m_pages = 0;
    QList<split::PlannedFile> m_plan;
    QString m_error;
    bool m_busy = false;
    bool m_useDocBytes = false;
    std::shared_ptr<std::atomic<bool>> m_cancel;
};

} // namespace folio
