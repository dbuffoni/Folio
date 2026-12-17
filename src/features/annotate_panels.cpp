#include "features/annotate_panels.h"
#include "ui/icons.h"
#include "ui/textselect.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace folio::annot {

QIcon swatch(const QColor& c, int s) {
    QPixmap pm(s, s);
    pm.fill(c.isValid() ? c : Qt::transparent);
    QPainter p(&pm);
    p.setPen(QColor(0, 0, 0, 90));
    p.drawRect(0, 0, s - 1, s - 1);
    if (!c.isValid()) { p.setPen(QColor(200, 0, 0)); p.drawLine(0, s - 1, s - 1, 0); }
    return QIcon(pm);
}

QString typeLabel(Type t) {
    switch (t) {
    case Type::Highlight: return QObject::tr("Highlight");
    case Type::Underline: return QObject::tr("Underline");
    case Type::StrikeOut: return QObject::tr("Strikethrough");
    case Type::Squiggly: return QObject::tr("Squiggly");
    case Type::Text: return QObject::tr("Note");
    case Type::FreeText: return QObject::tr("Text box");
    case Type::Square: return QObject::tr("Rectangle");
    case Type::Circle: return QObject::tr("Ellipse");
    case Type::Line: return QObject::tr("Line");
    case Type::PolyLine: return QObject::tr("Polyline");
    case Type::Polygon: return QObject::tr("Polygon");
    case Type::Ink: return QObject::tr("Drawing");
    case Type::Link: return QObject::tr("Link");
    case Type::Stamp: return QObject::tr("Stamp");
    default: return QObject::tr("Other");
    }
}

void applyColour(AnnotController* c, AnnotTool* t, const QColor& col) {
    if (!c->selection().isEmpty()) { c->modifySelected([col](Spec& s) { if (s.type != Type::Link) s.color = col; }, QObject::tr("Change colour")); return; }
    auto& st = StyleState::instance();
    switch (t ? t->kind() : Tool::Select) {
    case Tool::Highlight: case Tool::Underline: case Tool::StrikeOut: case Tool::Squiggly: st.markupColor = col; break;
    case Tool::TextBox: st.textColor = col; break;
    case Tool::Pen: st.penColor = col; break;
    case Tool::Marker: st.markerColor = col; break;
    case Tool::Note: st.markupColor = col; break;
    default: st.strokeColor = col; st.markupColor = col; break;
    }
    emit st.changed();
}

// ================================================================ inspector
QToolButton* InspectorPane::colourButton(const QString& tip) {
    auto* b = new QToolButton; b->setAutoRaise(true); b->setToolTip(tip); b->setAccessibleName(tip); b->setIconSize(QSize(18, 18)); return b;
}

