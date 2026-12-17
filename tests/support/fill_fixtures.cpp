#include "fill_fixtures.h"
#include <QList>
#include <QString>

namespace fillfx {
static QByteArray assemble(const QList<QByteArray>& objs) {
    QByteArray out = "%PDF-1.7\n";
    for (int i = 0; i < objs.size(); ++i) out += QByteArray::number(i + 1) + " 0 obj\n" + objs[i] + "\nendobj\n";
    out += "trailer\n<< /Size " + QByteArray::number(objs.size() + 1) + " /Root 1 0 R >>\n%%EOF\n";
    return out;
}
static QByteArray stream(const QByteArray& dict, const QByteArray& body) {
    return "<< " + dict + " /Length " + QByteArray::number(body.size()) + " >>\nstream\n" + body + "\nendstream";
}

QByteArray formPdf(int rotate) {
    QList<QByteArray> o;
    // 1 catalog, 2 pages, 3 page, 4 content, 5 font
    o << "<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [6 0 R 7 0 R 8 0 R 9 0 R 12 0 R 13 0 R 14 0 R] /DR << /Font << /Helv 5 0 R >> >> /DA (/Helv 0 Tf 0 g) /NeedAppearances true >> >>";
    o << "<< /Type /Pages /Kids [3 0 R] /Count 1 >>";
    o << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Rotate " + QByteArray::number(rotate) + " /Resources << /Font << /F1 5 0 R /Helv 5 0 R >> >> /Contents 4 0 R /Annots [6 0 R 7 0 R 8 0 R 10 0 R 11 0 R 15 0 R 16 0 R 17 0 R] >>";
    o << stream("", "BT /F1 12 Tf 72 780 Td (Name:) Tj 0 -40 Td (Notes:) Tj 0 -100 Td (I agree) Tj ET");
    o << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>";
    // 6 text name
    o << "<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /TU (Your full name) /MaxLen 10 /Rect [120 770 300 792] /F 4 /P 3 0 R /DA (/Helv 12 Tf 0 g) /MK << /BC [0 0 0] >> >>";
    // 7 multiline
    o << "<< /Type /Annot /Subtype /Widget /FT /Tx /Ff 4096 /T (notes) /Rect [120 660 400 750] /F 4 /P 3 0 R /DA (/Helv 11 Tf 0 g) /MK << /BC [0 0 0] >> >>";
    // 8 checkbox
    o << "<< /Type /Annot /Subtype /Widget /FT /Btn /T (agree) /V /Off /AS /Off /Rect [120 600 140 620] /F 4 /P 3 0 R /MK << /CA (4) >> /AP << /N << /Yes 18 0 R /Off 19 0 R >> >> >>";
    // 9 radio parent
    o << "<< /FT /Btn /Ff 49152 /T (size) /V /Off /Kids [10 0 R 11 0 R] >>";
    // 10, 11 radio kids
    o << "<< /Type /Annot /Subtype /Widget /Parent 9 0 R /AS /Off /Rect [120 560 136 576] /F 4 /P 3 0 R /AP << /N << /S 18 0 R /Off 19 0 R >> >> >>";
    o << "<< /Type /Annot /Subtype /Widget /Parent 9 0 R /AS /Off /Rect [160 560 176 576] /F 4 /P 3 0 R /AP << /N << /M 18 0 R /Off 19 0 R >> >> >>";
    // 12 combo, 13 list, 14 button (fields; widgets 15,16,17 on page)
    o << "<< /Type /Annot /Subtype /Widget /FT /Ch /Ff 131072 /T (country) /Opt [(Italy) (France) [(DE) (Germany)]] /Rect [120 500 300 522] /F 4 /P 3 0 R /DA (/Helv 12 Tf 0 g) /MK << /BC [0 0 0] >> >>";
    o << "<< /Type /Annot /Subtype /Widget /FT /Ch /T (colors) /Ff 2097152 /Opt [(Red) (Green) (Blue)] /Rect [120 400 300 480] /F 4 /P 3 0 R /DA (/Helv 12 Tf 0 g) /MK << /BC [0 0 0] >> >>";
    o << "<< /Type /Annot /Subtype /Widget /FT /Btn /Ff 65536 /T (go) /Rect [120 350 200 376] /F 4 /P 3 0 R /DA (/Helv 12 Tf 0 g) /MK << /CA (Submit) /BG [0.85] /BC [0] >> >>";
    // 15,16,17 -> same dicts again? widgets must be one object: reuse 12,13,14 in /Annots instead (fixed below)
    o << "<< >>"; o << "<< >>"; o << "<< >>";
    // 18 on, 19 off appearance
    o << stream("/Type /XObject /Subtype /Form /BBox [0 0 20 20]", "0 G 2 w 3 10 m 8 4 l 17 16 l S");
    o << stream("/Type /XObject /Subtype /Form /BBox [0 0 20 20]", "");
    QByteArray s = assemble(o);
    // page annots: replace placeholders 15 16 17 by 12 13 14
    s.replace("/Annots [6 0 R 7 0 R 8 0 R 10 0 R 11 0 R 15 0 R 16 0 R 17 0 R]", "/Annots [6 0 R 7 0 R 8 0 R 10 0 R 11 0 R 12 0 R 13 0 R 14 0 R]");
    return s;
}

QByteArray flatFormPdf() {
    QList<QByteArray> o;
    o << "<< /Type /Catalog /Pages 2 0 R >>";
    o << "<< /Type /Pages /Kids [3 0 R] /Count 1 >>";
    o << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>";
    QByteArray c =
        "BT /F1 12 Tf 72 780 Td (Surname: ____________________) Tj ET\n"
        "BT /F1 12 Tf 72 740 Td (First name) Tj ET\n"
        "0.5 w 150 736 m 400 736 l S\n"                           // ruled line to the right of the label
        "BT /F1 12 Tf 72 700 Td (Date of birth) Tj ET\n"
        "150 690 20 20 re S 170 690 20 20 re S 190 690 20 20 re S 210 690 20 20 re S 230 690 20 20 re S\n"  // comb
        "BT /F1 12 Tf 72 650 Td (Address) Tj ET\n"
        "150 620 250 40 re S\n"                                   // free box
        "72 590 12 12 re S BT /F1 12 Tf 92 591 Td (Married) Tj ET\n"  // check square
        "BT /F1 12 Tf 72 540 Td (Some paragraph text that is not a field at all.) Tj ET\n";
    o << "<< /Length " + QByteArray::number(c.size()) + " >>\nstream\n" + c + "endstream";
    o << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>";
    return assemble(o);
}
}
