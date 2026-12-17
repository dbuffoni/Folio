// Edit mode canvas tools: edit text, add text, cover, image objects, redaction marks, table area (FR-EDT-01..08, FR-SEC-03).
#pragma once
#include "core/edit_content.h"
#include "core/edit_text.h"
#include "ui/documentpage.h"
#include <QColor>
#include <QHash>
#include <QPlainTextEdit>
#include <functional>

namespace folio::edit {

enum class Kind { None, Text, AddText, Cover, Image, Redact, Table };

/// Shared text style for the next edit (Edit inspector).
struct EditStyle {
    int fontMode = 0;          // 0 original, 1 sans, 2 serif, 3 mono
    bool bold = false, italic = false;
    double size = 0;           // 0 = original
    QColor color;              // invalid = original
    bool addAsFreeText = false;
    RunStyle toRunStyle() const;
    FontSpec spec() const;
};

class InlineEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit InlineEditor(QWidget* parent, bool multiLine);
signals:
    void commitRequested();
    void cancelled();
protected:
    void keyPressEvent(QKeyEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
private:
    bool m_multi;
};

class EditController : public QObject {
    Q_OBJECT
public:
    explicit EditController(DocumentPage* p);
    static EditController* of(DocumentPage* p) { return p ? p->data<EditController>("edit") : nullptr; }
    DocumentPage* page() const { return m_page; }
    PdfDoc* doc() const { return m_page->doc(); }
    EditStyle style;
    QString badge;                         // description of the hovered/edited run for the inspector
signals:
    void styleChanged();
    void badgeChanged();
private:
    DocumentPage* m_page;
};

class EditTool : public Overlay {
    Q_OBJECT
public:
    EditTool(EditController* c);
    Kind kind() const { return m_kind; }
    void setKind(Kind k);
    QString toolId() const override { return QStringLiteral("edit"); }

    // image commands
    bool hasImageSelection() const { return m_imgIdx >= 0; }
    int imagePage() const { return m_imgPage; }
    int imageIndex() const { return m_imgIdx; }
    void deleteSelectedImage();
    void replaceSelectedImage();
    void extractSelectedImage();
    void insertImage();
    void ensureRuns(int page);
    bool editing() const { return m_editor != nullptr; }
    void commitEditor();
    void cancelEditor();
    /// Test hooks
    InlineEditor* editor() const { return m_editor; }
    QString hoverBadge() const { return m_controller->badge; }
    /// Table tool: called with (page, rect) after a drag.
    std::function<void(int, const QRectF&)> onTableArea;

    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;

signals:
    void kindChanged(Kind k);
    void imageSelectionChanged();

private:
    struct RunCache { quint64 gen = 0; QVector<TextRun> runs; bool scanned = false; bool valid = false; };
    struct ImgCache { quint64 gen = 0; QVector<ImageObj> imgs; bool valid = false; };
    enum class Drag { None, Rubber, Move, Resize, Rotate };
    const RunCache* runsIfReady(int page);
    const QVector<ImageObj>& images(int page);
    int runAt(int page, const QPointF& pt);
    void startTextEdit(int page, int runIndex);
    void startAddText(int page, const QPointF& pt);
    void updatePlan();
    void setBadge(const QString& s);
    void clearImageSelection();
    int handleAt(const ImageObj& im, const QPointF& pt, double scale) const;
    QTransform dragDelta(const QPointF& cur) const;
    QPolygonF cornerPoly(const ImageObj& im) const;
    QString describe(const TextRun& r) const;

    EditController* m_controller;
    DocView* m_view;
    Kind m_kind = Kind::None;
    QHash<int, RunCache> m_runs;
    QHash<int, ImgCache> m_imgs;
    QHash<int, QVector<QRectF>> m_marks; QHash<int, quint64> m_marksGen;
    int m_hoverPage = -1, m_hoverRun = -1;
    // editing
    InlineEditor* m_editor = nullptr;
    int m_editPage = -1;
    TextRun m_editRun;
    bool m_editIsNew = false;
    QPointF m_addPoint;
    RunPlan m_plan;
    bool m_committing = false;
    QTimer* m_planTimer = nullptr;
    // drag
    Drag m_drag = Drag::None;
    int m_dragPage = -1;
    QPointF m_dragStart, m_dragCur;
    int m_handle = -1;
    // image selection
    int m_imgPage = -1, m_imgIdx = -1;
};

} // namespace folio::edit
