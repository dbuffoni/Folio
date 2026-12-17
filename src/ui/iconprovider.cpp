#include "ui/iconprovider.h"
#include <QColor>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QUrl>
#include <QUrlQuery>

namespace folio {
QImage IconProvider::requestImage(const QString& id, QSize* size, const QSize& requested) {
    const QUrl u(QStringLiteral("x:") + id);
    QString name = id.section('?', 0, 0);
    QString color = QUrlQuery(id.section('?', 1)).queryItemValue(QStringLiteral("color"));
    if (color.isEmpty()) color = QStringLiteral("#000000");
    else color = QUrl::fromPercentEncoding(color.toUtf8());
    const QString stroke = QUrlQuery(id.section('?', 1)).queryItemValue(QStringLiteral("sw"));
    QFile f(QStringLiteral(":/icons/%1.svg").arg(name));
    QSize s = requested.isValid() && !requested.isEmpty() ? requested : QSize(24, 24);
    QImage img(s, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    if (size) *size = s;
    if (!f.open(QIODevice::ReadOnly)) return img;
    QString svg = QString::fromUtf8(f.readAll());
    svg.replace(QStringLiteral("currentColor"), QColor(color).name());
    svg.replace(QStringLiteral("stroke-width=\"2\""), QStringLiteral("stroke-width=\"%1\"").arg(stroke.isEmpty() ? QStringLiteral("1.75") : stroke));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QSvgRenderer(svg.toUtf8()).render(&p, QRectF(QPointF(0, 0), QSizeF(s)));
    return img;
}
}
