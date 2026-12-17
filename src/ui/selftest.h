// Hidden `folio --selftest <pdf>` mode used by the AppImage smoke test (packaging/smoke.sh): exercises the real
// stack in the packaged binary (Qt platform plugin, MuPDF, PdfDoc render/save, icon and SVG plugins, SQLite driver)
// and reports through the exit code and a "SELFTEST OK" line.
#pragma once
#include <QString>

namespace folio::selftest {
/// Runs the checks; prints "SELFTEST OK ..." to stdout or "SELFTEST FAIL: reason" to stderr. Returns the exit code.
/// Needs a QApplication (widgets and the main window are created).
int run(const QString& pdfPath);
}
