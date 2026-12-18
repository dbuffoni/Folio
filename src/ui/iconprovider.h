// image://icon/<lucide-name>?color=%23rrggbb — Lucide SVGs from the resource file, recoloured and rasterised at the
// requested size (QML: `Image { source: "image://icon/eye?color=" + ... }`; use the Icon component instead).
#pragma once
#include <QQuickImageProvider>

namespace folio {
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override;
};
}
