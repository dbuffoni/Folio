// Export pages as images (FR-OPT-02) and the Snapshot tool (FR-OPT-04).
#pragma once
#include "core/organise_export.h"
#include "features/organise_dialogs.h"
#include "ui/docview.h"

namespace folio {
class DocumentPage;
class ProgressTask;

class ExportController : public DialogCtl {
    Q_OBJECT
    Q_PROPERTY(QString range READ range WRITE setRange NOTIFY changed)
    Q_PROPERTY(int format READ format WRITE setFormat NOTIFY changed)          // exportimg::Format
    Q_PROPERTY(int dpi READ dpi WRITE setDpi NOTIFY changed)
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY changed)
    Q_PROPERTY(QString nameTemplate READ nameTemplate WRITE setNameTemplate NOTIFY changed)
    Q_PROPERTY(bool asZip READ asZip WRITE setAsZip NOTIFY changed)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY changed)
    Q_PROPERTY(QString zipPath READ zipPath WRITE setZipPath NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(bool canStart READ canStart NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    ExportController(MainWindow* win, DocumentPage* page);
    QString range() const { return m_range; }
    void setRange(const QString& r) { m_range = r; emit changed(); }
    int format() const { return m_format; }
    void setFormat(int f) { m_format = f; emit changed(); }
    int dpi() const { return m_dpi; }
    void setDpi(int d) { m_dpi = std::clamp(d, 72, 600); emit changed(); }
    int quality() const { return m_quality; }
    void setQuality(int q) { m_quality = std::clamp(q, 1, 100); emit changed(); }
    QString nameTemplate() const { return m_template; }
    void setNameTemplate(const QString& t) { m_template = t; emit changed(); }
    bool asZip() const { return m_zip; }
    void setAsZip(bool z) { m_zip = z; emit changed(); }
    QString folder() const { return m_folder; }
    void setFolder(const QString& f) { m_folder = f; emit changed(); }
    QString zipPath() const { return m_zipPath; }
    void setZipPath(const QString& z) { m_zipPath = z; emit changed(); }
    QString info() const;
    bool canStart() const { return !m_busy && info().isEmpty(); }
    bool busy() const { return m_busy; }
    /// Export in a worker thread from a private copy of the document. `task` (optional) shows progress and can cancel.
    Q_INVOKABLE void start(folio::ProgressTask* task = nullptr);
signals:
    void changed();
    void finished(const folio::exportimg::Result& r);
private:
    exportimg::Options options(QString* err) const;
    DocumentPage* m_page;
    QString m_range, m_template = QStringLiteral("{name}_{n}"), m_folder, m_zipPath;
    int m_format = int(exportimg::Format::Png), m_dpi = 150, m_quality = 90;
    bool m_zip = false, m_busy = false;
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

void showExportImages(MainWindow& w, DocumentPage* source = nullptr);

} // namespace folio
Q_DECLARE_METATYPE(folio::exportimg::Result)
