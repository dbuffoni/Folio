// Fill & Sign UI: per-document controller and the tools/overlays it owns. Shared between the fill_/sign_/profile_ features.
#pragma once
#include "core/fill_cover.h"
#include "core/fill_detect.h"
#include "core/fill_form.h"
#include "core/profile_data.h"
#include "core/sign_art.h"
#include "core/sign_db.h"
#include "core/sign_place.h"
#include "ui/documentpage.h"
#include "ui/mainwindow.h"
#include <QFrame>
#include <QHash>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <optional>

class QCheckBox;
class QLabel;

namespace folio::fillsign {

// ---- process-wide data (GUI thread only) ----
sign::Db& db();                                        // settings::dataDir()/folio.db
profile::Store& profiles();
std::optional<profile::Profile> defaultProfile();      // cached; call invalidateProfile() after edits
void invalidateProfile();

class FillController;
FillController* controller(DocumentPage* p);

// ---------------------------------------------------------------------------------------------
/// Interactive AcroForm layer: highlights fields, edits them in native widgets, Tab navigation, tooltips.
class FormOverlay : public Overlay {
    Q_OBJECT
public:
    explicit FormOverlay(DocumentPage* p);
    ~FormOverlay() override;
    bool highlight() const { return m_highlight; }
    void setHighlight(bool on);
    bool authoring() const { return m_authoring; }
    void setAuthoring(bool on);
    /// All fields (cached; refreshed after document changes).
    QVector<fill::FormField> allFields() const;
    const QVector<fill::FormField>& pageFields(int page) const;
    int fieldCount() const;
    bool hasForm() const { return !m_all.isEmpty(); }
    void refreshNow();                                   // synchronous full rebuild (tests, after structure change)
    std::optional<fill::FormField> fieldAt(int page, const QPointF& pt) const;
    bool hasEditor() const { return m_line || m_multi; }
    /// Start editing/activating a field (Tab navigation, click).
    void activate(const fill::FormField& f, bool click = true);
    void focusStop(int direction);                       // Tab = +1, Shift+Tab = -1
    void closeEditor(bool commit);
    qint64 focusId() const { return m_focusId; }
    void setBannerVisible(bool v);
    void commitValue(const fill::FormField& f, const QString& value);

    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
    bool eventFilter(QObject*, QEvent*) override;
signals:
    void fieldsChanged();
private:
    void scheduleRefresh(const QList<int>& pages);
    void rebuildStep();
    void positionEditor();
    void updateBanner();
    void openChoice(const fill::FormField& f);
    QStringList suggestionsFor(const fill::FormField& f) const;
    bool interactive() const;
    DocumentPage* m_page;
    DocView* m_view;
    QVector<QVector<fill::FormField>> m_pages;
    QVector<fill::FormField> m_all;
    QList<int> m_dirtyPages;
    bool m_dirtyAll = true;
    bool m_stepScheduled = false;
    bool m_highlight = true;
    bool m_authoring = false;
    qint64 m_focusId = 0;
    int m_hoverId = 0;
    QPointer<QLineEdit> m_line;
    QPointer<QPlainTextEdit> m_multi;
    fill::FormField m_editing;
    QString m_editOriginal;
    bool m_closing = false;
    QFrame* m_banner = nullptr;
    QLabel* m_bannerText = nullptr;
    QCheckBox* m_bannerHi = nullptr;
    bool m_bannerDismissed = false;
};

// ---------------------------------------------------------------------------------------------
/// Cover & type for flat forms: click to type, check/cross marks, detected areas as clickable ghosts.
class CoverTool : public Overlay {
    Q_OBJECT
public:
    enum class Mode { Text, Check, Cross };
    explicit CoverTool(DocumentPage* p);
    ~CoverTool() override;
    QString toolId() const override { return "fill-cover"; }
    void setMode(Mode m) { m_mode = m; }
    Mode mode() const { return m_mode; }
    void setShowAreas(bool on);
    bool showAreas() const { return m_showAreas; }
    const QVector<fill::Area>& areas(int page);          // cached per page+generation (computed lazily, never on paint)
    void typeAt(int page, const QPointF& pt);            // open the editor at a point (also used by tests)
    bool hasEditor() const { return m_edit; }
    void commit();
    void cancel();
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
    bool eventFilter(QObject*, QEvent*) override;
private:
    void ensureAreas(int page);
    DocumentPage* m_page;
    DocView* m_view;
    Mode m_mode = Mode::Text;
    bool m_showAreas = false;
    struct Cache { quint64 gen = 0; QVector<fill::Area> areas; QVector<TextLine> lines; };
    QHash<int, Cache> m_cache;
    QPointer<QLineEdit> m_edit;
    int m_editPage = -1;
    fill::BoxChoice m_box;
    int m_hoverPage = -1;
    QPointF m_hover;
    fill::BoxChoice m_hoverBox;
};

// ---------------------------------------------------------------------------------------------
/// Field authoring (Edit toolbar): draw / select / move / resize / delete, detected proposals, properties panel.
class AuthorTool : public Overlay {
    Q_OBJECT
public:
    explicit AuthorTool(DocumentPage* p);
    ~AuthorTool() override;
    QString toolId() const override { return "fill-author"; }
    enum class Op { Select, Draw };
    void setOp(Op o) { m_op = o; }
    void setFieldTool(fill::Tool t) { m_tool = t; m_op = Op::Draw; }
    fill::Tool fieldTool() const { return m_tool; }
    Op op() const { return m_op; }
    qint64 selectedId() const { return m_sel; }
    void select(qint64 id);
    void deleteSelected();
    QVector<fill::Area> proposals() const { return m_props; }
    /// Detect fields on the current page; fills the proposals (clickable ghosts) and the panel list.
    void detect();
    void createProposals(const QList<int>& indexes);
    void clearProposals();
    qint64 createAt(int page, const QRectF& rect, fill::Tool t);
    QWidget* panel() const { return m_panel; }
    void refreshPanel();
    bool applyName(const QString& name, QString* err);
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
signals:
    void selectionChanged();
private:
    int handleAt(const QRectF& vpRect, const QPointF& vp) const;
    void buildPanel();
    DocumentPage* m_page;
    DocView* m_view;
    Op m_op = Op::Select;
    fill::Tool m_tool = fill::Tool::Text;
    qint64 m_sel = 0;
    int m_selPage = -1;
    bool m_drag = false, m_resize = false;
    int m_handle = -1;
    QPointF m_start, m_cur;
    QRectF m_startRect, m_liveRect;
    int m_dragPage = -1;
    QVector<fill::Area> m_props;
    QWidget* m_panel = nullptr;
    struct Ui;
    Ui* m_ui = nullptr;
};

// ---------------------------------------------------------------------------------------------
/// Placement of signatures, initials and stamps: ghost -> click -> handles (move/resize/rotate) -> Enter.
class PlaceTool : public Overlay {
    Q_OBJECT
public:
    explicit PlaceTool(DocumentPage* p);
    ~PlaceTool() override;
    QString toolId() const override { return "sign-place"; }
    /// Start placing `art`. name = "Signature"/"Initials"/"Stamp"/"Date"; kind decides the default size.
    void begin(const sign::Art& art, const QString& name, const QString& contents, sign::Kind kind);
    bool active() const { return m_active; }
    bool placed() const { return m_placed; }
    sign::Place current() const { return m_place; }
    void setRect(const QRectF& r) { m_place.rect = r; m_page->view()->viewport()->update(); }
    void setRotation(double d) { m_place.rotation = d; m_page->view()->viewport()->update(); }
    void dropAt(int page, const QPointF& pt);            // as a click at that point
    void confirm();
    void cancel();
    enum class Scope { ThisPage, EveryPage, PageList, AllPages };
    void setScope(Scope s, const QString& pages = {});
    QList<sign::Place> targets() const;
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
    bool eventFilter(QObject*, QEvent*) override;
signals:
    void finished(bool placed);
private:
    int handleAt(const PageHit& h) const;
    void buildBar();
    void showBar(bool on);
    DocumentPage* m_page;
    DocView* m_view;
    sign::Art m_art;
    QImage m_img;
    QString m_name, m_contents;
    sign::Kind m_kind = sign::Kind::Signature;
    double m_height = 40;
    bool m_active = false, m_placed = false;
    sign::Place m_place;
    QPointF m_ghost; int m_ghostPage = -1;
    int m_drag = 0;                                       // 0 none, 1 move, 2 resize(handle), 3 rotate
    int m_handle = 0;
    QPointF m_anchor; QRectF m_rect0; double m_rot0 = 0; double m_angle0 = 0;
    Scope m_scope = Scope::ThisPage;
    QString m_pageList;
    QFrame* m_bar = nullptr;
    struct Ui;
    Ui* m_ui = nullptr;
};

// ---------------------------------------------------------------------------------------------
class FillController : public QObject {
    Q_OBJECT
public:
    FillController(DocumentPage* p, MainWindow* w);
    DocumentPage* page;
    MainWindow* win;
    FormOverlay* form;
    CoverTool* cover;
    AuthorTool* author;
    PlaceTool* place;
    void useTool(Overlay* t);                             // activates exclusive tool (closes the others), nullptr = none
    void stopTools();
    void refreshBanner();
};

/// User setting: default size of signatures/stamps as a percentage of the page's text size (FR-STM-05), 100 default.
double settings_percent();

// ---- dialogs / panels implemented in sign_*.cpp and profile_*.cpp ----
/// Create a signature or initials (Draw / Type / Image). Saves into the library and returns its id (empty if cancelled).
QString createSignatureDialog(QWidget* parent, const QString& kind);
sign::Art artFor(const sign::SignatureRec& r);
void manageSignaturesDialog(QWidget* parent);
bool showVisualSignatureNote(QWidget* parent);           // FR-STM-12, once
void editProfilesDialog(QWidget* parent);
QWidget* createAutofillPanel(FillController* c);
void createTextStampDialog(QWidget* parent);
void manageStampsDialog(QWidget* parent);
void beginSignature(FillController* c, const QString& sigId);
void beginStamp(FillController* c, const sign::Art& art, const QString& name, const QString& contents);

} // namespace folio::fillsign