InspectorPane::InspectorPane(AnnotController* c, AnnotTool* t, QWidget* parent) : QWidget(parent), m_c(c), m_t(t) {
    setObjectName("annot-inspector");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(8, 8, 8, 8);
    m_title = new QLabel; QFont f = m_title->font(); f.setBold(true); m_title->setFont(f);
    outer->addWidget(m_title);
    auto row = [&](QWidget* inner) { outer->addWidget(inner); return inner; };
    auto labelled = [&](const QString& text, QWidget* w) {
        auto* r = new QWidget; auto* l = new QHBoxLayout(r); l->setContentsMargins(0, 0, 0, 0);
        auto* lb = new QLabel(text); lb->setMinimumWidth(64); l->addWidget(lb); l->addWidget(w, 1); return r;
    };
    // colour swatches
    auto* cw = new QWidget; auto* cl = new QHBoxLayout(cw); cl->setContentsMargins(0, 0, 0, 0); cl->setSpacing(2);
    for (const QColor& col : markupPalette()) {
        QToolButton* b = colourButton(tr("Colour %1").arg(col.name())); b->setIcon(swatch(col)); b->setObjectName("annot-swatch");
        connect(b, &QToolButton::clicked, this, [this, col] { applyColour(m_c, m_t, col); refresh(); });
        cl->addWidget(b); m_swatches << b;
    }
    m_custom = colourButton(tr("Custom colour…")); m_custom->setIcon(icons::get("palette"));
    connect(m_custom, &QToolButton::clicked, this, [this] {
        QColor start = m_cur.isEmpty() ? StyleState::instance().strokeColor : m_cur.first().color;
        QColor col = QColorDialog::getColor(start, this, tr("Choose colour"));
        if (col.isValid()) { applyColour(m_c, m_t, col); refresh(); }
    });
    cl->addWidget(m_custom); cl->addStretch();
    m_colourRow = row(labelled(tr("Colour"), cw));
    // fill
    auto* fw = new QWidget; auto* fl = new QHBoxLayout(fw); fl->setContentsMargins(0, 0, 0, 0);
    m_fillOn = new QCheckBox(tr("Fill")); m_fillBtn = colourButton(tr("Fill colour…"));
    fl->addWidget(m_fillOn); fl->addWidget(m_fillBtn); fl->addStretch();
    m_fillRow = row(fw);
    auto setFill = [this](const QColor& col) {
        queue("fill", [col](Spec& s) { s.fill = col; }, [col](StyleState& st) { st.fill = col; st.textFill = col; });
        flush();
    };
    connect(m_fillOn, &QCheckBox::toggled, this, [this, setFill](bool on) {
        if (m_refreshing) return;
        QColor col = on ? (!m_cur.isEmpty() && m_cur.first().fill.isValid() ? m_cur.first().fill : QColor(255, 255, 160)) : QColor();
        setFill(col);
    });
    connect(m_fillBtn, &QToolButton::clicked, this, [this, setFill] {
        QColor start = !m_cur.isEmpty() && m_cur.first().fill.isValid() ? m_cur.first().fill : QColor(255, 255, 160);
        QColor col = QColorDialog::getColor(start, this, tr("Choose fill colour"));
        if (col.isValid()) setFill(col);
    });
    // width
    m_width = new QDoubleSpinBox; m_width->setRange(0.25, 60); m_width->setSingleStep(0.5); m_width->setSuffix(tr(" pt"));
    connect(m_width, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_refreshing) return;
        queue("width", [v](Spec& s) { s.width = v; }, [v](StyleState& st) { st.strokeWidth = v; st.penWidth = v; });
    });
    m_widthRow = row(labelled(tr("Width"), m_width));
    // opacity
    auto* ow = new QWidget; auto* ol = new QHBoxLayout(ow); ol->setContentsMargins(0, 0, 0, 0);
    m_opacity = new QSlider(Qt::Horizontal); m_opacity->setRange(5, 100); m_opacityLbl = new QLabel; m_opacityLbl->setMinimumWidth(36);
    ol->addWidget(m_opacity, 1); ol->addWidget(m_opacityLbl);
    connect(m_opacity, &QSlider::valueChanged, this, [this](int v) {
        m_opacityLbl->setText(QString::number(v) + "%");
        if (m_refreshing) return;
        queue("opacity", [v](Spec& s) { s.opacity = v / 100.0; }, [v](StyleState& st) { st.opacity = v / 100.0; st.markupOpacity = v / 100.0; });
    });
    m_opacityRow = row(labelled(tr("Opacity"), ow));
    // dash
    m_dash = new QComboBox; m_dash->addItems({tr("Solid"), tr("Dashed"), tr("Dotted")});
    connect(m_dash, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        if (m_refreshing) return;
        queue("dash", [i](Spec& s) { s.dash = Dash(i); }, [i](StyleState& st) { st.dash = Dash(i); });
        flush();
    });
    m_dashRow = row(labelled(tr("Style"), m_dash));
    // font group
    m_fontBox = new QWidget; auto* fb = new QVBoxLayout(m_fontBox); fb->setContentsMargins(0, 0, 0, 0);
    m_family = new QComboBox; m_family->addItems(freeTextFamilies());
    connect(m_family, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_refreshing) return;
        QString fam = m_family->currentText();
        queue("family", [fam](Spec& s) { if (s.type == Type::FreeText) s.font = fam; }, [fam](StyleState& st) { st.font = fam; });
        flush();
    });
    fb->addWidget(labelled(tr("Font"), m_family));
    m_size = new QDoubleSpinBox; m_size->setRange(4, 200); m_size->setSuffix(tr(" pt")); m_size->setDecimals(1);
    connect(m_size, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_refreshing) return;
        queue("size", [v](Spec& s) { if (s.type == Type::FreeText) s.fontSize = v; }, [v](StyleState& st) { st.fontSize = v; });
    });
    fb->addWidget(labelled(tr("Size"), m_size));
    auto* sw = new QWidget; auto* sl = new QHBoxLayout(sw); sl->setContentsMargins(0, 0, 0, 0);
    m_bold = colourButton(tr("Bold")); m_bold->setIcon(icons::get("bold")); m_bold->setCheckable(true);
    m_italic = colourButton(tr("Italic")); m_italic->setIcon(icons::get("italic")); m_italic->setCheckable(true);
    sl->addWidget(m_bold); sl->addWidget(m_italic);
    const char* al[] = {"align-left", "align-center", "align-right"};
    const QString alTip[] = {tr("Align left"), tr("Align centre"), tr("Align right")};
    for (int i = 0; i < 3; ++i) {
        m_alignBtn[i] = colourButton(alTip[i]); m_alignBtn[i]->setIcon(icons::get(al[i])); m_alignBtn[i]->setCheckable(true);
        sl->addWidget(m_alignBtn[i]);
        connect(m_alignBtn[i], &QToolButton::clicked, this, [this, i] {
            if (m_refreshing) return;
            queue("align", [i](Spec& s) { if (s.type == Type::FreeText) s.align = i; }, [i](StyleState& st) { st.align = i; });
            flush();
        });
    }
    sl->addStretch();
    connect(m_bold, &QToolButton::toggled, this, [this](bool on) { if (m_refreshing) return; queue("bold", [on](Spec& s) { if (s.type == Type::FreeText) s.bold = on; }, [on](StyleState& st) { st.bold = on; }); flush(); });
    connect(m_italic, &QToolButton::toggled, this, [this](bool on) { if (m_refreshing) return; queue("italic", [on](Spec& s) { if (s.type == Type::FreeText) s.italic = on; }, [on](StyleState& st) { st.italic = on; }); flush(); });
    fb->addWidget(sw);
    m_border = new QCheckBox(tr("Border"));
    connect(m_border, &QCheckBox::toggled, this, [this](bool on) { if (m_refreshing) return; queue("border", [on](Spec& s) { if (s.type == Type::FreeText) s.border = on; }, [on](StyleState& st) { st.border = on; }); flush(); });
    fb->addWidget(m_border);
    row(m_fontBox);
    // text
    m_textBox = new QWidget; auto* tb = new QVBoxLayout(m_textBox); tb->setContentsMargins(0, 0, 0, 0);
    tb->addWidget(new QLabel(tr("Text")));
    m_text = new QPlainTextEdit; m_text->setObjectName("annot-inspector-text"); m_text->setMaximumHeight(110);
    tb->addWidget(m_text);
    connect(m_text, &QPlainTextEdit::textChanged, this, [this] {
        if (m_refreshing) return;
        QString v = m_text->toPlainText();
        queue("text", [v](Spec& s) { if (s.type != Type::Link) s.contents = v; }, [](StyleState&) {});
        m_timer.start(700);
    });
    row(m_textBox);
    // link
    m_linkBox = new QWidget; auto* lk = new QVBoxLayout(m_linkBox); lk->setContentsMargins(0, 0, 0, 0);
    m_linkKind = new QComboBox; m_linkKind->addItems({tr("Web address"), tr("Page in this document")});
    m_uri = new QLineEdit; m_uri->setPlaceholderText(QStringLiteral("https://"));
    m_destPage = new QSpinBox; m_destPage->setRange(1, std::max(1, c->doc()->pageCount()));
    lk->addWidget(labelled(tr("Target"), m_linkKind)); lk->addWidget(m_uri); lk->addWidget(m_destPage);
    auto linkApply = [this] {
        if (m_refreshing) return;
        bool page = m_linkKind->currentIndex() == 1; QString u = m_uri->text().trimmed(); int dp = m_destPage->value() - 1;
        queue("link", [=](Spec& s) { if (s.type == Type::Link) { if (page) { s.destPage = dp; s.uri.clear(); } else { s.destPage = -1; s.uri = u; } } }, [](StyleState&) {});
        flush();
    };
    connect(m_uri, &QLineEdit::editingFinished, this, linkApply);
    connect(m_destPage, qOverload<int>(&QSpinBox::valueChanged), this, [this, linkApply](int) { m_linkKind->setCurrentIndex(1); linkApply(); });
    connect(m_linkKind, qOverload<int>(&QComboBox::activated), this, [linkApply](int) { linkApply(); });
    row(m_linkBox);
    m_info = new QLabel; m_info->setForegroundRole(QPalette::PlaceholderText); m_info->setWordWrap(true);
    outer->addWidget(m_info);
    outer->addStretch();

    m_timer.setSingleShot(true);
    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &InspectorPane::flush);
    connect(c, &AnnotController::selectionChanged, this, &InspectorPane::refresh);
    connect(c, &AnnotController::annotationsChanged, this, [this] { refresh(); });
    connect(&StyleState::instance(), &StyleState::changed, this, &InspectorPane::refresh);
    connect(t, &AnnotTool::kindChanged, this, &InspectorPane::refresh);
    refresh();
}

