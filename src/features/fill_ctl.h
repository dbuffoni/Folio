// Fill & Sign UI: per-document controller and the tools/overlays it owns. Shared between the fill_/sign_/profile_ features.
// Everything visible is QML (qml/fillsign/); these classes keep the logic and publish state through Q_PROPERTYs.
#pragma once
#include "core/fill_cover.h"
#include "core/fill_detect.h"
#include "core/fill_form.h"
#include "core/profile_data.h"
#include "core/sign_art.h"
#include "core/sign_db.h"
#include "core/sign_place.h"
#include "features/fill_pipeline.h"
#include "ui/documentpage.h"
#include "ui/mainwindow.h"
#include <QAbstractListModel>
#include <QColor>
#include <QHash>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <optional>

namespace folio::fillsign {

// ---- process-wide data (GUI thread only) ----
sign::Db& db();                                        // settings::dataDir()/folio.db
profile::Store& profiles();
std::optional<profile::Profile> defaultProfile();      // cached; call invalidateProfile() after edits
void invalidateProfile();
QColor accentColor();                                  // Folio accent (light/dark) for page-space overlays
QString imageDataUrl(const QImage& im);                // "data:image/png;base64,..." for QML Image.source

class FillController;
FillController* controller(DocumentPage* p);
void showAiSettings(MainWindow& w);
/// The controller object of the dialog that is currently open ("signature", "signatures", "stamps", "profiles"): test seam
/// for dialog hooks, which only see the dialog's name and properties.
void setActiveDialog(const QString& key, QObject* o);
QObject* activeDialog(const QString& key);

// ---------------------------------------------------------------------------------------------
/// The list of form fields shown in the inspector (searchable).
class FieldsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int total READ total NOTIFY totalChanged)
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, TypeRole, PageRole, DetailRole };
    using QAbstractListModel::QAbstractListModel;
    void setFields(const QVector<fill::FormField>& f);
    QString filter() const { return m_filter; }
    void setFilter(const QString& f);
    int total() const { return m_all.size(); }
    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex& i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
signals:
    void filterChanged();
    void totalChanged();
private:
    void rebuild();
    QVector<fill::FormField> m_all, m_rows;
    QString m_filter;
};

// ---------------------------------------------------------------------------------------------
/// Interactive AcroForm layer: highlights fields, edits them in QML editors floated over the canvas, Tab navigation, tooltips.
class FormOverlay : public Overlay {
    Q_OBJECT
    Q_PROPERTY(bool xfa READ xfa NOTIFY fieldsChanged)
    Q_PROPERTY(QString editorKind READ editorKind NOTIFY editorChanged)         // "" | "text" | "multi"
    Q_PROPERTY(QRectF editorRect READ editorRect NOTIFY editorGeometryChanged)  // viewport coordinates
    Q_PROPERTY(QString editorText READ editorText WRITE setEditorText NOTIFY editorChanged)
    Q_PROPERTY(int editorMaxLen READ editorMaxLen NOTIFY editorChanged)
    Q_PROPERTY(bool editorPassword READ editorPassword NOTIFY editorChanged)
    Q_PROPERTY(int editorAlign READ editorAlign NOTIFY editorChanged)           // Qt::Alignment
    Q_PROPERTY(double editorFont READ editorFont NOTIFY editorGeometryChanged)  // pixel size
    Q_PROPERTY(QString editorTip READ editorTip NOTIFY editorChanged)
    Q_PROPERTY(QString editorSuggestion READ editorSuggestion NOTIFY editorChanged)
    Q_PROPERTY(bool choiceOpen READ choiceOpen NOTIFY choiceChanged)
    Q_PROPERTY(QRectF choiceRect READ choiceRect NOTIFY editorGeometryChanged)
    Q_PROPERTY(QVariantList choiceOptions READ choiceOptions NOTIFY choiceChanged)   // [{label, value, selected}]
    Q_PROPERTY(QString hoverTip READ hoverTip NOTIFY hoverChanged)
    Q_PROPERTY(QPointF hoverPos READ hoverPos NOTIFY hoverChanged)
    Q_PROPERTY(QObject* fieldsModel READ fieldsModelObj CONSTANT)
    Q_PROPERTY(int fieldCount READ fieldCount NOTIFY fieldsChanged)
public:
    explicit FormOverlay(DocumentPage* p);
    ~FormOverlay() override;
    bool authoring() const { return m_authoring; }
    void setAuthoring(bool on);
    /// All fields (cached; refreshed after document changes).
    QVector<fill::FormField> allFields() const;
    const QVector<fill::FormField>& pageFields(int page) const;
    int fieldCount() const;
    bool hasForm() const { return !m_all.isEmpty(); }
    Q_INVOKABLE void refreshNow();                       // synchronous full rebuild (tests, after structure change)
    std::optional<fill::FormField> fieldAt(int page, const QPointF& pt) const;
    bool hasEditor() const { return !m_kind.isEmpty(); }
    /// Start editing/activating a field (Tab navigation, click).
    void activate(const fill::FormField& f, bool click = true);
    void focusStop(int direction);                       // Tab = +1, Shift+Tab = -1
    qint64 focusId() const { return m_focusId; }
    void commitValue(const fill::FormField& f, const QString& value);
    FieldsModel* fieldsModel() const { return m_model; }
    QObject* fieldsModelObj() const { return m_model; }

