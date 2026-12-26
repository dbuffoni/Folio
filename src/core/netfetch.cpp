#include "core/netfetch.h"
#include "core/diag.h"
#include "ui/settings.h"
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSslError>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace folio::net {

namespace {
QMutex g_mutex;
std::function<Response(const Request&)> g_override;
const qint64 kMaxBody = 4 * 1024 * 1024;
}

QString originOf(const QString& url) {
    const QUrl u(url);
    const QString s = u.scheme().toLower();
    if ((s != "http" && s != "https") || u.host().isEmpty()) return {};
    return QStringLiteral("%1://%2:%3").arg(s, u.host().toLower()).arg(u.port(s == "https" ? 443 : 80));
}

bool isLoopback(const QString& url) {
    const QString h = QUrl(url).host().toLower();
    return h == "localhost" || h == "127.0.0.1" || h == "::1" || h == "[::1]";
}

QStringList approvedOrigins() { return settings::store().value("net/approvedOrigins").toStringList(); }
bool isApproved(const QString& url) { const QString o = originOf(url); return !o.isEmpty() && (isLoopback(url) || approvedOrigins().contains(o)); }   // data sent to this computer needs no question
void approve(const QString& url) {
    const QString o = originOf(url);
    if (o.isEmpty()) return;
    QStringList l = approvedOrigins();
    if (l.contains(o)) return;
    l << o;
    settings::store().setValue("net/approvedOrigins", l);
    settings::store().sync();
}

void setOverride(std::function<Response(const Request&)> f) { QMutexLocker l(&g_mutex); g_override = std::move(f); }
bool hasOverride() { QMutexLocker l(&g_mutex); return bool(g_override); }

Response fetch(const Request& r) {
    {
        QMutexLocker l(&g_mutex);
        if (g_override) return g_override(r);
    }
    Response out;
    const QString origin = originOf(r.url);
    if (origin.isEmpty()) { out.error = QObject::tr("Not a web address: %1").arg(r.url); return out; }
    if (!isApproved(r.url)) { out.error = QObject::tr("%1 was not approved.").arg(origin); return out; }
    QNetworkAccessManager nam;
    QNetworkRequest req{QUrl(r.url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Folio"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setTransferTimeout(r.timeoutMs);
    if (!r.body.isEmpty()) req.setHeader(QNetworkRequest::ContentTypeHeader, r.contentType);
    for (const auto& h : r.headers) req.setRawHeader(h.first, h.second);
    QElapsedTimer clock; clock.start();
    const QUrl url(r.url);
    diag::log("net", QStringLiteral("%1 %2://%3%4 (%5 bytes, timeout %6 ms) %7").arg(r.body.isEmpty() ? "GET" : "POST", url.scheme(), url.host(), url.path()).arg(r.body.size()).arg(r.timeoutMs).arg(diag::tlsReport()));
    QNetworkReply* rep = r.body.isEmpty() ? nam.get(req) : nam.post(req, r.body);
    QObject::connect(rep, &QNetworkReply::sslErrors, rep, [](const QList<QSslError>& errs) { for (const auto& e : errs) diag::log("net", QStringLiteral("TLS error: %1").arg(e.errorString())); });
    QObject::connect(rep, &QNetworkReply::encrypted, rep, [] { diag::log("net", QStringLiteral("TLS handshake done")); });
    QEventLoop loop;
    QObject::connect(rep, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(rep, &QNetworkReply::downloadProgress, rep, [rep](qint64 got, qint64) { if (got > kMaxBody) rep->abort(); });
    loop.exec();
    out.status = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    out.body = rep->readAll();
    if (rep->error() != QNetworkReply::NoError && out.status == 0) out.error = rep->errorString();
    else if (out.status / 100 != 2) out.error = QObject::tr("The server answered %1.").arg(out.status);
    diag::log("net", QStringLiteral("reply status %1, %2 bytes, %3 ms, qt error %4 (%5)").arg(out.status).arg(out.body.size()).arg(clock.elapsed()).arg(int(rep->error())).arg(rep->errorString()));
    rep->deleteLater();
    return out;
}

} // namespace folio::net