void InspectorPane::queue(const QString& key, std::function<void(Spec&)> fn, std::function<void(StyleState&)> defaults) {
    m_pending[key] = fn; m_pendingDef[key] = defaults;
    m_timer.start(300);
}

void InspectorPane::flush() {
    m_timer.stop();
    if (m_pending.isEmpty()) return;
    auto pend = m_pending; auto pendDef = m_pendingDef;
    m_pending.clear(); m_pendingDef.clear();
    if (!m_c->selection().isEmpty()) {
        m_c->modifySelected([pend](Spec& s) { for (auto& f : pend) f(s); }, tr("Change annotation properties"));
    } else {
        auto& st = StyleState::instance();
        for (auto& f : pendDef) f(st);
        emit st.changed();
    }
}

void InspectorPane::refresh() {
    if (m_refreshing) return;
    m_refreshing = true;
    m_cur = m_c->selectedSpecs();
    auto& st = StyleState::instance();
    const bool sel = !m_cur.isEmpty();
    Spec s;                                                  // what the controls show
    bool hasColour = true, hasFill = false, hasWidth = false, hasDash = false, hasOpacity = true, hasFont = false, hasText = false, hasLink = false;
    if (sel) {
        s = m_cur.first();
        const Type t = s.type;
        hasColour = t != Type::Link && t != Type::Stamp && t != Type::Other;
        hasFill = t == Type::Square || t == Type::Circle || t == Type::Polygon || t == Type::FreeText;
        hasWidth = isShape(t) || t == Type::Ink || (t == Type::FreeText && s.border);
        hasDash = t == Type::Square || t == Type::Circle || t == Type::Line || t == Type::PolyLine;
        hasOpacity = t != Type::Link;
        hasFont = t == Type::FreeText;
        hasText = t != Type::Link;
        hasLink = t == Type::Link;
        m_title->setText(m_cur.size() == 1 ? typeLabel(t) : tr("%1 annotations").arg(m_cur.size()));
        m_info->setText(m_cur.size() == 1 ? tr("Author: %1\nModified: %2").arg(s.author.isEmpty() ? tr("unknown") : s.author, s.modified.isValid() ? QLocale().toString(s.modified, QLocale::ShortFormat) : tr("unknown")) : QString());
    } else {
        Tool k = m_t->kind();
        m_title->setText(k == Tool::Select ? tr("Annotation defaults") : tr("New annotation"));
        m_info->setText(tr("Select an annotation to edit its properties. Changes here apply to new annotations."));
        s.color = st.strokeColor; s.opacity = st.opacity; s.width = st.strokeWidth; s.dash = st.dash; s.fill = st.fill;
        s.font = st.font; s.fontSize = st.fontSize; s.bold = st.bold; s.italic = st.italic; s.align = st.align; s.border = st.border;
        if (isMarkupTool(k) || k == Tool::Note) { s.color = st.markupColor; s.opacity = st.markupOpacity; hasWidth = hasDash = hasFill = false; }
        else if (k == Tool::TextBox) { s.color = st.textColor; s.fill = st.textFill; hasFill = true; hasFont = true; }
        else if (k == Tool::Pen) { s.color = st.penColor; s.width = st.penWidth; hasWidth = true; hasOpacity = false; }
        else if (k == Tool::Marker) { s.color = st.markerColor; s.width = st.markerWidth; s.opacity = st.markerOpacity; hasWidth = true; }
        else if (k == Tool::Rect || k == Tool::Ellipse) { hasFill = hasWidth = hasDash = true; }
        else if (k == Tool::Line || k == Tool::Arrow || k == Tool::PolyLine) { hasWidth = hasDash = true; }
        else if (k == Tool::Select) { hasFill = hasWidth = hasDash = true; }
        else if (k == Tool::Link) { hasColour = hasOpacity = false; }
    }
    m_colourRow->setVisible(hasColour);
    m_fillRow->setVisible(hasFill); m_widthRow->setVisible(hasWidth); m_dashRow->setVisible(hasDash);
    m_opacityRow->setVisible(hasOpacity); m_fontBox->setVisible(hasFont); m_textBox->setVisible(hasText && sel); m_linkBox->setVisible(hasLink);
    m_info->setVisible(true);
    { QSignalBlocker b1(m_fillOn); m_fillOn->setChecked(s.fill.isValid()); }
    m_fillBtn->setIcon(swatch(s.fill.isValid() ? s.fill : QColor(255, 255, 160))); m_fillBtn->setEnabled(s.fill.isValid());
    { QSignalBlocker b(m_width); m_width->setValue(s.width); }
    { QSignalBlocker b(m_opacity); m_opacity->setValue(int(std::round(s.opacity * 100))); m_opacityLbl->setText(QString::number(int(std::round(s.opacity * 100))) + "%"); }
    { QSignalBlocker b(m_dash); m_dash->setCurrentIndex(int(s.dash)); }
    { QSignalBlocker b(m_family); int i = m_family->findText(s.font); m_family->setCurrentIndex(i < 0 ? 0 : i); }
    { QSignalBlocker b(m_size); m_size->setValue(s.fontSize); }
    { QSignalBlocker b(m_bold); m_bold->setChecked(s.bold); }
    { QSignalBlocker b(m_italic); m_italic->setChecked(s.italic); }
    for (int i = 0; i < 3; ++i) { QSignalBlocker b(m_alignBtn[i]); m_alignBtn[i]->setChecked(s.align == i); }
    { QSignalBlocker b(m_border); m_border->setChecked(s.border); }
    if (!m_text->hasFocus()) { QSignalBlocker b(m_text); if (m_text->toPlainText() != s.contents) m_text->setPlainText(s.contents); }
    if (hasLink) {
        QSignalBlocker b1(m_uri), b2(m_destPage), b3(m_linkKind);
        m_linkKind->setCurrentIndex(s.destPage >= 0 ? 1 : 0); m_uri->setText(s.uri); m_destPage->setValue(std::max(1, s.destPage + 1));
    }
    for (int i = 0; i < m_swatches.size(); ++i) m_swatches[i]->setDown(markupPalette()[i] == s.color);
    m_custom->setIcon(swatch(s.color));
    m_refreshing = false;
}