    bool xfa() const { return m_page->doc()->info().hasXfa; }
    QString editorKind() const { return m_kind; }
    QRectF editorRect() const { return m_editRect; }
    QString editorText() const { return m_text; }
    void setEditorText(const QString& t) { m_text = t; }
    int editorMaxLen() const { return m_editing.maxLen; }
    bool editorPassword() const { return m_editing.password; }
    int editorAlign() const;
    double editorFont() const { return m_editFont; }
    QString editorTip() const { return m_editing.tooltip; }
    QString editorSuggestion() const { return m_suggestion; }
    bool choiceOpen() const { return m_choiceOpen; }
    QRectF choiceRect() const { return m_editRect; }
    QVariantList choiceOptions() const;
    QString hoverTip() const { return m_hoverTip; }
    QPointF hoverPos() const { return m_hoverPos; }

    /// QML calls: close the in-place editor (commit = keep the typed text), Tab inside the editor, choice popup.
    Q_INVOKABLE void closeEditor(bool commit);
    Q_INVOKABLE void tabFromEditor(bool backwards);
    Q_INVOKABLE void chooseOption(int index);
    Q_INVOKABLE void closeChoice();
    Q_INVOKABLE void focusField(qint64 id);              // inspector list: go to a field and focus / open it
    Q_INVOKABLE void acceptSuggestion();                 // Tab on the empty editor inserts the profile suggestion

    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
signals:
    void fieldsChanged();
    void authoringChanged();
    void editorChanged();
    void editorOpened();                                 // QML: focus the editor and select its text
    void editorGeometryChanged();
    void choiceChanged();
    void hoverChanged();
private:
    void scheduleRefresh(const QList<int>& pages);
    void rebuildStep();
    void positionEditor();
    void openChoice(const fill::FormField& f);
    QString suggestionFor(const fill::FormField& f) const;
    bool interactive() const;
    bool toolBusy() const;
    bool tinted() const;
    void publishFields();
    DocumentPage* m_page;
    DocView* m_view;
    FieldsModel* m_model;
    QVector<QVector<fill::FormField>> m_pages;
    QVector<fill::FormField> m_all;
    QList<int> m_dirtyPages;
    bool m_dirtyAll = true;
    bool m_stepScheduled = false;
    bool m_authoring = false;
    qint64 m_focusId = 0;
    qint64 m_hoverId = 0;
    QString m_kind, m_text, m_editOriginal, m_suggestion, m_hoverTip;
    QRectF m_editRect;
    QPointF m_hoverPos;
    double m_editFont = 12;
    fill::FormField m_editing;
    bool m_closing = false, m_choiceOpen = false;
    fill::FormField m_choice;
};

