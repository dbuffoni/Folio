#include "features/app_help.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QSvgRenderer>
#include <QPainter>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <mupdf/fitz.h>

namespace folio {
bool tutorialDone() { return settings::store().value("tutorial/done", false).toBool(); }

namespace {
struct Slide { const char* icon; QString title; QString body; QStringList tags; };
QList<Slide> slides() {
    return {
        {"layout-grid", QObject::tr("Five modes, fewer buttons"),
         QObject::tr("View, Organise, Annotate, Fill && Sign and Edit each show only the tools you need. Pick a mode from the bar under the menu (Alt+1 to Alt+5), and press Ctrl+K to find any action."), {QObject::tr("Alt+1…5 switch mode"), QObject::tr("Ctrl+K finds anything")}},
        {"search", QObject::tr("Find your way around"),
         QObject::tr("Press Ctrl+F to search the whole document: every match is highlighted and listed in the sidebar. Thumbnails and bookmarks (F4) jump to a page, and links inside the PDF work as you would expect."), {QObject::tr("Ctrl+F search"), QObject::tr("F3 next match"), QObject::tr("F4 sidebar")}},
        {"moon", QObject::tr("Easy on the eyes"),
         QObject::tr("Choose Dark, Sepia or High contrast from View ▸ Reading mode. Pages are recoloured while you read; the file itself never changes. Folio remembers the page and zoom of every file you open."), {QObject::tr("Dark pages"), QObject::tr("Sepia"), QObject::tr("High contrast")}},
        {"file-pen", QObject::tr("Fill, sign and edit with a safety net"),
         QObject::tr("Every change can be undone with Ctrl+Z. While you work, Folio writes unsaved changes to a recovery folder every 30 seconds, and offers to restore them if the application ever closes unexpectedly."), {QObject::tr("Unlimited undo"), QObject::tr("Auto-recovery")}},
        {"eye-off", QObject::tr("Your files stay on this device"),
         QObject::tr("No accounts, no telemetry, no network calls. Links in a PDF only open after you confirm them. Settings (Ctrl+,) holds the theme, default zoom, units and your author name."), {QObject::tr("No accounts"), QObject::tr("No telemetry"), QObject::tr("Files stay here")}},
        {"circle-check", QObject::tr("You are ready"),
         QObject::tr("Open a PDF, or drop one on the window, to start. Help ▸ Tutorial shows this again, and F1 lists every keyboard shortcut."), {QObject::tr("Open or drop a PDF"), QObject::tr("F1 shortcuts")}},
    };
}
}

TutorialDialog::TutorialDialog(QWidget* parent) : QDialog(parent) {
    setObjectName("tutorial");
    setWindowTitle(tr("Welcome to Folio"));
    setMinimumSize(560, 400);
    auto* lay = new QVBoxLayout(this);
    m_stack = new QStackedWidget;
    int n = 0;
    for (const Slide& s : slides()) {
        auto* page = new QWidget;
        auto* pl = new QVBoxLayout(page);
        auto* hero = new QLabel; hero->setAlignment(Qt::AlignCenter); hero->setPixmap(icons::get(s.icon).pixmap(72, 72)); hero->setMinimumHeight(110);
        auto* t = new QLabel(QStringLiteral("<h2>%1</h2>").arg(s.title.toHtmlEscaped())); t->setAlignment(Qt::AlignCenter); t->setObjectName(QStringLiteral("slide-title-%1").arg(n));
        auto* b = new QLabel(QString(s.body).replace("&&", "&")); b->setWordWrap(true); b->setAlignment(Qt::AlignCenter); b->setTextFormat(Qt::PlainText);
        auto* tags = new QLabel(s.tags.join(QStringLiteral("   ·   "))); tags->setAlignment(Qt::AlignCenter); tags->setEnabled(false);
        pl->addWidget(hero); pl->addWidget(t); pl->addWidget(b); pl->addWidget(tags); pl->addStretch(1);
        m_stack->addWidget(page);
        ++n;
    }
    lay->addWidget(m_stack, 1);
    m_dots = new QLabel; m_dots->setAlignment(Qt::AlignCenter); m_dots->setObjectName("tutorial-dots");
    lay->addWidget(m_dots);
    auto* row = new QHBoxLayout;
    skip = new QPushButton(tr("Skip")); skip->setObjectName("tutorial-skip");
    back = new QPushButton(tr("Back")); back->setObjectName("tutorial-back");
    next = new QPushButton(tr("Next")); next->setObjectName("tutorial-next"); next->setDefault(true);
    row->addWidget(skip); row->addStretch(1); row->addWidget(back); row->addWidget(next);
    lay->addLayout(row);
    connect(skip, &QPushButton::clicked, this, [this] { m_finished = true; settings::store().setValue("tutorial/done", true); settings::store().sync(); reject(); });
    connect(back, &QPushButton::clicked, this, [this] { goTo(m_index - 1); });
    connect(next, &QPushButton::clicked, this, [this] { if (m_index + 1 >= kSlides) { m_finished = true; settings::store().setValue("tutorial/done", true); settings::store().sync(); accept(); } else goTo(m_index + 1); });
    connect(this, &QDialog::finished, this, [] { settings::store().setValue("tutorial/done", true); settings::store().sync(); });   // any way of closing counts
    goTo(0);
}

void TutorialDialog::goTo(int i) {
    m_index = std::clamp(i, 0, kSlides - 1);
    m_stack->setCurrentIndex(m_index);
    QString dots;
    for (int k = 0; k < kSlides; ++k) dots += k == m_index ? QStringLiteral("● ") : QStringLiteral("○ ");
    m_dots->setText(dots.trimmed());
    m_dots->setAccessibleName(tr("Slide %1 of %2").arg(m_index + 1).arg(kSlides));
    back->setEnabled(m_index > 0);
    next->setText(m_index + 1 >= kSlides ? tr("Done") : tr("Next"));
    skip->setVisible(m_index + 1 < kSlides);
}
QString TutorialDialog::title() const { auto* l = m_stack->currentWidget()->findChild<QLabel*>(QStringLiteral("slide-title-%1").arg(m_index)); return l ? l->text() : QString(); }

QString aboutText() {
    return QObject::tr("<h2>Folio %1</h2>"
        "<p>An everyday PDF editor for Linux. Everything happens on your device.</p>"
        "<p>Folio is free software, licensed under the <b>GNU General Public License, version 3 or later</b> (GPL-3.0-or-later). You may redistribute and modify it under those terms; there is no warranty.</p>"
        "<p><b>Built with</b><br>"
        "MuPDF %2 &mdash; © Artifex Software, Inc., licensed under the GNU Affero General Public License v3 (AGPL-3.0).<br>"
        "Qt %3 &mdash; © The Qt Company, licensed under the GNU Lesser General Public License v3 (LGPL-3.0), dynamically linked.<br>"
        "Lucide icons &mdash; ISC licence.</p>"
        "<p>See THIRD-PARTY-NOTICES.md for the complete list.</p>").arg(QApplication::applicationVersion(), QString::fromLatin1(FZ_VERSION), QString::fromLatin1(qVersion()));
}

ShortcutsDialog::ShortcutsDialog(MainWindow* w) : QDialog(w) {
    setObjectName("shortcuts-dialog");
    setWindowTitle(tr("Keyboard shortcuts"));
    resize(520, 560);
    auto* lay = new QVBoxLayout(this);
    auto* filter = new QLineEdit; filter->setPlaceholderText(tr("Filter")); filter->setClearButtonEnabled(true); filter->setObjectName("shortcuts-filter");
    auto* tree = new QTreeWidget; tree->setObjectName("shortcuts-tree");
    tree->setHeaderLabels({tr("Action"), tr("Shortcut")}); tree->setRootIsDecorated(false); tree->setAlternatingRowColors(true);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    QList<QPair<QString, QString>> rows;
    for (QAction* a : w->allCommands()) {
        if (a->shortcut().isEmpty()) continue;
        QString t = a->text(); t.replace("&&", "\x01").remove('&').replace(QChar(1), '&');
        if (t.startsWith("Undo ")) t = "Undo"; else if (t.startsWith("Redo ")) t = "Redo";
        rows << qMakePair(t, a->shortcut().toString(QKeySequence::NativeText));
    }
    rows << qMakePair(tr("Zoom (Ctrl + mouse wheel)"), QStringLiteral("Ctrl+Wheel")) << qMakePair(tr("Scroll one screen"), QStringLiteral("PgDown / PgUp / Space"))
         << qMakePair(tr("First / last page"), QStringLiteral("Home / End")) << qMakePair(tr("Scroll"), QStringLiteral("↑ ↓ ← →")) << qMakePair(tr("Close find bar"), QStringLiteral("Esc"));
    std::sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first.localeAwareCompare(b.first) < 0; });
    for (auto& r : rows) tree->addTopLevelItem(new QTreeWidgetItem({r.first, r.second}));
    connect(filter, &QLineEdit::textChanged, this, [tree](const QString& f) { for (int i = 0; i < tree->topLevelItemCount(); ++i) { auto* it = tree->topLevelItem(i); it->setHidden(!f.isEmpty() && !it->text(0).contains(f, Qt::CaseInsensitive) && !it->text(1).contains(f, Qt::CaseInsensitive)); } });
    lay->addWidget(filter); lay->addWidget(tree, 1);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::accept);
    lay->addWidget(bb);
}
int ShortcutsDialog::rowCount() const { return findChild<QTreeWidget*>("shortcuts-tree")->topLevelItemCount(); }