// ================================================================ annotations list (sidebar)
AnnotListPane::AnnotListPane(AnnotController* c, QWidget* parent) : QWidget(parent), m_c(c) {
    setObjectName("annot-list");
    auto* l = new QVBoxLayout(this); l->setContentsMargins(4, 4, 4, 4);
    auto* fr = new QHBoxLayout;
    m_type = new QComboBox; m_type->setObjectName("annot-filter-type"); m_type->setToolTip(tr("Filter by type"));
    m_type->addItem(tr("All types"), QString());
    for (Type t : {Type::Highlight, Type::Underline, Type::StrikeOut, Type::Squiggly, Type::Text, Type::FreeText, Type::Square, Type::Circle, Type::Line, Type::PolyLine, Type::Ink, Type::Link})
        m_type->addItem(typeLabel(t), QString::fromLatin1(typeKey(t)));
    m_author = new QComboBox; m_author->setObjectName("annot-filter-author"); m_author->setToolTip(tr("Filter by author"));
    m_author->addItem(tr("All authors"), QString());
    m_page = new QSpinBox; m_page->setObjectName("annot-filter-page"); m_page->setToolTip(tr("Filter by page"));
    m_page->setRange(0, std::max(1, c->doc()->pageCount())); m_page->setSpecialValueText(tr("Any"));
    fr->addWidget(m_type, 1); fr->addWidget(m_author, 1); fr->addWidget(m_page);
    l->addLayout(fr);
    m_tree = new QTreeWidget; m_tree->setObjectName("annot-tree");
    m_tree->setColumnCount(4);
    m_tree->setHeaderLabels({tr("Page"), tr("Type"), tr("Text"), tr("Author")});
    m_tree->setRootIsDecorated(false); m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setUniformRowHeights(true);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_tree->setAccessibleName(tr("Annotations"));
    l->addWidget(m_tree, 1);
    auto* br = new QHBoxLayout;
    m_status = new QLabel; br->addWidget(m_status, 1);
    auto* del = new QPushButton(tr("Delete selected")); del->setIcon(icons::get("trash-2")); del->setToolTip(tr("Delete the selected annotations (Delete)"));
    br->addWidget(del);
    l->addLayout(br);
    connect(del, &QPushButton::clicked, this, [this] {
        QVector<Ref> r;
        for (auto* it : m_tree->selectedItems()) r << Ref{it->data(0, Qt::UserRole).toInt(), it->data(0, Qt::UserRole + 1).toInt()};
        m_c->deleteRefs(r);
    });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &AnnotListPane::onTreeSelection);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* it) {
        int page = it->data(0, Qt::UserRole).toInt(), num = it->data(0, Qt::UserRole + 1).toInt();
        Spec s;
        m_c->view()->goToPage(page);
        if (m_c->find({page, num}, &s)) m_c->view()->ensureVisible(page, s.rect);
    });
    connect(m_type, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { applyFilter(); });
    connect(m_author, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { applyFilter(); });
    connect(m_page, qOverload<int>(&QSpinBox::valueChanged), this, [this] { applyFilter(); });
    connect(m_c, &AnnotController::annotationsChanged, this, [this] { scheduleScan(); });
    connect(m_c, &AnnotController::selectionChanged, this, [this] {
        if (m_syncing) return;
        m_syncing = true;
        QSignalBlocker b(m_tree);
        m_tree->clearSelection();
        const auto sel = m_c->selection();
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            if (sel.contains(Ref{it->data(0, Qt::UserRole).toInt(), it->data(0, Qt::UserRole + 1).toInt()})) it->setSelected(true);
        }
        m_syncing = false;
    });
    m_debounce.setSingleShot(true); m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, [this] { m_next = 0; m_acc.clear(); m_scanning = true; m_scanTimer.start(0); });
    m_scanTimer.setSingleShot(true);
    connect(&m_scanTimer, &QTimer::timeout, this, &AnnotListPane::scanStep);
    scheduleScan();
}