// ---------------------------------------------------------------------------------------------
/// Cover & type for flat forms: click to type, check/cross marks, detected areas as clickable ghosts.
class CoverTool : public Overlay {
    Q_OBJECT
    Q_PROPERTY(bool editorOpen READ hasEditor NOTIFY editorChanged)
    Q_PROPERTY(QRectF editorRect READ editorRect NOTIFY editorGeometryChanged)
    Q_PROPERTY(double editorFont READ editorFont NOTIFY editorGeometryChanged)
    Q_PROPERTY(QString placeholder READ placeholder NOTIFY editorChanged)
    Q_PROPERTY(QString suggestion READ suggestion NOTIFY editorChanged)
public:
    enum class Mode { Text, Check, Cross };
    CoverTool(DocumentPage* p, AreaCache* cache);
    ~CoverTool() override;
    QString toolId() const override { return "fill-cover"; }
    void setMode(Mode m) { m_mode = m; }
    Mode mode() const { return m_mode; }
    /// The tool was picked: detected areas of flat pages and scans show at once (computed off the paint path, cached per page).
    void toolActivated();
    const QVector<fill::Area>& areas(int page);          // cached per page+generation (computed lazily, never on paint)
    void typeAt(int page, const QPointF& pt);            // open the editor at a point (also used by tests)
    bool hasEditor() const { return m_open; }
    QRectF editorRect() const { return m_rect; }
    double editorFont() const { return m_font; }
    QString placeholder() const { return m_placeholder; }
    QString suggestion() const { return m_suggestion; }
    QString editorText() const { return m_text; }
    Q_INVOKABLE void setEditorText(const QString& t) { m_text = t; }
    Q_INVOKABLE void commit();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void acceptSuggestion();
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
signals:
    void editorChanged();
    void editorOpened();
    void editorGeometryChanged();
private:
    void positionEditor();
    void scheduleAreas(int page);
    bool pickPlaced(int page, const QPointF& pt);          // click on something this tool placed earlier: select it (text: edit it)
    void placed();                                         // one element is in: release the tool unless Shift was held
    DocumentPage* m_page;
    DocView* m_view;
    Mode m_mode = Mode::Text;
    bool m_open = false, m_sticky = false;
    AreaCache* m_areas;
    QString m_text, m_placeholder, m_suggestion;
    QRectF m_rect;
    double m_font = 11;
    int m_editPage = -1;
    fill::BoxChoice m_box;
    int m_hoverPage = -1;
    QPointF m_hover;
    fill::BoxChoice m_hoverBox;
};

