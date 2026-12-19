#include "core/secrets.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QEventLoop>
#include <QMap>
#include <QMutex>
#include <QTimer>

namespace folio::secrets {

namespace {
struct Secret { QDBusObjectPath session; QByteArray params, value; QString contentType; };
QDBusArgument& operator<<(QDBusArgument& a, const Secret& s) { a.beginStructure(); a << s.session << s.params << s.value << s.contentType; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, Secret& s) { a.beginStructure(); a >> s.session >> s.params >> s.value >> s.contentType; a.endStructure(); return a; }

QMutex g_mutex;
QMap<QString, QByteArray> g_memory;
bool g_memoryOnly = false;

const char* kSvc = "org.freedesktop.secrets";
const char* kSvcPath = "/org/freedesktop/secrets";
const int kTimeout = 8000;

QString memKey(const QString& s, const QString& k) { return s + '\n' + k; }

void registerTypes() {
    static bool done = false;
    if (done) return;
    done = true;
    qDBusRegisterMetaType<Secret>();
    qDBusRegisterMetaType<QMap<QString, QString>>();
}

QDBusMessage call(const QString& path, const char* iface, const QString& method, const QVariantList& args = {}) {
    QDBusMessage m = QDBusMessage::createMethodCall(kSvc, path, iface, method);
    m.setArguments(args);
    return QDBusConnection::sessionBus().call(m, QDBus::Block, kTimeout);
}

/// Waits for a keyring prompt (unlock dialog) to finish. Returns the "result" variant, or invalid on dismissal.
QVariant runPrompt(const QString& promptPath) {
    if (promptPath.isEmpty() || promptPath == "/") return QVariant(true);
    QEventLoop loop;
    QVariant result;
    bool dismissed = true;
    struct Rx : QObject {
        QEventLoop* loop; QVariant* result; bool* dismissed;
        void completed(bool d, const QDBusVariant& r) { *dismissed = d; *result = r.variant(); loop->quit(); }
    } rx;
    rx.loop = &loop; rx.result = &result; rx.dismissed = &dismissed;
    QDBusConnection::sessionBus().connect(kSvc, promptPath, "org.freedesktop.Secret.Prompt", "Completed", &rx, SLOT(completed(bool, QDBusVariant)));
    call(promptPath, "org.freedesktop.Secret.Prompt", "Prompt", {QString()});
    QTimer::singleShot(120000, &loop, &QEventLoop::quit);
    loop.exec();
    QDBusConnection::sessionBus().disconnect(kSvc, promptPath, "org.freedesktop.Secret.Prompt", "Completed", &rx, SLOT(completed(bool, QDBusVariant)));
    return dismissed ? QVariant() : (result.isValid() ? result : QVariant(true));
}

QString openSession() {
    QDBusMessage r = call(kSvcPath, "org.freedesktop.Secret.Service", "OpenSession", {QStringLiteral("plain"), QVariant::fromValue(QDBusVariant(QString()))});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2) return {};
    return r.arguments().at(1).value<QDBusObjectPath>().path();
}

QMap<QString, QString> attrs(const QString& s, const QString& k) { return {{"application", "folio"}, {"service", s}, {"key", k}}; }

QStringList search(const QString& s, const QString& k, bool unlock) {
    QDBusMessage r = call(kSvcPath, "org.freedesktop.Secret.Service", "SearchItems", {QVariant::fromValue(attrs(s, k))});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2) return {};
    QStringList open, locked;
    for (const auto& p : qdbus_cast<QList<QDBusObjectPath>>(r.arguments().at(0))) open << p.path();
    for (const auto& p : qdbus_cast<QList<QDBusObjectPath>>(r.arguments().at(1))) locked << p.path();
    if (!locked.isEmpty() && unlock) {
        QList<QDBusObjectPath> objs;
        for (const auto& l : locked) objs << QDBusObjectPath(l);
        QDBusMessage u = call(kSvcPath, "org.freedesktop.Secret.Service", "Unlock", {QVariant::fromValue(objs)});
        if (u.type() == QDBusMessage::ReplyMessage && u.arguments().size() >= 2) {
            runPrompt(u.arguments().at(1).value<QDBusObjectPath>().path());
            for (const auto& l : locked) open << l;
        }
    }
    return open;
}

