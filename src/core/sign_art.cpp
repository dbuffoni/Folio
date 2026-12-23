#include "core/sign_art.h"
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>
#include <cmath>

namespace folio::sign {

namespace {
struct FontDef { const char* name; const char* res; };
const FontDef kFonts[] = {
    {"Allura", ":/data/handwriting-Allura.ttf"},       {"Caveat", ":/data/handwriting-Caveat.ttf"},
    {"Dancing Script", ":/data/handwriting-DancingScript.ttf"}, {"Great Vibes", ":/data/handwriting-GreatVibes.ttf"},
    {"Kalam", ":/data/handwriting-Kalam.ttf"},         {"Pacifico", ":/data/handwriting-Pacifico.ttf"},
    {"Parisienne", ":/data/handwriting-Parisienne.ttf"}, {"Sacramento", ":/data/handwriting-Sacramento.ttf"},
};

QString loadFont(const QString& res) {
    static QHash<QString, QString> cache;
    auto it = cache.find(res);
    if (it != cache.end()) return it.value();
    QString family;
    int id = QFontDatabase::addApplicationFont(res);
    if (id >= 0) { auto f = QFontDatabase::applicationFontFamilies(id); if (!f.isEmpty()) family = f.first(); }
    cache.insert(res, family);
    return family;
}

/// Flatten any path to M/L/C/Z elements only (QPainterPath::addText yields M/L/C already; rounded rects use arcs->curves).
QPainterPath normalized(const QPainterPath& p) { return p; }

Shape strokeShape(const QPainterPath& p, const QColor& c, double w) { Shape s; s.path = normalized(p); s.fill = false; s.color = c; s.width = w; return s; }
Shape fillShape(const QPainterPath& p, const QColor& c) { Shape s; s.path = normalized(p); s.fill = true; s.color = c; return s; }

QRectF boundsOf(const QVector<Shape>& shapes) {
    QRectF r;
    for (const auto& s : shapes) {
        QRectF b = s.path.boundingRect();
        if (!s.fill) b.adjust(-s.width / 2, -s.width / 2, s.width / 2, s.width / 2);
        r = r.isNull() ? b : r.united(b);
    }
    return r;
}
void transformShapes(QVector<Shape>& shapes, const QTransform& t, double widthScale) {
    for (auto& s : shapes) { s.path = t.map(s.path); s.width *= widthScale; }
}
} // namespace

QStringList handwritingFonts() {
    QStringList l;
    for (auto& f : kFonts) l << f.name;
    return l;
}

constexpr double kMaxStrokeScale = 4.0;

Art fromStrokes(const QVector<QVector<QPointF>>& strokes, const QColor& color, double penWidth, double height) {
    Art a;
    QVector<Shape> shapes;
    for (const auto& pts : strokes) {
        if (pts.isEmpty()) continue;
        QPainterPath p;
        // drop near-duplicate points
        QVector<QPointF> q;
        for (const auto& pt : pts) if (q.isEmpty() || QLineF(q.last(), pt).length() > 0.3) q << pt;
        if (q.size() == 1) { p.addEllipse(q[0], penWidth / 2, penWidth / 2); shapes << fillShape(p, color); continue; }
        // Catmull-Rom -> cubic Bezier (smooth strokes stored as vector paths)
        p.moveTo(q[0]);
        for (int i = 0; i + 1 < q.size(); ++i) {
            QPointF p0 = q[std::max(0, i - 1)], p1 = q[i], p2 = q[i + 1], p3 = q[std::min(int(q.size()) - 1, i + 2)];
            QPointF c1 = p1 + (p2 - p0) / 6.0, c2 = p2 - (p3 - p1) / 6.0;
            p.cubicTo(c1, c2, p2);
        }
        shapes << strokeShape(p, color, penWidth);
    }
    if (shapes.isEmpty()) return a;
    QRectF b = boundsOf(shapes);
    double margin = 2;
    double f = height > 0 ? (height - 2 * margin) / std::max(1.0, b.height()) : 1.0;
    if (height > 0 && b.height() < 1) f = 1;
    // nearly flat ink (a horizontal line): the bounds are only the pen width, so fitting the height would blow the art up
    f = std::min(f, kMaxStrokeScale);
    QTransform t; t.translate(margin, margin); t.scale(f, f); t.translate(-b.left(), -b.top());
    transformShapes(shapes, t, f);
    a.shapes = shapes;
    a.size = QSizeF(b.width() * f + 2 * margin, b.height() * f + 2 * margin);
    return a;
}

Art fromText(const QString& text, const QString& fontName, const QColor& color, double height) {
    Art a;
    if (text.trimmed().isEmpty()) return a;
    QString res = kFonts[0].res;
    for (auto& f : kFonts) if (fontName == f.name) res = f.res;
    QString fam = loadFont(res);
    QFont font(fam.isEmpty() ? QString("sans-serif") : fam);
    font.setPixelSize(100);
    QPainterPath p;
    p.addText(0, 0, font, text);
    QRectF b = p.boundingRect();
    if (b.isEmpty()) return a;
    double margin = 2;
    double f = (height - 2 * margin) / b.height();
    QTransform t; t.translate(margin, margin); t.scale(f, f); t.translate(-b.left(), -b.top());
    Shape s = fillShape(t.map(p), color);
    a.shapes << s;
    a.size = QSizeF(b.width() * f + 2 * margin, height);
    return a;
}

Art textStamp(const QString& text, const QColor& color, bool bold, bool border, double height) {
    Art a;
    if (text.trimmed().isEmpty()) return a;
    QString fam = loadFont(":/data/liberation-sans-bold.ttf");
    QFont font(fam.isEmpty() ? QString("sans-serif") : fam);
    font.setPixelSize(100);
    if (bold) font.setBold(true);
    QPainterPath p;
    QStringList lines = text.split('\n');
    double y = 0;
    for (auto& l : lines) { p.addText(0, y, font, l); y += 115; }
    QRectF b = p.boundingRect();
    double pad = border ? height * 0.22 : 2;
    double textH = height - 2 * pad;
    double f = textH / b.height();
    QTransform t; t.translate(pad, pad); t.scale(f, f); t.translate(-b.left(), -b.top());
    a.shapes << fillShape(t.map(p), color);
    a.size = QSizeF(b.width() * f + 2 * pad, height);
    if (border) {
        double bw = std::max(1.2, height * 0.06);
        QRectF r(bw / 2, bw / 2, a.size.width() - bw, a.size.height() - bw);
        double rad = height * 0.18;
        // rounded rectangle with explicit cubic corners (no arcs)
        const double k = 0.5523 * rad;
        QPainterPath rr;
        rr.moveTo(r.left() + rad, r.top());
        rr.lineTo(r.right() - rad, r.top());
        rr.cubicTo(r.right() - rad + k, r.top(), r.right(), r.top() + rad - k, r.right(), r.top() + rad);
        rr.lineTo(r.right(), r.bottom() - rad);
        rr.cubicTo(r.right(), r.bottom() - rad + k, r.right() - rad + k, r.bottom(), r.right() - rad, r.bottom());
        rr.lineTo(r.left() + rad, r.bottom());
        rr.cubicTo(r.left() + rad - k, r.bottom(), r.left(), r.bottom() - rad + k, r.left(), r.bottom() - rad);
        rr.lineTo(r.left(), r.top() + rad);
        rr.cubicTo(r.left(), r.top() + rad - k, r.left() + rad - k, r.top(), r.left() + rad, r.top());
        rr.closeSubpath();
        a.shapes << strokeShape(rr, color, bw);
    }
    return a;
}

Art mark(const QString& name, const QColor& color, double size) {
    Art a; a.size = QSizeF(size, size);
    double s = size / 20.0;
    if (name == "check") {
        QPainterPath p; p.moveTo(3 * s, 10 * s); p.lineTo(8 * s, 16 * s); p.lineTo(17 * s, 4 * s);
        a.shapes << strokeShape(p, color, 2.4 * s);
    } else if (name == "cross") {
        QPainterPath p; p.moveTo(4 * s, 4 * s); p.lineTo(16 * s, 16 * s); p.moveTo(4 * s, 16 * s); p.lineTo(16 * s, 4 * s);
        a.shapes << strokeShape(p, color, 2.4 * s);
    } else {
        const double r = 6 * s, k = 0.5523 * r, cx = 10 * s, cy = 10 * s;
        QPainterPath p; p.moveTo(cx + r, cy);
        p.cubicTo(cx + r, cy + k, cx + k, cy + r, cx, cy + r);
        p.cubicTo(cx - k, cy + r, cx - r, cy + k, cx - r, cy);
        p.cubicTo(cx - r, cy - k, cx - k, cy - r, cx, cy - r);
        p.cubicTo(cx + k, cy - r, cx + r, cy - k, cx + r, cy);
        p.closeSubpath();
        a.shapes << fillShape(p, color);
    }
    return a;
}

QImage removeBackground(const QImage& src, int threshold) {
    QImage im = src.convertToFormat(QImage::Format_ARGB32);
    if (threshold < 0) return im;
    for (int y = 0; y < im.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(im.scanLine(y));
        for (int x = 0; x < im.width(); ++x) {
            QRgb c = line[x];
            int lum = qGray(c);
            int a = qAlpha(c);
            if (lum >= threshold) a = 0;
            else if (lum >= threshold - 24) a = a * (threshold - lum) / 24;   // soft edge
            line[x] = qRgba(qRed(c), qGreen(c), qBlue(c), a);
        }
    }
    return im;
}
QImage cropToContent(const QImage& src, int margin) {
    int x0 = src.width(), y0 = src.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
            if (qAlpha(src.pixel(x, y)) > 8) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return src;
    QRect r(QPoint(x0, y0), QPoint(x1, y1));
    r.adjust(-margin, -margin, margin, margin);
    return src.copy(r.intersected(src.rect()));
}
Art fromImage(const QImage& img, double height) {
    Art a;
    if (img.isNull()) return a;
    a.raster = img.convertToFormat(QImage::Format_ARGB32);
    a.size = QSizeF(height * img.width() / img.height(), height);
    return a;
}

QImage rasterize(const Art& a, double scale) {
    QSize px(std::max(1, int(std::ceil(a.size.width() * scale))), std::max(1, int(std::ceil(a.size.height() * scale))));
    QImage im(px, QImage::Format_ARGB32_Premultiplied);
    im.fill(Qt::transparent);
    QPainter p(&im);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (a.isRaster()) p.drawImage(QRectF(QPointF(0, 0), QSizeF(px)), a.raster);
    else {
        p.scale(scale, scale);
        for (const auto& s : a.shapes) {
            if (s.fill) { p.setPen(Qt::NoPen); p.setBrush(s.color); }
            else { QPen pen(s.color, s.width); pen.setCapStyle(Qt::RoundCap); pen.setJoinStyle(Qt::RoundJoin); p.setPen(pen); p.setBrush(Qt::NoBrush); }
            p.drawPath(s.path);
        }
    }
    return im.convertToFormat(QImage::Format_ARGB32);
}

QString toSvg(const Art& a) {
    if (a.isRaster()) return {};
    QString out;
    QXmlStreamWriter w(&out);
    w.writeStartElement("svg");
    w.writeAttribute("xmlns", "http://www.w3.org/2000/svg");
    w.writeAttribute("viewBox", QString("0 0 %1 %2").arg(a.size.width()).arg(a.size.height()));
    w.writeAttribute("width", QString::number(a.size.width()));
    w.writeAttribute("height", QString::number(a.size.height()));
    for (const auto& s : a.shapes) {
        QString d;
        for (int i = 0; i < s.path.elementCount(); ++i) {
            auto e = s.path.elementAt(i);
            if (e.type == QPainterPath::MoveToElement) d += QString("M%1 %2 ").arg(e.x, 0, 'g', 6).arg(e.y, 0, 'g', 6);
            else if (e.type == QPainterPath::LineToElement) d += QString("L%1 %2 ").arg(e.x, 0, 'g', 6).arg(e.y, 0, 'g', 6);
            else if (e.type == QPainterPath::CurveToElement) {
                auto c2 = s.path.elementAt(i + 1), p = s.path.elementAt(i + 2);
                d += QString("C%1 %2 %3 %4 %5 %6 ").arg(e.x, 0, 'g', 6).arg(e.y, 0, 'g', 6).arg(c2.x, 0, 'g', 6).arg(c2.y, 0, 'g', 6).arg(p.x, 0, 'g', 6).arg(p.y, 0, 'g', 6);
                i += 2;
            }
        }
        w.writeStartElement("path");
        w.writeAttribute("d", d.trimmed());
        if (s.fill) { w.writeAttribute("fill", s.color.name()); w.writeAttribute("stroke", "none"); }
        else {
            w.writeAttribute("fill", "none"); w.writeAttribute("stroke", s.color.name());
            w.writeAttribute("stroke-width", QString::number(s.width, 'g', 6));
            w.writeAttribute("stroke-linecap", "round"); w.writeAttribute("stroke-linejoin", "round");
        }
        w.writeEndElement();
    }
    w.writeEndElement();
    return out;
}

Art fromSvg(const QString& svg) {
    Art a;
    QXmlStreamReader r(svg);
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) continue;
        if (r.name() == u"svg") {
            a.size = QSizeF(r.attributes().value("width").toDouble(), r.attributes().value("height").toDouble());
        } else if (r.name() == u"path") {
            Shape s;
            QString d = r.attributes().value("d").toString();
            static const QRegularExpression tok("([MLCZ])|(-?[0-9.]+(?:[eE][-+]?[0-9]+)?)");
            auto it = tok.globalMatch(d);
            QChar cmd; QVector<double> nums;
            auto flush = [&] {
                if (cmd == 'M' && nums.size() >= 2) s.path.moveTo(nums[0], nums[1]);
                else if (cmd == 'L' && nums.size() >= 2) s.path.lineTo(nums[0], nums[1]);
                else if (cmd == 'C' && nums.size() >= 6) s.path.cubicTo(nums[0], nums[1], nums[2], nums[3], nums[4], nums[5]);
                else if (cmd == 'Z') s.path.closeSubpath();
                nums.clear();
            };
            while (it.hasNext()) {
                auto m = it.next();
                if (!m.captured(1).isEmpty()) { flush(); cmd = m.captured(1)[0]; if (cmd == 'Z') { flush(); cmd = QChar(); } }
                else nums << m.captured(2).toDouble();
            }
            flush();
            s.fill = r.attributes().value("fill") != u"none";
            s.color = QColor(s.fill ? r.attributes().value("fill").toString() : r.attributes().value("stroke").toString());
            s.width = r.attributes().value("stroke-width").toDouble();
            if (s.width <= 0) s.width = 1.5;
            a.shapes << s;
        }
    }
    return a;
}

Art scaled(const Art& a, double f) {
    Art o = a;
    o.size = a.size * f;
    for (auto& s : o.shapes) { s.path = QTransform::fromScale(f, f).map(s.path); s.width *= f; }
    return o;
}

} // namespace folio::sign