// ---------------------------------------------------------------------------------------------
/// Field authoring (Edit toolbar): draw / select / move / resize / delete, detected proposals, properties for the inspector.
class AuthorTool : public Overlay {
    Q_OBJECT
    Q_PROPERTY(QVariantMap sel READ sel NOTIFY selectionChanged)                // properties of the selected field (empty = none)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList proposalList READ proposalList NOTIFY proposalsChanged)   // [{label, kind, checked}]
    Q_PROPERTY(bool detected READ detected NOTIFY proposalsChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(int fieldTool READ fieldToolInt NOTIFY toolChanged)               // -1 = select, else fill::Tool
    Q_PROPERTY(bool suggestAi READ suggestAi NOTIFY proposalsChanged)            // the local detection found little or only fragments: offer the AI
    Q_PROPERTY(bool aiReady READ aiReady NOTIFY proposalsChanged)                // an AI service is configured
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool allPages READ allPages WRITE setAllPages NOTIFY allPagesChanged)         // Detect fields / Find with AI on every page of the document
    Q_PROPERTY(int pageCount READ pageCount CONSTANT)
    Q_PROPERTY(int fieldSize READ fieldSize WRITE setFieldSize NOTIFY fieldSizeChanged)   // 0 compact, 1 normal, 2 large: type size of the fields made from proposals
public:
    AuthorTool(DocumentPage* p, AreaCache* cache);
    ~AuthorTool() override;
    QString toolId() const override { return "fill-author"; }
    enum class Op { Select, Draw, Snap };   // Snap = Cover and type: one click on a fill-in line makes a text field that fits it (339)
    void setOp(Op o) { m_op = o; emit toolChanged(); }
    void setFieldTool(fill::Tool t) { m_tool = t; m_op = Op::Draw; emit toolChanged(); }
    void setSnapTool() { m_op = Op::Snap; m_snapSticky = false; warmSnap(m_view->currentPage()); emit toolChanged(); }
    int fieldToolInt() const { return m_op == Op::Select ? -1 : m_op == Op::Snap ? -2 : int(m_tool); }
    /// Geometry of the Cover and type ghost on a page (page space); an empty rect = no ghost (nothing hovered, or the spot is taken).
    QRectF snapGhost() const { return m_snapTaken ? QRectF() : m_snapBox.rect; }
    /// What a click at `pt` would do: the field box that fits the spot, or whether the spot is already taken (id of the existing field / 0).
    struct SnapResult { QRectF rect; double fontSize = 11; QString label; bool snapped = false; bool taken = false; qint64 existing = 0; };
    SnapResult snapAt(int page, const QPointF& pt);
    bool snapClick(int page, const QPointF& pt, bool keepTool);
    fill::Tool fieldTool() const { return m_tool; }
    Op op() const { return m_op; }
    qint64 selectedId() const { return m_sel; }
    Q_INVOKABLE void select(qint64 id);
    Q_INVOKABLE void deleteSelected();
    QVector<fill::Area> proposals() const { return m_props; }
    /// The box and type size a proposal gets with the chosen Field size: the page preview and the created field use this one function.
    struct Sized { QRectF rect; double fontSize; };
    Sized sizedProposal(int i) const;
    /// The same for any area (Auto-fill uses it so its fields look like the ones Detect fields creates); `siblings` keep check boxes off neighbours.
    Sized sizedFor(const fill::Area& a, const QVector<fill::Area>& siblings) const;
    Q_PROPERTY(QString sizeDescription READ sizeDescription NOTIFY fieldSizeChanged)
    QString sizeDescription() const;
    /// Detect fields on the current page; fills the proposals (clickable ghosts) and the panel list.
    Q_INVOKABLE void detect();
    /// Ask the configured AI service to locate the blanks on this page from its picture (pre-flight and host approval first); the answer
    /// replaces the proposals. For scans and photos where the local line detection finds little.
    Q_INVOKABLE void findWithAi();
    /// Why the AI was proposed after the last detection (shown in the permission dialog); empty when it was not.
    Q_PROPERTY(QString aiReasonText READ aiReasonText NOTIFY proposalsChanged)
    QString aiReasonText() const { return m_aiReason; }
    bool suggestAi() const { return m_suggestAi; }
    bool aiReady() const;
    bool busy() const { return m_busy; }
    void createProposals(const QList<int>& indexes);
    Q_INVOKABLE void createChecked();
    Q_INVOKABLE void setProposalChecked(int i, bool on);
    /// The user fixes a label before Create: it names the field and becomes its tooltip.
    Q_INVOKABLE void setProposalLabel(int i, const QString& text);
    bool allPages() const { return m_allPages; }
    void setAllPages(bool on) { if (on != m_allPages) { m_allPages = on; emit allPagesChanged(); } }
    int pageCount() const;
    int fieldSize() const;
    void setFieldSize(int s);
    void clearProposals();
    qint64 createAt(int page, const QRectF& rect, fill::Tool t);
    void refreshPanel();
    bool applyName(const QString& name, QString* err);
    /// Inspector edits (name, tip, required, readOnly, multiline, maxLen, kind (0 dropdown / 1 list), caption, choices).
    Q_INVOKABLE QString rename(const QString& name);
    Q_INVOKABLE void patch(const QString& key, const QVariant& value);
    QVariantMap sel() const { return m_selMap; }
    bool hasSelection() const { return m_sel != 0; }
    QVariantList proposalList() const;
    bool detected() const { return m_detected; }
    QString error() const { return m_error; }
    bool isActive() const { return m_view->tool() == this; }
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
signals:
    void selectionChanged();
    void proposalsChanged();
    void errorChanged();
    void activeChanged();
    void toolChanged();
    void busyChanged();
    void fieldSizeChanged();
    void allPagesChanged();
private:
    int handleAt(const QRectF& vpRect, const QPointF& vp) const;
    void setError(const QString& e) { if (e != m_error) { m_error = e; emit errorChanged(); } }
    void warmSnap(int page);
    AreaCache* m_areas;
    int m_snapPage = -1;
    fill::BoxChoice m_snapBox;
    bool m_snapTaken = true, m_snapSticky = false;
    DocumentPage* m_page;
    DocView* m_view;
    Op m_op = Op::Select;
    fill::Tool m_tool = fill::Tool::Text;
    qint64 m_sel = 0;
    int m_selPage = -1;
    QString m_aiReason;
    bool m_drag = false, m_resize = false, m_detected = false, m_suggestAi = false, m_busy = false, m_allPages = false;
    int m_handle = -1;
    QPointF m_start, m_cur;
    QRectF m_startRect, m_liveRect;
    int m_dragPage = -1;
    QVector<fill::Area> m_props;
    QVector<bool> m_propChecked;
    QVariantMap m_selMap;
    QString m_error;
};