void AnnotListPane::scheduleScan() { m_scanning = true; m_debounce.start(); }
void AnnotListPane::rescanNow() { m_debounce.stop(); m_next = 0; m_acc.clear(); m_scanning = true; while (m_scanning) scanStep(); }

void AnnotListPane::scanStep() {
    const int n = m_c->doc()->pageCount();
    int budget = 6;                                   // pages per tick keeps the GUI responsive on big documents
    while (m_next < n && budget--) { m_acc += m_c->specs(m_next); ++m_next; }
    if (m_next < n) { m_scanTimer.start(0); return; }
    m_all = m_acc; m_acc.clear(); m_scanning = false;
    m_page->setMaximum(std::max(1, n));
    rebuild();
}

void AnnotListPane::rebuild() {
    QSignalBlocker b(m_tree);
    m_tree->clear();
    QString keepAuthor = m_author->currentData().toString();
    QStringList authors;
    for (const Spec& s : m_all) if (!s.author.isEmpty() && !authors.contains(s.author)) authors << s.author;
    authors.sort();
    { QSignalBlocker ba(m_author); m_author->clear(); m_author->addItem(tr("All authors"), QString()); for (const QString& a : authors) m_author->addItem(a, a); int i = m_author->findData(keepAuthor); m_author->setCurrentIndex(i < 0 ? 0 : i); }
    for (const Spec& s : m_all) {
        auto* it = new QTreeWidgetItem(m_tree);
        it->setText(0, QString::number(s.page + 1));
        it->setText(1, typeLabel(s.type));
        QString txt = s.type == Type::Link ? (s.destPage >= 0 ? tr("Page %1").arg(s.destPage + 1) : s.uri) : s.contents;
        it->setText(2, txt.simplified());
        it->setText(3, s.author);
        it->setData(0, Qt::UserRole, s.page); it->setData(0, Qt::UserRole + 1, s.objNum); it->setData(1, Qt::UserRole, QString::fromLatin1(typeKey(s.type)));
        it->setData(3, Qt::UserRole, s.author);
        it->setIcon(1, icons::get(s.type == Type::Text ? "message-square" : isMarkup(s.type) ? "highlighter" : s.type == Type::FreeText ? "type" : s.type == Type::Link ? "link" : "square"));
    }
    for (int c = 0; c < 4; ++c) if (c != 2) m_tree->resizeColumnToContents(c);
    applyFilter();
}

