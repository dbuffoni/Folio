// Edit mode: toolbar, commands, inspector (FR-EDT-01..11).
#include "features/edit_tool.h"
#include "features/edit_bookmarks.h"
#include "features/edit_ui.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include <QActionGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace folio::edit {

class EditInspector : public QWidget {
    Q_OBJECT
public:
    EditInspector(EditController* c, EditTool* t) : m_c(c), m_t(t) {
        setObjectName("edit-inspector");
        auto* lay = new QVBoxLayout(this);
        m_badge = new QLabel(tr("Hover a line of text to see its font."));
        m_badge->setWordWrap(true);
        m_badge->setAccessibleName(tr("Font information"));
        lay->addWidget(m_badge);
        auto* form = new QFormLayout;
        m_font = new QComboBox; m_font->setAccessibleName(tr("Font"));
        m_font->addItems({tr("Original font"), tr("Sans (Liberation Sans)"), tr("Serif (Liberation Serif)"), tr("Monospace (Liberation Mono)")});
        m_bold = new QCheckBox(tr("Bold")); m_italic = new QCheckBox(tr("Italic"));
        m_size = new QDoubleSpinBox; m_size->setRange(0, 400); m_size->setSpecialValueText(tr("Original")); m_size->setSuffix(tr(" pt")); m_size->setAccessibleName(tr("Font size"));
        m_colour = new QPushButton(tr("Original colour")); m_colour->setAccessibleName(tr("Text colour"));
        m_free = new QCheckBox(tr("Add as text box annotation"));
        m_free->setToolTip(tr("Off: new text becomes part of the page content. On: a FreeText annotation."));
        form->addRow(tr("Font"), m_font);
        form->addRow(QString(), m_bold);
        form->addRow(QString(), m_italic);
        form->addRow(tr("Size"), m_size);
        form->addRow(tr("Colour"), m_colour);
        form->addRow(m_free);
        lay->addLayout(form);
        m_imgBox = new QWidget;
        auto* il = new QVBoxLayout(m_imgBox);
        il->setContentsMargins(0, 0, 0, 0);
        auto btn = [&](const QString& text, const QString& icon, auto fn) {
            auto* b = new QPushButton(icons::get(icon), text); b->setAccessibleName(text);
            connect(b, &QPushButton::clicked, m_t, fn); il->addWidget(b); return b;
        };
        btn(tr("Replace image…"), "image-up", [this] { m_t->replaceSelectedImage(); });
        btn(tr("Extract image…"), "image-down", [this] { m_t->extractSelectedImage(); });
        btn(tr("Delete image"), "trash-2", [this] { m_t->deleteSelectedImage(); });
        lay->addWidget(m_imgBox);
        lay->addStretch();
        auto push = [this] {
            EditStyle& s = m_c->style;
            s.fontMode = m_font->currentIndex(); s.bold = m_bold->isChecked(); s.italic = m_italic->isChecked();
            s.size = m_size->value(); s.addAsFreeText = m_free->isChecked();
        };
        connect(m_font, &QComboBox::currentIndexChanged, this, push);
        connect(m_bold, &QCheckBox::toggled, this, push);
        connect(m_italic, &QCheckBox::toggled, this, push);
        connect(m_size, &QDoubleSpinBox::valueChanged, this, push);
        connect(m_free, &QCheckBox::toggled, this, push);
        connect(m_colour, &QPushButton::clicked, this, [this] {
            QColor c = QColorDialog::getColor(m_c->style.color.isValid() ? m_c->style.color : Qt::black, this, tr("Text colour"));
            if (!c.isValid()) return;
            m_c->style.color = c;
            m_colour->setText(c.name());
        });
        connect(m_c, &EditController::badgeChanged, this, [this] { m_badge->setText(m_c->badge); });
        connect(m_t, &EditTool::imageSelectionChanged, this, [this] { sync(); });
        connect(m_t, &EditTool::kindChanged, this, [this] { sync(); });
        sync();
    }
    void sync() {
        m_imgBox->setVisible(m_t->kind() == Kind::Image && m_t->hasImageSelection());
        const bool text = m_t->kind() == Kind::Text || m_t->kind() == Kind::AddText;
        m_font->setEnabled(text); m_bold->setEnabled(text); m_italic->setEnabled(text); m_size->setEnabled(text); m_colour->setEnabled(text);
        m_free->setVisible(m_t->kind() == Kind::AddText);
    }
private:
    EditController* m_c; EditTool* m_t;
    QLabel* m_badge; QComboBox* m_font; QCheckBox *m_bold, *m_italic, *m_free; QDoubleSpinBox* m_size; QPushButton* m_colour; QWidget* m_imgBox;
};

