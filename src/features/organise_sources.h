// image://orgsrc/<key>: first-page pictures of the files in the merge dialog.
#pragma once
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

namespace folio {
class SourceThumbs : public QQuickImageProvider {
public:
    SourceThumbs() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString& id, QSize* size, const QSize&) override {
        QMutexLocker l(&mutex());
        QImage img = images().value(id);
        if (size) *size = img.size();
        return img;
    }
    static QString newGroup() { static int n = 0; return QString::number(++n); }
    static QString put(const QString& group, const QImage& img) {
        static int n = 0;
        QMutexLocker l(&mutex());
        const QString key = group + QLatin1Char('-') + QString::number(++n);
        images().insert(key, img);
        return key;
    }
    static void remove(const QString& key) { QMutexLocker l(&mutex()); images().remove(key); }
    static void dropGroup(const QString& group) {
        QMutexLocker l(&mutex());
        for (auto it = images().begin(); it != images().end();) it = it.key().startsWith(group + QLatin1Char('-')) ? images().erase(it) : std::next(it);
    }
private:
    static QMutex& mutex() { static QMutex m; return m; }
    static QHash<QString, QImage>& images() { static QHash<QString, QImage> h; return h; }
};
} // namespace folio
