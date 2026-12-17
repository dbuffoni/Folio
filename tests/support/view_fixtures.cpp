#include "view_fixtures.h"
#include "core/pdfdoc.h"
#include "testpdf.h"
#include <QList>
#include <memory>

namespace viewfx {
namespace {
struct Builder {
    QList<QByteArray> objs;   // index = number - 1
    int add(const QByteArray& body) { objs << body; return int(objs.size()); }
    void set(int num, const QByteArray& body) { objs[num - 1] = body; }
    QByteArray finish(int root) {
        QByteArray out = "%PDF-1.7\n%\xE2\xE3\xCF\xD3\n";
        QList<int> off;
        for (int i = 0; i < objs.size(); ++i) {
            off << int(out.size());
            out += QByteArray::number(i + 1) + " 0 obj\n" + objs[i] + "\nendobj\n";
        }
        const int xref = int(out.size());
        out += "xref\n0 " + QByteArray::number(objs.size() + 1) + "\n0000000000 65535 f \n";
        for (int o : off) out += QByteArray::number(o).rightJustified(10, '0') + " 00000 n \n";
        out += "trailer\n<< /Size " + QByteArray::number(objs.size() + 1) + " /Root " + QByteArray::number(root) + " 0 R /Info << /Title (Fixture doc) /Author (Test Author) /Producer (view tests) /CreationDate (D:20240131120000Z) >> >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
        return out;
    }
};
QByteArray stream(const QByteArray& content) { return "<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n" + content + "\nendstream"; }
QByteArray text(double h, const QList<QByteArray>& lines) {
    QByteArray c = "BT /F1 12 Tf 18 TL 72 " + QByteArray::number(h - 72) + " Td\n";
    for (const auto& l : lines) c += "(" + l + ") Tj T*\n";
    return c + "ET\n";
}
}

QByteArray linked() {
    Builder b;
    const int cat = b.add({}), pages = b.add({}), font = b.add("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
    const int outRoot = b.add({}), c1 = b.add({}), s11 = b.add({}), c2 = b.add({}), ext = b.add({});
    struct Pg { double w, h; int rot; QList<QByteArray> lines; };
    const QList<Pg> pgs = {
        {595.276, 841.89, 0, {"Page 1", "alpha beta gamma", "Alpha uppercase and alphabet word", "plain line"}},
        {595.276, 841.89, 90, {"Page 2 rotated", "beta only"}},
        {612, 792, 0, {"Page 3", "alpha alpha twice"}},
        {595.276, 841.89, 0, {"Page 4", "the end"}},
    };
    QList<int> pageObjs, contents;
    for (int i = 0; i < pgs.size(); ++i) { contents << b.add(stream(text(pgs[i].h, pgs[i].lines))); pageObjs << b.add({}); }
    QByteArray kids;
    for (int p : pageObjs) kids += QByteArray::number(p) + " 0 R ";
    b.set(cat, "<< /Type /Catalog /Pages " + QByteArray::number(pages) + " 0 R /Outlines " + QByteArray::number(outRoot) + " 0 R >>");
    b.set(pages, "<< /Type /Pages /Count 4 /Kids [" + kids + "] >>");
    auto dest = [&](int pg, int x, int y) { return "[" + QByteArray::number(pageObjs[pg]) + " 0 R /XYZ " + QByteArray::number(x) + " " + QByteArray::number(y) + " 0]"; };
    // annotations on page 1
    const int l1 = b.add("<< /Type /Annot /Subtype /Link /Rect [72 600 272 620] /Border [0 0 0] /Dest " + dest(2, 100, 700) + " >>");
    const int l2 = b.add("<< /Type /Annot /Subtype /Link /Rect [72 560 272 580] /Border [0 0 0] /Dest " + dest(1, 100, 700) + " >>");
    const int l3 = b.add("<< /Type /Annot /Subtype /Link /Rect [72 520 272 540] /Border [0 0 0] /A << /S /URI /URI (https://example.com/path) >> >>");
    const int l4 = b.add("<< /Type /Annot /Subtype /Link /Rect [72 480 272 500] /Border [0 0 0] /A << /S /URI /URI (javascript:alert\\(1\\)) >> >>");
    for (int i = 0; i < pgs.size(); ++i) {
        QByteArray d = "<< /Type /Page /Parent " + QByteArray::number(pages) + " 0 R /MediaBox [0 0 " + QByteArray::number(pgs[i].w) + " " + QByteArray::number(pgs[i].h) + "] /Rotate " + QByteArray::number(pgs[i].rot) +
                       " /Contents " + QByteArray::number(contents[i]) + " 0 R /Resources << /Font << /F1 " + QByteArray::number(font) + " 0 R >> >>";
        if (i == 0) d += " /Annots [" + QByteArray::number(l1) + " 0 R " + QByteArray::number(l2) + " 0 R " + QByteArray::number(l3) + " 0 R " + QByteArray::number(l4) + " 0 R]";
        b.set(pageObjs[i], d + " >>");
    }
    auto n = [](int x) { return QByteArray::number(x); };
    b.set(outRoot, "<< /Type /Outlines /First " + n(c1) + " 0 R /Last " + n(ext) + " 0 R /Count 4 >>");
    b.set(c1, "<< /Title (Chapter 1) /Parent " + n(outRoot) + " 0 R /Next " + n(c2) + " 0 R /First " + n(s11) + " 0 R /Last " + n(s11) + " 0 R /Count 1 /Dest " + dest(0, 0, 800) + " >>");
    b.set(s11, "<< /Title (Section 1.1) /Parent " + n(c1) + " 0 R /Dest " + dest(2, 0, 700) + " >>");
    b.set(c2, "<< /Title (Chapter 2) /Parent " + n(outRoot) + " 0 R /Prev " + n(c1) + " 0 R /Next " + n(ext) + " 0 R /Dest " + dest(3, 0, 800) + " >>");
    b.set(ext, "<< /Title (External) /Parent " + n(outRoot) + " 0 R /Prev " + n(c2) + " 0 R /A << /S /URI /URI (https://example.org/) >> >>");
    return b.finish(cat);
}

QByteArray encrypted(const QString& password) {
    QString err;
    std::unique_ptr<folio::PdfDoc> d(folio::PdfDoc::openData(linked(), {}, &err));
    folio::SaveOptions o; o.userPassword = password;
    return d->toBytes(o);
}

QByteArray needles(int pages, int every) {
    QList<testpdf::PageSpec> l;
    for (int i = 0; i < pages; ++i) {
        testpdf::PageSpec p;
        p.lines << QStringLiteral("Page %1 of %2").arg(i + 1).arg(pages);
        p.lines << (i % every == 0 ? QStringLiteral("find the needle in this haystack line") : QStringLiteral("nothing to see here"));
        l << p;
    }
    return testpdf::build(l);
}
}
