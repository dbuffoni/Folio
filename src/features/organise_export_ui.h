// Export pages as images dialog (FR-OPT-02) and the Snapshot tool (FR-OPT-04).
#pragma once
#include "core/organise_export.h"
#include "ui/docview.h"
#include <QDialog>
#include <atomic>
#include <memory>

class QComboBox;
class QLineEdit;
class QRadioButton;
class QSpinBox;
class QPushButton;
class QLabel;

namespace folio {
class MainWindow;
class DocumentPage;
class FilePicker;

class ExportImagesDialog : public QDialog {
    Q_OBJECT
public:
    ExportImagesDialog(MainWindow* win, DocumentPage* page);
    void setRange(const QString& r);
    void setFormat(exportimg::Format f);
    void setDpi(int dpi);
    void setFolder(const QString& f);
    void setZip(bool on, const QString& zipPath = {});
    bool canStart() const;
    void start();
    QComboBox* formatBox() const { return m_format; }
    QSpinBox* dpiBox() const { return m_dpi; }
    QPushButton* startButton() const { return m_start; }
signals:
    void finished(const exportimg::Result& r);
private:
    exportimg::Options options(QString* err) const;
    MainWindow* m_win;
    DocumentPage* m_page;
    QLineEdit *m_range, *m_template;
    QComboBox* m_format;
    QSpinBox *m_dpi, *m_quality;
    QRadioButton *m_asFolder, *m_asZip;
    FilePicker *m_folder, *m_zip;
    QLabel* m_info;
    QPushButton* m_start;
    bool m_busy = false;
};

/// Drag a rectangle on a page: it is copied as an image to the clipboard.
class SnapshotTool : public Overlay {
    Q_OBJECT
public:
    explicit SnapshotTool(DocView* v) : Overlay(v), m_view(v) {}
    QString toolId() const override { return QStringLiteral("snapshot"); }
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override { return Qt::CrossCursor; }
    static constexpr int kDpi = 200;
signals:
    void captured(const QImage& img);
    void cancelled();
private:
    DocView* m_view;
    int m_page = -1;
    QPointF m_a, m_b;
    bool m_drag = false;
};

} // namespace folio
