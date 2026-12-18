#include "features/organise_thumbs.h"
#include <QMutex>
#include <QQuickTextureFactory>
#include <QRunnable>
#include <QHash>
#include <atomic>

namespace folio {
namespace {
QMutex g_mutex;
QHash<int, std::shared_ptr<ThumbRegistry::Entry>> g_entries;
std::atomic<int> g_next{1};

struct Parsed { int doc = 0, page = 0; };
bool parse(const QString& id, Parsed* out) {
    const QStringList p = id.split(QLatin1Char('/'));
    if (p.size() < 2) return false;
    bool a = false, b = false;
    out->doc = p[0].toInt(&a);
    out->page = p[1].toInt(&b);
    return a && b;
}

class Job : public QObject, public QRunnable {
    Q_OBJECT
public:
    Job(QString id, int side) : m_id(std::move(id)), m_side(side) { setAutoDelete(true); }
    void run() override { emit done(ThumbProvider::render(m_id, m_side)); }
signals:
    void done(const QImage& img);
private:
    QString m_id;
    int m_side;
};

class Response : public QQuickImageResponse {
    Q_OBJECT
public:
    QQuickTextureFactory* textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_img); }
public slots:
    void handle(const QImage& img) { m_img = img; emit finished(); }
private:
    QImage m_img;
};
} // namespace

int ThumbRegistry::add(PdfDoc* doc) {
    auto e = std::make_shared<Entry>();
    e->doc = doc;
    const int id = g_next++;
    QMutexLocker l(&g_mutex);
    g_entries.insert(id, e);
    return id;
}
void ThumbRegistry::remove(int id) {
    std::shared_ptr<Entry> e;
    {
        QMutexLocker l(&g_mutex);
        e = g_entries.take(id);
    }
    if (!e) return;
    QWriteLocker w(&e->lock);       // waits for renders in flight
    e->doc = nullptr;
}
std::shared_ptr<ThumbRegistry::Entry> ThumbRegistry::get(int id) {
    QMutexLocker l(&g_mutex);
    return g_entries.value(id);
}

ThumbProvider::ThumbProvider() { m_pool.setMaxThreadCount(2); }
ThumbProvider::~ThumbProvider() { m_pool.clear(); m_pool.waitForDone(); }

QImage ThumbProvider::render(const QString& id, int side) {
    Parsed p;
    if (!parse(id, &p)) return {};
    auto e = ThumbRegistry::get(p.doc);
    if (!e) return {};
    QReadLocker rl(&e->lock);
    if (!e->doc) return {};
    try {
        if (p.page < 0 || p.page >= e->doc->pageCount()) return {};
        return e->doc->thumbnail(p.page, std::clamp(side, 16, 2048));
    } catch (...) { return {}; }
}

QQuickImageResponse* ThumbProvider::requestImageResponse(const QString& id, const QSize& requestedSize) {
    auto* r = new Response;
    const int side = requestedSize.isValid() ? std::max(requestedSize.width(), requestedSize.height()) : 256;
    auto* j = new Job(id, side);
    connect(j, &Job::done, r, &Response::handle, Qt::QueuedConnection);
    m_pool.start(j);
    return r;
}

} // namespace folio
#include "organise_thumbs.moc"
