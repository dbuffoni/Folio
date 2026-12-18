// Edit mode canvas tools: edit text, add text, cover, image objects, redaction marks, table area (FR-EDT-01..08, FR-SEC-03).
// The inline text editor is a QML canvas item (qml/edit/EditInlineEditor.qml) driven by EditController's `editor*` properties.
#pragma once
#include "core/edit_content.h"
#include "core/edit_text.h"
#include "ui/documentpage.h"
#include <QColor>
#include <QHash>
#include <QRectF>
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

class EditTool;

/// Per-document state shared by the tool, the inspector and the inline editor (QML `controller`).
class EditController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int kind READ kindInt NOTIFY kindChanged)
    Q_PROPERTY(int fontMode READ fontMode WRITE setFontMode NOTIFY styleChanged)
    Q_PROPERTY(bool bold READ bold WRITE setBold NOTIFY styleChanged)
    Q_PROPERTY(bool italic READ italic WRITE setItalic NOTIFY styleChanged)
    Q_PROPERTY(double size READ size WRITE setSize NOTIFY styleChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(bool colorSet READ colorSet NOTIFY styleChanged)
    Q_PROPERTY(bool addAsFreeText READ addAsFreeText WRITE setAddAsFreeText NOTIFY styleChanged)
    Q_PROPERTY(QString badge READ badge NOTIFY badgeChanged)
    Q_PROPERTY(bool hasImageSelection READ hasImageSelection NOTIFY imageSelectionChanged)
    Q_PROPERTY(bool editing READ editing NOTIFY editorChanged)
    Q_PROPERTY(QRectF editorRect READ editorRect NOTIFY editorGeometryChanged)
    Q_PROPERTY(QString editorText READ editorText NOTIFY editorChanged)
    Q_PROPERTY(bool editorMulti READ editorMulti NOTIFY editorChanged)
    Q_PROPERTY(QString editorFamily READ editorFamily NOTIFY editorChanged)
    Q_PROPERTY(bool editorBold READ editorBold NOTIFY editorChanged)
    Q_PROPERTY(bool editorItalic READ editorItalic NOTIFY editorChanged)
    Q_PROPERTY(double editorPixelSize READ editorPixelSize NOTIFY editorGeometryChanged)
    Q_PROPERTY(QColor editorColor READ editorColor NOTIFY editorChanged)
    Q_PROPERTY(bool editorOverflow READ editorOverflow NOTIFY badgeChanged)
public:
    explicit EditController(DocumentPage* p);
    static EditController* of(DocumentPage* p) { return p ? p->data<EditController>("edit") : nullptr; }
    DocumentPage* page() const { return m_page; }
    PdfDoc* doc() const { return m_page->doc(); }
    EditTool* tool() const { return m_tool; }
    void setTool(EditTool* t) { m_tool = t; }

    EditStyle style;
    int kindInt() const;
    int fontMode() const { return style.fontMode; }
    bool bold() const { return style.bold; }
    bool italic() const { return style.italic; }
    double size() const { return style.size; }
    QColor color() const { return style.color.isValid() ? style.color : QColor(Qt::black); }
    bool colorSet() const { return style.color.isValid(); }
    bool addAsFreeText() const { return style.addAsFreeText; }
    void setFontMode(int v) { if (style.fontMode != v) { style.fontMode = v; emit styleChanged(); } }
    void setBold(bool v) { if (style.bold != v) { style.bold = v; emit styleChanged(); } }
    void setItalic(bool v) { if (style.italic != v) { style.italic = v; emit styleChanged(); } }
    void setSize(double v) { if (style.size != v) { style.size = v; emit styleChanged(); } }
    void setColor(const QColor& c) { if (style.color != c) { style.color = c; emit styleChanged(); } }
    void setAddAsFreeText(bool v) { if (style.addAsFreeText != v) { style.addAsFreeText = v; emit styleChanged(); } }
    Q_INVOKABLE void resetColor() { setColor(QColor()); }

    QString badge() const { return m_badge; }
    void setBadge(const QString& s, bool overflow = false) { if (m_badge != s || m_overflow != overflow) { m_badge = s; m_overflow = overflow; emit badgeChanged(); } }
    bool editorOverflow() const { return m_overflow; }
    bool hasImageSelection() const;
    bool editing() const;
    QRectF editorRect() const { return m_editorRect; }
    QString editorText() const { return m_editorText; }
    bool editorMulti() const { return m_editorMulti; }
    QString editorFamily() const { return m_editorFamily; }
    bool editorBold() const { return m_editorBold; }
    bool editorItalic() const { return m_editorItalic; }
    double editorPixelSize() const { return m_editorPx; }
    QColor editorColor() const { return m_editorColor; }

    // used by the inline editor (QML)
    Q_INVOKABLE void commitEditor(const QString& text);
    Q_INVOKABLE void cancelEditor();
    Q_INVOKABLE void textEdited(const QString& text);
    // used by the inspector (QML)
    Q_INVOKABLE void replaceImage();
    Q_INVOKABLE void extractImage();
    Q_INVOKABLE void deleteImage();

    // editor state, written by the tool
    void setEditor(bool on, const QString& text = {}, bool multi = false, const QString& family = {}, bool bold = false, bool italic = false, QColor col = {});
    void setEditorGeometry(const QRectF& r, double px) { m_editorRect = r; m_editorPx = px; emit editorGeometryChanged(); }
signals:
    void styleChanged();
    void badgeChanged();
    void kindChanged();
    void imageSelectionChanged();
    void editorChanged();
    void editorGeometryChanged();
    void commitRequested();      // the tool asks the QML editor to hand over its text (click elsewhere)
private:
    DocumentPage* m_page;
    EditTool* m_tool = nullptr;
    QString m_badge, m_editorText, m_editorFamily;
    bool m_overflow = false, m_editorMulti = false, m_editorBold = false, m_editorItalic = false, m_editing = false;
    QRectF m_editorRect;
    double m_editorPx = 12;
    QColor m_editorColor;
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
    bool editing() const { return m_editing; }
    void commitEditor(const QString& text);
    void cancelEditor();
    void textEdited(const QString&);
    QString hoverBadge() const { return m_controller->badge(); }
    /// Table tool: called with (page, rect) after a drag.
    std::function<void(int, const QRectF&)> onTableArea;

    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    bool contextMenu(DocView&, const PageHit&, const QPointF& viewportPos) override;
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
    int imageAt(int page, const QPointF& pt);
    void startTextEdit(int page, int runIndex);
    void startAddText(int page, const QPointF& pt);
    void updatePlan();
    void updateEditorGeometry();
    void setBadge(const QString& s, bool overflow = false) { m_controller->setBadge(s, overflow); }
    void clearImageSelection();
    void focusView();
    MainWindow* mainWindow() const;
    int handleAt(const ImageObj& im, const QPointF& pt, double scale) const;
    QTransform dragDelta(const QPointF& cur) const;
    QString describe(const TextRun& r) const;

    EditController* m_controller;
    DocView* m_view;
    Kind m_kind = Kind::None;
    QHash<int, RunCache> m_runs;
    QHash<int, ImgCache> m_imgs;
    QHash<int, QVector<QRectF>> m_marks; QHash<int, quint64> m_marksGen;
    int m_hoverPage = -1, m_hoverRun = -1;
    // editing
    bool m_editing = false;
    int m_editPage = -1;
    TextRun m_editRun;
    bool m_editIsNew = false;
    QPointF m_addPoint;
    QString m_editText;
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
