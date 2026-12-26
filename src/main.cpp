#include "core/diag.h"
#include "features/app_prefs.h"
#include "ui/mainwindow.h"
#include "ui/platformselect.h"
#include "ui/qmlregister.h"
#include "ui/selftest.h"
#include "ui/settings.h"
#include "ui/singleinstance.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QTimer>

int main(int argc, char** argv) {
    folio::platformselect::apply();   // before QApplication: Wayland without GL buffer support falls back to XWayland
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Folio"));
    QApplication::setOrganizationName(QStringLiteral("Folio"));
    QApplication::setApplicationVersion(QStringLiteral(FOLIO_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("folio"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/logo.svg")));
    folio::diag::init(QStringLiteral(FOLIO_VERSION));   // log file + crash report (Help ▸ Open log folder)
    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("Folio — everyday PDF editor"));
    cli.addHelpOption(); cli.addVersionOption();
    cli.addPositionalArgument(QStringLiteral("file"), QStringLiteral("PDF files to open"), QStringLiteral("[file...]"));
    QCommandLineOption selftest(QStringLiteral("selftest"), QStringLiteral("Open <pdf>, render, save a copy, print SELFTEST OK and exit (packaging smoke test)."), QStringLiteral("pdf"));
    selftest.setFlags(QCommandLineOption::HiddenFromHelp);
    cli.addOption(selftest);
    QCommandLineOption newInstance(QStringLiteral("new-instance"), QStringLiteral("Do not forward the files to a running Folio."));
    cli.addOption(newInstance);
    QCommandLineOption autoFill(QStringLiteral("autofill"), QStringLiteral("Open the files and start Auto-fill (used by the file manager action)."));
    cli.addOption(autoFill);
    cli.process(app);

    folio::registerQmlTypes();
    if (cli.isSet(selftest)) return folio::selftest::run(cli.value(selftest));

    // Files are forwarded as absolute paths: the running instance has another working directory.
    QStringList files;
    for (const QString& f : cli.positionalArguments()) files << QDir::current().absoluteFilePath(f);
    // the --autofill request travels with the file list (a marker entry), also when a running Folio takes it over
    static const QString kAutoFill = QStringLiteral("--autofill");
    if (cli.isSet(autoFill)) files.prepend(kAutoFill);

    folio::SingleInstance single(qEnvironmentVariable("FOLIO_INSTANCE_KEY"));
    if (!cli.isSet(newInstance) && !single.listen()) {
        if (single.forward(files)) return 0;
        // The running instance did not answer: fall through and start normally.
    }
    folio::prefs::applyTheme();
    folio::registerQmlTypes();
    folio::MainWindow w;
    auto openAll = [&w](const QStringList& list) {
        bool fill = false, opened = false;
        for (const QString& f : list) { if (f == kAutoFill) fill = true; else opened = w.openFile(f) || opened; }
        if (fill && opened) w.triggerCommand(QStringLiteral("profile.autofill"));
    };
    QObject::connect(&single, &folio::SingleInstance::openRequested, &w, [&w, openAll](const QStringList& list) {
        openAll(list);
        w.activate();
    });
    w.show();
    openAll(files);
    return app.exec();
}
