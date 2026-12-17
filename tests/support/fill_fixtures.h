// Fixtures for the fill/sign area (generated at test time).
#pragma once
#include <QByteArray>
namespace fillfx {
/// One A4 page (optionally rotated) with an AcroForm: text "name" (maxlen 10), multiline "notes", checkbox "agree",
/// radio group "size" (S/M/L), combo "country", list "colors", push button "go", all hand-written (xref repaired by MuPDF).
QByteArray formPdf(int rotate = 0);
/// A flat form: labels with underscore runs, ruled lines, boxes, comb cells and a check square (vector paths + text).
QByteArray flatFormPdf();
}