class EditFeature : public Feature {
public:
    const char* id() const override { return "edit"; }

    void install(MainWindow& w) override {
        m_win = &w;
        QToolBar* tb = w.toolbar(Mode::Edit);
        QMenu* tools = w.menu("tools");
        m_group = new QActionGroup(&w);
        m_group->setExclusive(false);
        auto onbar = [tb](QAction* a) {
            tb->addAction(a);
            if (auto* b = qobject_cast<QToolButton*>(tb->widgetForAction(a))) b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        };
        auto mk = [&](Kind k, const QString& id, const QString& text, const QString& icon, Qt::Key key, const QString& tip) {
            QAction* a = w.addCommand("edit." + id, text, icon, QKeySequence(Qt::ALT | Qt::SHIFT | key), tools);
            a->setCheckable(true);
            a->setToolTip(tip + QStringLiteral(" (") + a->shortcut().toString(QKeySequence::NativeText) + QStringLiteral(")"));
            m_group->addAction(a);
            m_actions[k] = a;
            QObject::connect(a, &QAction::triggered, &w, [this, k, a] { choose(a->isChecked() ? k : Kind::None); });
            onbar(a);
            return a;
        };
        tools->addSeparator();
        mk(Kind::Text, "text", QObject::tr("Edit &text"), "text-cursor-input", Qt::Key_E, QObject::tr("Edit existing text: click a line"));
        mk(Kind::AddText, "addtext", QObject::tr("&Add text"), "type", Qt::Key_T, QObject::tr("Add new text anywhere on the page"));
        mk(Kind::Cover, "cover", QObject::tr("Co&ver area (whiteout)"), "eraser", Qt::Key_C, QObject::tr("Cover an area with the page colour (does not remove content)"));
        mk(Kind::Image, "image", QObject::tr("Select &images"), "image", Qt::Key_I, QObject::tr("Select, move, resize, rotate or delete images"));
        QAction* ins = w.addCommand("edit.insertimage", QObject::tr("Insert i&mage…"), "image-plus", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_I), tools);
        QObject::connect(ins, &QAction::triggered, &w, [this] { if (auto* t = tool()) t->insertImage(); });
        onbar(ins);
        mk(Kind::Redact, "redact", QObject::tr("&Redact (mark areas)"), "square-dashed", Qt::Key_X, QObject::tr("Mark areas to redact; apply from Tools"));
        mk(Kind::Table, "table", QObject::tr("Extract ta&ble from area"), "table-2", Qt::Key_B, QObject::tr("Draw around a table to extract it"));
        tb->addSeparator();
        auto dlg = [&](const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, std::function<void()> fn, bool bar) {
            QAction* a = w.addCommand(id, text, icon, sc, w.menu("tools"));
            QObject::connect(a, &QAction::triggered, &w, [fn] { fn(); });
            if (bar) onbar(a);
            return a;
        };
        dlg("edit.findreplace", QObject::tr("Find and &replace in document…"), "replace", QKeySequence(Qt::CTRL | Qt::Key_H), [&w] { showFindReplace(w); }, true);
        dlg("edit.watermark", QObject::tr("Add &watermark…"), "droplets", QKeySequence(), [&w] { showWatermark(w); }, true);
        dlg("edit.headerfooter", QObject::tr("Header, footer and page &numbers…"), "hash", QKeySequence(), [&w] { showHeaderFooter(w); }, true);
        dlg("edit.bookmarks", QObject::tr("&Bookmarks…"), "bookmark", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_B), [&w] {
            if (auto* p = w.current()) { p->setSidebarVisible(true); p->showSidebarTab("edit-bookmarks"); } }, false);
        dlg("edit.addbookmark", QObject::tr("Add bookmark at current page"), "bookmark-plus", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B), [&w] {
            if (auto* p = w.current()) if (auto* b = qobject_cast<BookmarkPane*>(p->sidebarTab("edit-bookmarks"))) { p->setSidebarVisible(true); p->showSidebarTab("edit-bookmarks"); b->addAtCurrentPage(); } }, false);
        tools->addSeparator();
        // "More" menu on the toolbar: dialogs of the security and optimise areas
        auto* more = new QToolButton;
        more->setIcon(icons::get("ellipsis"));
        more->setText(QObject::tr("More edit tools"));
        more->setAccessibleName(QObject::tr("More edit tools"));
        more->setToolTip(QObject::tr("More: bookmarks, properties, security, reduce file size, OCR"));
        more->setPopupMode(QToolButton::InstantPopup);
        auto* mm = new QMenu(more);
        more->setMenu(mm);
        tb->addSeparator();
        tb->addWidget(more);
        m_more = mm;
        QObject::connect(&w, &MainWindow::currentChanged, &w, [this](DocumentPage*) { sync(); });
        QObject::connect(&w, &MainWindow::modeChanged, &w, [this](Mode m) { if (m != Mode::Edit) deactivate(); sync(); });
    }

    // other features (sec/opt) add their commands to the toolbar "More" menu
    static QMenu* moreMenu() { return s_instance ? s_instance->m_more : nullptr; }

    void documentOpened(DocumentPage& p) override {
        s_instance = this;
        auto* c = new EditController(&p);
        p.setData("edit", c);
        auto* t = new EditTool(c);
        p.view()->addOverlay(t);
        p.setData("edit-tool", t);
        MainWindow* mw = p.window();
        t->onTableArea = [mw](int pg, const QRectF& r) { opt::showTables(*mw, pg, r); };
        auto* insp = new EditInspector(c, t);
        p.addInspector("edit", insp);
        auto* bp = new BookmarkPane(&p);
        p.addSidebarTab("edit-bookmarks", bp, icons::get("bookmark"), QObject::tr("Bookmarks"));
        p.setData("edit-bookmarks", bp);
        DocumentPage* pg = &p;
        QObject::connect(&p, &DocumentPage::modeChanged, t, [this, pg, t](Mode m) {
            if (m == Mode::Edit) pg->showInspector("edit");
            else { t->setKind(Kind::None); if (pg->activeInspector() == "edit") pg->hideInspector(); }
            sync();
        });
        QObject::connect(t, &EditTool::kindChanged, t, [this](Kind) { sync(); });
        if (!m_moreFilled) { m_moreFilled = true; fillMore(); }
        if (p.mode() == Mode::Edit) pg->showInspector("edit");
    }