// ---------------------------------------------------------------------------------------------
/// Placement of signatures, initials and stamps: ghost -> click -> handles (move/resize/rotate) -> Enter.
class PlaceTool : public Overlay {
    Q_OBJECT
    Q_PROPERTY(bool barVisible READ barVisible NOTIFY barChanged)
    Q_PROPERTY(int scopeIndex READ scopeIndex WRITE setScopeIndex NOTIFY barChanged)    // 0 this page, 1 every page, 2 page list, 3 all pages
    Q_PROPERTY(QString pagesText READ pagesText WRITE setPagesText NOTIFY barChanged)
    Q_PROPERTY(QString itemName READ itemName NOTIFY barChanged)
public:
    explicit PlaceTool(DocumentPage* p);
    ~PlaceTool() override;
    QString toolId() const override { return "sign-place"; }
    /// Start placing `art`. name = "Signature"/"Initials"/"Stamp"/"Date"; kind decides the default size.
    void begin(const sign::Art& art, const QString& name, const QString& contents, sign::Kind kind);
    bool active() const { return m_active; }
    bool placed() const { return m_placed; }
    sign::Place current() const { return m_place; }
    void setRect(const QRectF& r) { m_place.rect = r; m_page->view()->update(); }
    void setRotation(double d) { m_place.rotation = d; m_page->view()->update(); }
    void dropAt(int page, const QPointF& pt);            // as a click at that point
    Q_INVOKABLE void confirm();
    Q_INVOKABLE void cancel();
    enum class Scope { ThisPage, EveryPage, PageList, AllPages };
    void setScope(Scope s, const QString& pages = {});
    QList<sign::Place> targets() const;
    bool barVisible() const { return m_active && m_placed; }
    int scopeIndex() const { return int(m_scope); }
    void setScopeIndex(int i) { setScope(Scope(i), m_pageList); }
    QString pagesText() const { return m_pageList; }
    void setPagesText(const QString& t) { setScope(Scope::PageList, t); }
    QString itemName() const { return m_name; }
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
signals:
    void finished(bool placed);
    void barChanged();
private:
    int handleAt(const PageHit& h) const;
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
};

// ---------------------------------------------------------------------------------------------
/// Auto-fill proposals (profile -> form fields and flat areas), shown in the inspector.
class AutofillCtl : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool canApply READ canApply NOTIFY statusChanged)
    Q_PROPERTY(bool hasProfile READ hasProfile NOTIFY statusChanged)
    Q_PROPERTY(QString source READ source NOTIFY statusChanged)         // "", "local", "ai" or "remembered"
    Q_PROPERTY(bool aiReady READ aiReady NOTIFY statusChanged)          // a model is configured
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString aiNotice READ aiNotice NOTIFY statusChanged)     // why the AI is proposed ("" = the local result is good enough)
    Q_PROPERTY(QStringList profileNames READ profileNames NOTIFY statusChanged)
    Q_PROPERTY(int profileIndex READ profileIndex NOTIFY statusChanged)
    Q_PROPERTY(int useCount READ useCount NOTIFY statusChanged)         // rows ticked for Apply
    Q_PROPERTY(bool allPages READ allPages WRITE setAllPages NOTIFY statusChanged)   // scope: this page (default) or every page, as Detect fields
    Q_PROPERTY(int pageCount READ pageCount CONSTANT)
    Q_PROPERTY(QObject* offer READ offerObj CONSTANT)                   // the shared "Try with AI" offer (banner and panel)