void AnnotListPane::setFilters(const QString& typeKey, const QString& author, int page) {
    int i = m_type->findData(typeKey); m_type->setCurrentIndex(i < 0 ? 0 : i);
    i = m_author->findData(author); m_author->setCurrentIndex(i < 0 ? 0 : i);
    m_page->setValue(page);
}

void AnnotListPane::applyFilter() {
    const QString t = m_type->currentData().toString(), a = m_author->currentData().toString();
    const int pg = m_page->value();
    int shown = 0;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        auto* it = m_tree->topLevelItem(i);
        bool ok = (t.isEmpty() || it->data(1, Qt::UserRole).toString() == t) && (a.isEmpty() || it->data(3, Qt::UserRole).toString() == a) && (pg == 0 || it->data(0, Qt::UserRole).toInt() + 1 == pg);
        it->setHidden(!ok);
        if (ok) ++shown;
    }
    m_status->setText(tr("%1 of %2").arg(shown).arg(m_all.size()));
}

int AnnotListPane::rowCount() const {
    int n = 0;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) if (!m_tree->topLevelItem(i)->isHidden()) ++n;
    return n;
}

void AnnotListPane::onTreeSelection() {
    if (m_syncing) return;
    m_syncing = true;
    QVector<Ref> r;
    for (auto* it : m_tree->selectedItems()) r << Ref{it->data(0, Qt::UserRole).toInt(), it->data(0, Qt::UserRole + 1).toInt()};
    if (r.size() == 1) {
        Spec s;
        m_c->view()->goToPage(r[0].page);
        if (m_c->find(r[0], &s)) m_c->view()->ensureVisible(r[0].page, s.rect);
    }
    m_c->setSelection(r);
    m_syncing = false;
}