class AppHelp : public Feature {
public:
    const char* id() const override { return "app-help"; }
    void install(MainWindow& w) override {
        QMenu* help = w.menu("help");
        auto* tut = w.addCommand("help.tutorial", QObject::tr("&Tutorial"), "lightbulb", {}, help, false);
        QObject::connect(tut, &QAction::triggered, &w, [&w] { TutorialDialog d(&w); d.exec(); });
        auto* keys = w.addCommand("help.shortcuts", QObject::tr("&Keyboard shortcuts"), "keyboard", QKeySequence(Qt::Key_F1), help, false);
        QObject::connect(keys, &QAction::triggered, &w, [&w] { ShortcutsDialog d(&w); d.exec(); });
        help->addSeparator();
        auto* about = w.addCommand("help.about", QObject::tr("&About Folio"), "info", {}, help, false);
        QObject::connect(about, &QAction::triggered, &w, [&w] {
            QMessageBox mb(QMessageBox::NoIcon, QObject::tr("About Folio"), aboutText(), QMessageBox::Ok, &w);
            mb.setIconPixmap(QIcon(":/logo.svg").pixmap(64, 64));
            mb.setTextFormat(Qt::RichText);
            mb.setObjectName("about-dialog");
            mb.exec();
        });
        if (prefs::interactiveStartup() && !tutorialDone())
            QTimer::singleShot(600, &w, [tut] { tut->trigger(); });   // first run: shown even without a document
    }
};
FOLIO_FEATURE(AppHelp)
} // namespace folio