public:
    enum Role { UseRole = Qt::UserRole + 1, FieldRole, ValueRole, ConfidenceRole, LevelRole, CheckRole };
    explicit AutofillCtl(FillController* c);
    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex& i, int role) const override;
    bool setData(const QModelIndex& i, const QVariant& v, int role) override;
    QHash<int, QByteArray> roleNames() const override;
    QString status() const { return m_status; }
    bool canApply() const { return !m_rows.isEmpty(); }
    bool hasProfile() const { return m_hasProfile; }
    QString source() const { return m_source; }
    bool aiReady() const;
    bool busy() const { return m_busy; }
    QString aiNotice() const { return m_aiNotice; }
    QStringList profileNames() const;
    int profileIndex() const;
    int useCount() const;
    Q_INVOKABLE void selectProfile(int i);
    Q_INVOKABLE void selectAll(bool on);
    /// "Auto-fill" (the one primary action, cards 342/343): on a scan without text it reads the text first (OCR), then it detects the
    /// fields of the pages in scope that have none, matches the profile and shows ONE review list. Nothing is written until Apply.
    Q_INVOKABLE void run();
    /// The local detect + match, without OCR (also the "again" after the profile changed). Local only: no request leaves the computer.
    Q_INVOKABLE void scan();
    /// Auto-fill with AI: match the form's fields to profile keys with the configured model (pre-flight first); ignores remembered mappings.
    Q_INVOKABLE void smartScan();
    /// Try with AI: the given failed steps (read text, detect fields, match values) under ONE permission and ONE cost estimate.
    void runAi(const QList<AiStep>& steps);
    bool allPages() const { return m_allPages; }
    void setAllPages(bool on) { if (on != m_allPages) { m_allPages = on; emit statusChanged(); } }
    int pageCount() const;
    QObject* offerObj() const;
    QList<int> scopePages() const;
    /// OCR first on scans without text (quality noted for the AI offer). false = cancelled or failed.
    bool readIfScan(const QList<int>& pages);
    /// The page the last run was about (-1 = none yet): the banner shows "matched" only for it.
    int ranPage() const { return m_ranPage; }
    /// Skip reading: the next run on this page goes on without the OCR (scans).
    void skipOcr(int page) { m_skipOcr.insert(page); }
    bool ocrSkipped(int page) const { return m_skipOcr.contains(page); }
    /// Forget what was remembered for this form and match again.
    Q_INVOKABLE void reanalyse();
    Q_INVOKABLE void apply();
    Q_INVOKABLE void editProfile();
    Q_INVOKABLE void aiSettings();
    QString fingerprintOfDoc();
    Q_INVOKABLE void setUse(int row, bool on) { setData(index(row), on, UseRole); }
    Q_INVOKABLE void setValue(int row, const QString& v) { setData(index(row), v, ValueRole); }
    int applied() const { return m_applied; }
signals:
    void statusChanged();
private:
    struct Row {
        bool form = true, use = true;
        qint64 fieldId = 0;
        int page = 0;
        fill::Area area;
        QString label, type, shown;
        profile::Match m;
        fill::FieldType ftype = fill::FieldType::Text;
        QString key, transform = "none";       // stable key of the field in a remembered mapping, and the transform in use
        bool edited = false;
    };
    bool collect(QList<profile::Candidate>& cands, QList<Row>& rows);
    void noteDetect(const QList<int>& pages);              // the local detection result: good, or poor (offered to the AI, never started)
    profile::Match makeMatch(const profile::Candidate& c, const profile::Profile& p, const QString& key, const QString& transform, double conf) const;
    void present(QList<Row> rows, const QList<profile::Match>& ms, const QString& source, const QString& status);
    FillController* m_c;
    QList<Row> m_rows;
    QString m_status, m_source, m_fp, m_profileId, m_aiNotice;
    bool m_hasProfile = true, m_busy = false, m_allPages = false;
    int m_applied = 0, m_ranPage = -1;
    QSet<int> m_skipOcr;
    QHash<int, QVector<fill::Area>> m_aiAreas;             // areas the model located (Detect fields with AI), valid for one document generation
    quint64 m_aiAreasGen = 0;
};

