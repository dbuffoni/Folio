#include "ui/icons.h"
#include <QApplication>
#include <QCache>
#include <QFile>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>

namespace folio::icons {
namespace {
class SvgEngine : public QIconEngine {
public:
    explicit SvgEngine(QString n) : m_name(std::move(n)) {
        QFile f(QStringLiteral(":/icons/%1.svg").arg(m_name));
        if (f.open(QIODevice::ReadOnly)) m_svg = QString::fromUtf8(f.readAll());
    }
    QIconEngine* clone() const override { return new SvgEngine(m_name); }
    void paint(QPainter* p, const QRect& r, QIcon::Mode mode, QIcon::State) override {
        if (m_svg.isEmpty()) return;
        const QPalette pal = QApplication::palette();
        QColor c = pal.color(QPalette::Active, QPalette::WindowText);
        if (mode == QIcon::Disabled) c = pal.color(QPalette::Disabled, QPalette::WindowText);
        else if (mode == QIcon::Selected) c = pal.color(QPalette::Active, QPalette::HighlightedText);
        QString svg = m_svg;
        svg.replace(QStringLiteral("currentColor"), c.name());
        svg.replace(QStringLiteral("stroke-width=\"2\""), QStringLiteral("stroke-width=\"1.75\""));   // lighter strokes read as modern at 18 px
        QSvgRenderer rd(svg.toUtf8());
        rd.render(p, QRectF(r));
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        paint(&p, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }
    bool isNull() const { return m_svg.isEmpty(); }
private:
    QString m_name, m_svg;
};
} // namespace

QIcon get(const QString& name) {
    static QHash<QString, QIcon> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return *it;
    auto* e = new SvgEngine(name);
    QIcon ic = e->isNull() ? QIcon() : QIcon(e);
    if (e->isNull()) delete e;
    cache.insert(name, ic);
    return ic;
}
} // namespace folio::icons
