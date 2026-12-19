// The only place Folio talks to a server (timestamps, OCSP, CRL, AI): blocking HTTP for worker threads. Only origins
// (scheme://host:port) the user approved are contacted; no redirects, no cookies, 4 MB answer cap, 20 s timeout.
// No widgets: asking the user is the caller's job (features/net_approval.h).
#pragma once
#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <functional>

namespace folio::net {

struct Request {
    QString url;
    QByteArray body;                         // empty = GET
    QString contentType;
    QList<QPair<QByteArray, QByteArray>> headers;
    int timeoutMs = 20000;
};
struct Response { QByteArray body; int status = 0; QString error; bool ok() const { return error.isEmpty() && status / 100 == 2; } };

/// "https://host:443" in lower case (default ports made explicit); empty for a non-http(s) address.
QString originOf(const QString& url);
bool isLoopback(const QString& url);

QStringList approvedOrigins();
bool isApproved(const QString& url);
void approve(const QString& url);

/// Blocking; call from a worker thread. An unapproved origin is refused without any traffic.
Response fetch(const Request& r);

/// Test seam: answers every request without a network and without approvals.
void setOverride(std::function<Response(const Request&)> f);
bool hasOverride();

} // namespace folio::net