bool bus() {
    if (g_memoryOnly) return false;
    auto* i = QDBusConnection::sessionBus().interface();
    if (!i || !QDBusConnection::sessionBus().isConnected()) return false;
    if (i->isServiceRegistered(kSvc)) return true;
    // activatable service (GNOME Keyring starts on demand)
    auto r = i->startService(kSvc);
    return r.isValid();
}

bool keyringStore(const QString& s, const QString& k, const QByteArray& v) {
    if (!bus()) return false;
    registerTypes();
    const QString session = openSession();
    if (session.isEmpty()) return false;
    QDBusMessage al = call(kSvcPath, "org.freedesktop.Secret.Service", "ReadAlias", {QStringLiteral("default")});
    if (al.type() != QDBusMessage::ReplyMessage) return false;
    QString coll = al.arguments().at(0).value<QDBusObjectPath>().path();
    if (coll.isEmpty() || coll == "/") return false;
    QVariantMap props;
    props["org.freedesktop.Secret.Item.Label"] = QStringLiteral("Folio: %1 %2").arg(s, k);
    props["org.freedesktop.Secret.Item.Attributes"] = QVariant::fromValue(attrs(s, k));
    Secret sec{QDBusObjectPath(session), {}, v, QStringLiteral("application/octet-stream")};
    QDBusMessage r = call(coll, "org.freedesktop.Secret.Collection", "CreateItem", {props, QVariant::fromValue(sec), true});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2) return false;
    const QString prompt = r.arguments().at(1).value<QDBusObjectPath>().path();
    if (prompt != "/") return runPrompt(prompt).isValid();
    return true;
}

std::optional<QByteArray> keyringLoad(const QString& s, const QString& k) {
    if (!bus()) return std::nullopt;
    registerTypes();
    const QStringList items = search(s, k, true);
    if (items.isEmpty()) return std::nullopt;
    const QString session = openSession();
    if (session.isEmpty()) return std::nullopt;
    QDBusMessage r = call(items.first(), "org.freedesktop.Secret.Item", "GetSecret", {QVariant::fromValue(QDBusObjectPath(session))});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return std::nullopt;
    Secret sec = qdbus_cast<Secret>(r.arguments().at(0));
    return sec.value;
}

void keyringRemove(const QString& s, const QString& k) {
    if (!bus()) return;
    registerTypes();
    for (const QString& it : search(s, k, true)) {
        QDBusMessage r = call(it, "org.freedesktop.Secret.Item", "Delete");
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) runPrompt(r.arguments().at(0).value<QDBusObjectPath>().path());
    }
}
} // namespace

void setMemoryOnly(bool on) { QMutexLocker l(&g_mutex); g_memoryOnly = on; if (on) g_memory.clear(); }

bool persistent() { QMutexLocker l(&g_mutex); return bus(); }

bool store(const QString& service, const QString& key, const QByteArray& value) {
    QMutexLocker l(&g_mutex);
    if (keyringStore(service, key, value)) { g_memory.remove(memKey(service, key)); return true; }
    g_memory[memKey(service, key)] = value;
    return false;
}

std::optional<QByteArray> load(const QString& service, const QString& key) {
    QMutexLocker l(&g_mutex);
    auto m = g_memory.constFind(memKey(service, key));
    if (m != g_memory.constEnd()) return *m;
    return keyringLoad(service, key);
}

void remove(const QString& service, const QString& key) {
    QMutexLocker l(&g_mutex);
    g_memory.remove(memKey(service, key));
    keyringRemove(service, key);
}

} // namespace folio::secrets