void AnnotListPane::deleteListed() {
    QVector<Ref> r;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) { auto* it = m_tree->topLevelItem(i); if (!it->isHidden()) r << Ref{it->data(0, Qt::UserRole).toInt(), it->data(0, Qt::UserRole + 1).toInt()}; }
    m_c->deleteRefs(r);
}

// ================================================================ mini toolbar
MiniBar::MiniBar(AnnotController* c, AnnotTool* t) : QFrame(c->view()->viewport()), m_c(c), m_t(t) {
    setObjectName("annot-minibar");
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    auto* l = new QHBoxLayout(this); l->setContentsMargins(3, 3, 3, 3); l->setSpacing(2);
    auto add = [&](const QString& icon, const QString& tip, Type ty, const char* name) {
        auto* b = new QToolButton; b->setAutoRaise(true); b->setIcon(icons::get(icon)); b->setToolTip(tip); b->setAccessibleName(tip); b->setObjectName(name);
        b->setAccessibleName(tip);
        connect(b, &QToolButton::clicked, this, [this, ty] {
            auto& st = StyleState::instance();
            m_c->applyMarkup(ty, ty == Type::Highlight ? st.markupColor : ty == Type::Squiggly ? QColor(22, 128, 60) : QColor(211, 47, 47), ty == Type::Highlight ? st.markupOpacity : 1.0);
            hide();
        });
        l->addWidget(b);
    };
    add("highlighter", tr("Highlight"), Type::Highlight, "mini-highlight");
    add("underline", tr("Underline"), Type::Underline, "mini-underline");
    add("strikethrough", tr("Strikethrough"), Type::StrikeOut, "mini-strike");
    add("waves", tr("Squiggly underline"), Type::Squiggly, "mini-squiggly");
    auto* cm = new QToolButton; cm->setAutoRaise(true); cm->setIcon(icons::get("message-square")); cm->setToolTip(tr("Highlight and comment")); cm->setAccessibleName(tr("Highlight and comment")); cm->setObjectName("mini-comment");
    connect(cm, &QToolButton::clicked, this, [this] {
        auto& st = StyleState::instance();
        QVector<Spec> made;
        m_c->applyMarkup(Type::Highlight, st.markupColor, st.markupOpacity, {}, &made);
        hide();
        if (!made.isEmpty()) emit m_c->noteEditRequested(refOf(made.last()));
    });
    l->addWidget(cm);
    hide();
    c->view()->viewport()->installEventFilter(this);
    if (auto* ts = c->page()->data<TextSelection>("text-selection")) {
        connect(ts, &TextSelection::changed, this, [this, ts] { if (!ts->hasSelection()) hide(); });
    }
    connect(c->view(), &DocView::viewChanged, this, [this] { if (isVisible()) place(); });
    connect(c->doc(), &PdfDoc::changed, this, [this] { hide(); });
}