private:
    static EditFeature* s_instance;
    EditTool* tool() const { auto* p = m_win ? m_win->current() : nullptr; return p ? p->data<EditTool>("edit-tool") : nullptr; }
    void fillMore() {
        // sec_/opt_ features register commands with these ids; list them in the More menu when present
        for (const char* id : {"edit.bookmarks", "sec.metadata", "sec.removemetadata", "sec.hidden", "sec.password", "sec.removepassword", "sec.applyredactions", "opt.compress", "ocr.run"})
            if (QAction* a = m_win->action(id)) m_more->addAction(a);
    }
    void choose(Kind k) {
        if (!m_win->current()) return;
        if (m_win->mode() != Mode::Edit) m_win->setMode(Mode::Edit);
        if (auto* t = tool()) t->setKind(k);
        sync();
    }
    void deactivate() { for (auto* p : m_win->pages()) if (auto* t = p->data<EditTool>("edit-tool")) t->setKind(Kind::None); }
    void sync() {
        auto* t = tool();
        for (auto it = m_actions.begin(); it != m_actions.end(); ++it) { QSignalBlocker b(it.value()); it.value()->setChecked(t && t->kind() == it.key()); }
    }
    MainWindow* m_win = nullptr;
    QActionGroup* m_group = nullptr;
    QMenu* m_more = nullptr;
    bool m_moreFilled = false;
    QMap<Kind, QAction*> m_actions;
};
EditFeature* EditFeature::s_instance = nullptr;
FOLIO_FEATURE(EditFeature)

} // namespace folio::edit
#include "edit_feature.moc"
