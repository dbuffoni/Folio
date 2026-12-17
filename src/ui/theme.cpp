#include "ui/theme.h"
#include <QColor>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <QStandardPaths>

namespace folio::theme {
bool isDark(const QPalette& p) { return p.color(QPalette::Window).lightness() < 128; }
bool platformPrefersDark(const QPalette& p) { return isDark(p); }
QColor accent(const QPalette& p) { return isDark(p) ? QColor(0x6b, 0x9b, 0xff) : QColor(0x25, 0x63, 0xeb); }

QPalette palette(bool dark) {
    QPalette p;
    auto set = [&](QPalette::ColorRole r, const char* c) { p.setColor(r, QColor(QLatin1String(c))); };
    if (!dark) {
        set(QPalette::Window, "#f4f5f7");        set(QPalette::WindowText, "#1c2028");
        set(QPalette::Base, "#ffffff");          set(QPalette::AlternateBase, "#f4f5f7");
        set(QPalette::Text, "#1c2028");          set(QPalette::Button, "#ffffff");
        set(QPalette::ButtonText, "#1c2028");    set(QPalette::ToolTipBase, "#1c2028");
        set(QPalette::ToolTipText, "#f4f5f7");   set(QPalette::PlaceholderText, "#7b8494");
        set(QPalette::Highlight, "#2563eb");     set(QPalette::HighlightedText, "#ffffff");
        set(QPalette::Link, "#2563eb");          set(QPalette::BrightText, "#d92d20");
        set(QPalette::Light, "#ffffff");         set(QPalette::Midlight, "#e8eaee");
        set(QPalette::Mid, "#d3d7de");           set(QPalette::Dark, "#e1e4ea");   // Dark = canvas behind the pages
        set(QPalette::Shadow, "#8a93a3");
        for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, QColor("#a3abb9"));
    } else {
        set(QPalette::Window, "#1e2025");        set(QPalette::WindowText, "#e6e8ec");
        set(QPalette::Base, "#17181c");          set(QPalette::AlternateBase, "#1e2025");
        set(QPalette::Text, "#e6e8ec");          set(QPalette::Button, "#2a2d34");
        set(QPalette::ButtonText, "#e6e8ec");    set(QPalette::ToolTipBase, "#e6e8ec");
        set(QPalette::ToolTipText, "#1e2025");   set(QPalette::PlaceholderText, "#8b93a3");
        set(QPalette::Highlight, "#3d6fe6");     set(QPalette::HighlightedText, "#ffffff");
        set(QPalette::Link, "#6b9bff");          set(QPalette::BrightText, "#ff6b5e");
        set(QPalette::Light, "#3a3e47");         set(QPalette::Midlight, "#2c2f36");
        set(QPalette::Mid, "#3a3e47");           set(QPalette::Dark, "#131417");
        set(QPalette::Shadow, "#000000");
        for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, QColor("#626978"));
    }
    return p;
}

// Arrows for combo boxes, spin boxes and menu buttons are PNGs drawn from the Lucide chevrons in the text colour
// (style sheets cannot recolour an SVG). Written once per colour to the user's cache folder.
static QString arrowFile(const QString& name, const QColor& c) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/folio-ui-%1").arg(qEnvironmentVariable("USER", "u"));
    QDir().mkpath(dir);
    const QString path = QStringLiteral("%1/%2-%3.png").arg(dir, name, c.name().mid(1));
    if (!QFile::exists(path)) {
        QFile f(QStringLiteral(":/icons/%1.svg").arg(name));
        if (f.open(QIODevice::ReadOnly)) {
            QString svg = QString::fromUtf8(f.readAll());
            svg.replace(QStringLiteral("currentColor"), c.name());
            svg.replace(QStringLiteral("stroke-width=\"2\""), QStringLiteral("stroke-width=\"2.4\""));
            QPixmap pm(36, 36); pm.fill(Qt::transparent);
            QPainter p(&pm); QSvgRenderer(svg.toUtf8()).render(&p, QRectF(0, 0, 36, 36)); p.end();
            pm.save(path, "PNG");
        }
    }
    return path;
}