bool MiniBar::eventFilter(QObject* o, QEvent* e) {
    if (o == m_c->view()->viewport() && e->type() == QEvent::MouseButtonRelease) {
        QTimer::singleShot(0, this, [this] {
            auto* ts = m_c->page()->data<TextSelection>("text-selection");
            if (ts && ts->hasSelection() && !(m_t->active() && isMarkupTool(m_t->kind())) && m_c->selection().isEmpty()) place(); else hide();
        });
    }
    return false;
}

void MiniBar::place() {
    auto* ts = m_c->page()->data<TextSelection>("text-selection");
    if (!ts || !ts->hasSelection()) { hide(); return; }
    const auto pages = ts->pages();
    if (pages.isEmpty() || pages.first().rects.isEmpty()) { hide(); return; }
    QRectF r = m_c->view()->toViewport(pages.first().page, pages.first().rects.first());
    adjustSize();
    QWidget* vp = m_c->view()->viewport();
    int x = std::clamp(int(r.left()), 4, std::max(4, vp->width() - width() - 4));
    int y = int(r.top()) - height() - 6;
    if (y < 4) { r = m_c->view()->toViewport(pages.last().page, pages.last().rects.last()); y = int(r.bottom()) + 6; }
    y = std::clamp(y, 4, std::max(4, vp->height() - height() - 4));
    move(x, y);
    show(); raise();
}
} // namespace folio::annot
