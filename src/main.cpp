#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Folio"));
    QApplication::setOrganizationName(QStringLiteral("Folio"));
    QApplication::setApplicationVersion(QStringLiteral(FOLIO_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("folio"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/logo.svg")));
    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("Folio — everyday PDF editor"));
    cli.addHelpOption(); cli.addVersionOption();
    cli.addPositionalArgument(QStringLiteral("file"), QStringLiteral("PDF files to open"), QStringLiteral("[file...]"));
    cli.process(app);
    folio::MainWindow w;
    w.show();
    for (const QString& f : cli.positionalArguments()) w.openFile(f);
    return app.exec();
}
