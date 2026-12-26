#include "features/app_help.h"
#include "core/diag.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QTimer>
#include <algorithm>
#include <mupdf/fitz.h>

namespace folio {
bool tutorialDone() { return settings::store().value("tutorial/done", false).toBool(); }
void setTutorialDone() { settings::store().setValue("tutorial/done", true); settings::store().sync(); }

QVariantList tutorialSlides() {
    struct Slide { const char* icon; QString title; QString body; QStringList tags; };
    const QList<Slide> s = {
        {"layout-grid", QObject::tr("Five modes, fewer buttons"),
         QObject::tr("View, Organise, Annotate, Fill & Sign, Edit document and Edit form each show only the tools you need. Pick a mode in the top bar (Alt+1 to Alt+6); in a narrow window the modes are in one menu button, and press Ctrl+K to find any action."), {QObject::tr("Alt+1…6 switch mode"), QObject::tr("Ctrl+K finds anything")}},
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
    QVariantList out;
    for (const Slide& x : s) out << QVariantMap{{"icon", x.icon}, {"title", x.title}, {"body", x.body}, {"tags", x.tags}};
    return out;
}

QString aboutText() {
    return QObject::tr("<p>An everyday PDF editor for Linux. Everything happens on your device.</p>"
        "<p>Folio is free software, licensed under the <b>GNU General Public License, version 3 or later</b> (GPL-3.0-or-later). You may redistribute and modify it under those terms; there is no warranty.</p>"
        "<p><b>Built with</b><br>"
        "MuPDF %1 &mdash; © Artifex Software, Inc., licensed under the GNU Affero General Public License v3 (AGPL-3.0).<br>"
        "Qt %2 &mdash; © The Qt Company, licensed under the GNU Lesser General Public License v3 (LGPL-3.0), dynamically linked.<br>"
        "Lucide icons &mdash; ISC licence.</p>"
        "<p>See THIRD-PARTY-NOTICES.md for the complete list.</p>").arg(QString::fromLatin1(FZ_VERSION), QString::fromLatin1(qVersion()));
}

QVariantList shortcutRows(MainWindow& w) {
    QList<QPair<QString, QString>> rows;
    for (QAction* a : w.allCommands()) {
        if (a->shortcut().isEmpty()) continue;
        QString t = a->text(); t.replace("&&", "\x01").remove('&').replace(QChar(1), '&');
        if (t.startsWith("Undo ")) t = QObject::tr("Undo"); else if (t.startsWith("Redo ")) t = QObject::tr("Redo");
        rows << qMakePair(t.remove(QStringLiteral("…")).trimmed(), a->shortcut().toString(QKeySequence::NativeText));
    }
    rows << qMakePair(QObject::tr("Zoom (Ctrl + mouse wheel)"), QStringLiteral("Ctrl+Wheel")) << qMakePair(QObject::tr("Scroll one screen"), QStringLiteral("PgDown / PgUp / Space"))
         << qMakePair(QObject::tr("First / last page"), QStringLiteral("Home / End")) << qMakePair(QObject::tr("Scroll"), QStringLiteral("↑ ↓ ← →")) << qMakePair(QObject::tr("Close find bar"), QStringLiteral("Esc"));
    std::sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first.localeAwareCompare(b.first) < 0; });
    QVariantList out;
    for (auto& r : rows) out << QVariantMap{{"text", r.first}, {"shortcut", r.second}};
    return out;
}

class AppHelp : public Feature {
public:
    const char* id() const override { return "app-help"; }
    void install(MainWindow& w) override {
        ActionList* help = w.menu("help");
        auto* tut = w.addCommand("help.tutorial", QObject::tr("&Tutorial"), "lightbulb", {}, help, false);
        QObject::connect(tut, &QAction::triggered, &w, [&w] {
            w.execDialog("app/AppTutorialDialog", {{"slides", tutorialSlides()}});
            setTutorialDone();                                     // any way of closing counts
        });
        auto* keys = w.addCommand("help.shortcuts", QObject::tr("&Keyboard shortcuts"), "keyboard", QKeySequence(Qt::Key_F1), help, false);
        QObject::connect(keys, &QAction::triggered, &w, [&w] { w.execDialog("app/AppShortcutsDialog", {{"rows", shortcutRows(w)}}); });
        help->addSeparator();
        auto* logs = w.addCommand("help.logs", QObject::tr("Open &log folder"), "folder-open", {}, help, false);
        QObject::connect(logs, &QAction::triggered, &w, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(diag::logDir())); });
        auto* about = w.addCommand("help.about", QObject::tr("&About Folio"), "info", {}, help, false);
        QObject::connect(about, &QAction::triggered, &w, [&w] {
            w.execDialog("app/AppAboutDialog", {{"version", QApplication::applicationVersion()}, {"text", aboutText()}});
        });
        if (prefs::interactiveStartup() && !tutorialDone())
            QTimer::singleShot(600, &w, [tut] { tut->trigger(); });   // first run: shown even without a document
    }
};
FOLIO_FEATURE(AppHelp)
} // namespace folio