// ---------------------------------------------------------------------------------------------
class FillController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* form READ formObj CONSTANT)
    Q_PROPERTY(QObject* cover READ coverObj CONSTANT)
    Q_PROPERTY(QObject* author READ authorObj CONSTANT)
    Q_PROPERTY(QObject* place READ placeObj CONSTANT)
    Q_PROPERTY(QObject* autofill READ autofillObj CONSTANT)
    Q_PROPERTY(QObject* ai READ aiObj CONSTANT)
    Q_PROPERTY(QObject* guide READ guideObj CONSTANT)                    // the one banner (its height is kept clear by the placement bar)
    Q_PROPERTY(bool authoring READ authoring NOTIFY authoringChanged)
    Q_PROPERTY(int mode READ modeInt NOTIFY modeChanged)
public:
    FillController(DocumentPage* p, MainWindow* w);
    DocumentPage* page;
    MainWindow* win;
    AreaCache* areas;                                     // the one per-page, per-generation cache of detected areas
    AiOffer* ai;                                          // what the banner and the Auto-fill panel offer after a poor local step
    FormOverlay* form;
    CoverTool* cover;
    AuthorTool* author;
    PlaceTool* place;
    AutofillCtl* autofill;
    QObject* formObj() const { return form; }
    QObject* coverObj() const { return cover; }
    QObject* authorObj() const { return author; }
    QObject* placeObj() const { return place; }
    QObject* autofillObj() const { return autofill; }
    QObject* aiObj() const { return ai; }
    QObject* guideObj() const { return page->data<QObject>("fill-guide"); }
    bool authoring() const { return form->authoring(); }
    int modeInt() const { return int(page->mode()); }
    Q_INVOKABLE void goToField(qint64 id);               // inspector list: select (authoring) or focus (filling)
    void syncMode(Mode m);                                // authoring exists exactly while the mode is Edit form
    void useTool(Overlay* t);                             // activates exclusive tool (closes the others), nullptr = the plain pointer
    void syncToolActions();                               // pressed state of the Add text / Check mark / Cross mark buttons
    Overlay* pointerTool() const;                         // the pointer of the mode: picks placed items in Fill & Sign, else none
    void stopTools();
    /// "Try with AI": the ticked steps of the offer, under ONE permission and ONE cost estimate (read text, detect fields, match values).
    void tryWithAi(const QList<AiStep>& steps);
    /// What the current page is, for the banner (fillable / flat / scan without text / scan with text / detected / matched).
    PipeState pipeState();
signals:
    void authoringChanged();
    void modeChanged();
    void pipeChanged();
};

/// User setting: default size of signatures/stamps as a percentage of the page's text size (FR-STM-05), 100 default.
double settings_percent();

// ---- dialogs / controllers implemented in sign_*.cpp and profile_ui.cpp ----
/// Create a signature or initials (Draw / Type / Image). Saves into the library and returns its id (empty if cancelled).
QString createSignatureDialog(MainWindow& w, const QString& kind);
sign::Art artFor(const sign::SignatureRec& r);
void manageSignaturesDialog(MainWindow& w);
bool showVisualSignatureNote(MainWindow& w);             // FR-STM-12, once
void editProfilesDialog(MainWindow& w);
void createTextStampDialog(MainWindow& w);
void manageStampsDialog(MainWindow& w);
void beginSignature(FillController* c, const QString& sigId);
void beginStamp(FillController* c, const sign::Art& art, const QString& name, const QString& contents);
void stampFromImageFile(MainWindow& w, const QString& file);
bool stampFromSelection(MainWindow& w, FillController* c);
void installSignActions(MainWindow& w, ActionList* signMenu, ActionList* dateMenu, ActionList* stampsMenu);
void installProfileActions(MainWindow& w);

} // namespace folio::fillsign