static QString rgba(const QColor& c, int a) { return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(a); }

QString styleSheet(const QPalette& pal) {
    const bool dark = isDark(pal);
    const QColor acc = accent(pal);
    const QString window = pal.color(QPalette::Window).name(), base = pal.color(QPalette::Base).name(), text = pal.color(QPalette::WindowText).name();
    const QString line = pal.color(QPalette::Mid).name(), soft = pal.color(QPalette::Midlight).name(), muted = pal.color(QPalette::PlaceholderText).name();
    const QString hover = rgba(pal.color(QPalette::WindowText), dark ? 22 : 14);
    const QString press = rgba(pal.color(QPalette::WindowText), dark ? 34 : 24);
    const QString accSoft = rgba(acc, dark ? 52 : 34);
    const QString a = acc.name();
    const QString onAcc = dark ? QStringLiteral("#0b1220") : QStringLiteral("#ffffff");   // text on a filled accent button
    QString s;
    auto add = [&s](const QString& t) { s += t; s += QLatin1Char('\n'); };

    // --- toolbars: flat, quiet, with room to breathe
    add(QStringLiteral("QToolBar{background:%1;border:0;spacing:2px;padding:2px 10px;}").arg(window));
    add(QStringLiteral("QToolBar#modebar{border-bottom:1px solid %1;padding:4px 10px;}").arg(line));
    add(QStringLiteral("QToolBar#doc-tabbar{padding:4px 10px 0 10px;spacing:2px;}"));
    add(QStringLiteral("QToolBar::separator{background:%1;width:1px;margin:7px 8px;}").arg(line));
    add(QStringLiteral("QToolBar QToolButton, QStatusBar QToolButton{background:transparent;border:1px solid transparent;border-radius:6px;padding:5px 9px;color:%1;}").arg(text));
    add(QStringLiteral("QToolBar QToolButton:hover, QStatusBar QToolButton:hover{background:%1;}").arg(hover));
    add(QStringLiteral("QToolBar QToolButton:pressed, QStatusBar QToolButton:pressed{background:%1;}").arg(press));
    add(QStringLiteral("QToolBar QToolButton:checked{background:%1;color:%2;}").arg(accSoft, a));
    add(QStringLiteral("QToolBar QToolButton:disabled, QStatusBar QToolButton:disabled{color:%1;}").arg(pal.color(QPalette::Disabled, QPalette::WindowText).name()));
    const QColor arrowCol = pal.color(QPalette::WindowText);
    const QString down = arrowFile(QStringLiteral("chevron-down"), arrowCol), up = arrowFile(QStringLiteral("chevron-up"), arrowCol);
    add(QStringLiteral("QToolButton::menu-indicator{image:url(%1);subcontrol-origin:padding;subcontrol-position:right center;right:4px;width:10px;height:10px;}").arg(down));
    add(QStringLiteral("QToolButton[popupMode=\"2\"]{padding-right:20px;}QToolButton[popupMode=\"1\"]{padding-right:20px;}"));
    add(QStringLiteral("QToolButton::menu-button{border:0;background:transparent;width:16px;subcontrol-origin:padding;subcontrol-position:right center;border-top-right-radius:6px;border-bottom-right-radius:6px;}QToolButton::menu-button:hover{background:%1;}QToolButton::menu-arrow{image:url(%2);width:10px;height:10px;}").arg(hover, down));
    add(QStringLiteral("QComboBox::drop-down{border:0;width:22px;subcontrol-origin:padding;subcontrol-position:center right;}QComboBox::down-arrow{image:url(%1);width:11px;height:11px;}").arg(down));
    add(QStringLiteral("QSpinBox, QDoubleSpinBox{padding-right:22px;}QSpinBox::up-button, QDoubleSpinBox::up-button{subcontrol-origin:border;subcontrol-position:top right;width:20px;border:0;}QSpinBox::down-button, QDoubleSpinBox::down-button{subcontrol-origin:border;subcontrol-position:bottom right;width:20px;border:0;}"));
    add(QStringLiteral("QSpinBox::up-arrow, QDoubleSpinBox::up-arrow{image:url(%1);width:9px;height:9px;}QSpinBox::down-arrow, QDoubleSpinBox::down-arrow{image:url(%2);width:9px;height:9px;}").arg(up, down));
    add(QStringLiteral("QStatusBar QSpinBox{padding-right:4px;}QStatusBar QFrame[frameShape=\"5\"]{color:%1;}").arg(line));
    // mode switcher: larger segments; the Save action is the one filled button
    add(QStringLiteral("QToolBar#modebar QToolButton{padding:5px 12px;border-radius:8px;font-weight:500;}"));
    add(QStringLiteral("QToolBar#modebar QToolButton:checked{background:%1;color:%2;}").arg(accSoft, a));
    add(QStringLiteral("QToolBar#modebar QToolButton#primary-action{background:%1;color:%2;padding:6px 16px;}").arg(a, onAcc));
    add(QStringLiteral("QToolBar#modebar QToolButton#primary-action:hover{background:%1;}").arg(QColor(a).lighter(dark ? 112 : 100).darker(dark ? 100 : 112).name()));
    add(QStringLiteral("QToolBar#modebar QToolButton#primary-action:disabled{background:%1;color:%2;}").arg(soft, muted));

    // --- document tabs
    add(QStringLiteral("QTabBar#doc-tabs{background:%1;qproperty-drawBase:0;}").arg(window));
    add(QStringLiteral("QTabBar#doc-tabs::tab{background:transparent;color:%1;padding:5px 10px;margin:0 2px 0 0;border:1px solid transparent;border-bottom:0;border-top-left-radius:8px;border-top-right-radius:8px;min-width:60px;max-width:220px;}").arg(muted));
    add(QStringLiteral("QTabBar#doc-tabs::tab:hover{background:%1;color:%2;}").arg(hover, text));
    add(QStringLiteral("QTabBar#doc-tabs::tab:selected{background:%1;color:%2;border-color:%3;}").arg(window, text, line));
    add(QStringLiteral("QTabBar#doc-tabs::close-button{subcontrol-position:right;border-radius:4px;margin:0 0 0 4px;}"));
    add(QStringLiteral("QTabBar#doc-tabs::close-button:hover{background:%1;}").arg(press));

    // --- sidebar rail
    add(QStringLiteral("#sidebar-rail{background:%1;border-right:1px solid %2;}").arg(window, line));
    add(QStringLiteral("QToolButton#sidebar-tab{border:0;border-radius:8px;padding:0;background:transparent;}QToolButton#sidebar-tab:hover{background:%1;}QToolButton#sidebar-tab:checked{background:%2;}").arg(hover, accSoft));
    // --- lists, trees, inputs
    add(QStringLiteral("QListView, QTreeView, QTableView{background:%1;border:0;outline:0;}").arg(base));
    add(QStringLiteral("QListView::item, QTreeView::item{padding:4px 6px;border-radius:6px;margin:1px 4px;}"));
    add(QStringLiteral("QListView::item:hover, QTreeView::item:hover{background:%1;}").arg(hover));
    add(QStringLiteral("QListView::item:selected, QTreeView::item:selected{background:%1;color:%2;}").arg(accSoft, text));
    add(QStringLiteral("QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit{border:1px solid %1;border-radius:6px;padding:4px 8px;background:%2;selection-background-color:%3;selection-color:%4;}")
            .arg(line, base, a, pal.color(QPalette::HighlightedText).name()));
    add(QStringLiteral("QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus{border:1px solid %1;}").arg(a));
    add(QStringLiteral("QComboBox{padding-right:20px;}"));
    add(QStringLiteral("QPushButton{border:1px solid %1;border-radius:6px;padding:6px 14px;background:%2;}").arg(line, pal.color(QPalette::Button).name()));
    add(QStringLiteral("QPushButton:hover{background:%1;}").arg(soft));
    add(QStringLiteral("QPushButton:default, QPushButton#primary{background:%1;color:%2;border-color:%1;}").arg(a, onAcc));
    add(QStringLiteral("QPushButton:disabled{color:%1;}").arg(muted));
    add(QStringLiteral("QGroupBox{border:0;margin-top:14px;font-weight:600;padding-top:4px;}QGroupBox::title{subcontrol-origin:margin;left:0;color:%1;}").arg(muted));
    add(QStringLiteral("QScrollBar:vertical{background:transparent;width:12px;margin:0;}QScrollBar:horizontal{background:transparent;height:12px;margin:0;}"));
    add(QStringLiteral("QScrollBar::handle{background:%1;border-radius:4px;min-height:32px;min-width:32px;margin:2px;}QScrollBar::handle:hover{background:%2;}").arg(line, pal.color(QPalette::Shadow).name()));
    add(QStringLiteral("QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;}QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}"));
    add(QStringLiteral("QSplitter::handle{background:%1;}QSplitter::handle:horizontal{width:1px;}QSplitter::handle:vertical{height:1px;}").arg(line));
    add(QStringLiteral("QMenu{background:%1;border:1px solid %2;border-radius:8px;padding:6px;}QMenu::item{padding:6px 24px 6px 12px;border-radius:5px;}QMenu::item:selected{background:%3;color:%4;}QMenu::separator{height:1px;background:%2;margin:5px 8px;}")
            .arg(base, line, a, pal.color(QPalette::HighlightedText).name()));
    add(QStringLiteral("QMenuBar{background:%1;padding:2px 6px;}QMenuBar::item{padding:4px 10px;border-radius:5px;background:transparent;}QMenuBar::item:selected{background:%2;}").arg(window, hover));
    add(QStringLiteral("QToolTip{background:%1;color:%2;border:0;border-radius:5px;padding:5px 8px;}").arg(pal.color(QPalette::ToolTipBase).name(), pal.color(QPalette::ToolTipText).name()));

    // --- status bar: slim, no frames
    add(QStringLiteral("QStatusBar{background:%1;border-top:1px solid %2;}QStatusBar::item{border:0;}QStatusBar QLabel{color:%3;}").arg(window, line, muted));
    add(QStringLiteral("QStatusBar QSpinBox{padding:2px 4px;} QStatusBar QComboBox{padding:2px 8px;}"));

    // --- check boxes / radio buttons
    const QString check = arrowFile(QStringLiteral("check"), QColor(onAcc));
    add(QStringLiteral("QCheckBox::indicator, QRadioButton::indicator{width:15px;height:15px;border:1px solid %1;background:%2;}QCheckBox::indicator{border-radius:4px;}QRadioButton::indicator{border-radius:8px;}").arg(muted, base));
    add(QStringLiteral("QCheckBox::indicator:checked{background:%1;border-color:%1;image:url(%2);}QRadioButton::indicator:checked{background:%1;border:4px solid %3;}QCheckBox::indicator:disabled, QRadioButton::indicator:disabled{border-color:%4;}").arg(a, check, base, line));

    // --- Home
    add(QStringLiteral("#home{background:%1;}").arg(window));
    add(QStringLiteral("#home QLabel#home-title{font-size:26px;font-weight:700;}#home QLabel#home-sub{color:%1;font-size:14px;}").arg(muted));
    add(QStringLiteral("#home QLabel#section{color:%1;font-weight:600;font-size:12px;}").arg(muted));
    add(QStringLiteral("#home QToolButton[tile=\"true\"]{background:%1;border:1px solid %2;border-radius:12px;padding:12px 8px;font-weight:500;}").arg(base, line));
    add(QStringLiteral("#home QToolButton[tile=\"true\"]:hover{border-color:%1;background:%2;}").arg(a, accSoft));
    add(QStringLiteral("#home QListWidget{background:%1;border:1px solid %2;border-radius:12px;padding:6px;}").arg(base, line));
    add(QStringLiteral("#home QListWidget::item{padding:10px 12px;border-radius:8px;margin:1px 0;}"));
    return s;
}
}
