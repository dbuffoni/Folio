#include "ui/singleinstance.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>

namespace folio {

static QString makeName(const QString& key) {
    const QString user = qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME", QStringLiteral("user")));
    const QByteArray h = QCryptographicHash::hash((user + QLatin1Char('|') + key).toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    return QStringLiteral("folio-") + QString::fromLatin1(h) + (key.isEmpty() ? QString() : QStringLiteral("-") + key.left(24));
}

SingleInstance::SingleInstance(const QString& key, QObject* parent) : QObject(parent), m_name(makeName(key)) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::onConnection);
}

SingleInstance::~SingleInstance() { m_server.close(); }

bool SingleInstance::listen() {
    // Qt's QLocalServer::listen() with UserAccessOption replaces an existing socket file instead of failing with
    // "address in use", so a live instance is detected by connecting first. A lock file serialises two processes
    // that start at the same moment.
    QLockFile lock(QDir::tempPath() + QLatin1Char('/') + m_name + QStringLiteral(".lock"));
    lock.setStaleLockTime(15000);
    lock.tryLock(3000);
    QLocalSocket probe;
    probe.connectToServer(m_name);
    if (probe.waitForConnected(300)) { probe.abort(); return false; }
    QLocalServer::removeServer(m_name);   // stale socket file of a crashed instance
    return m_server.listen(m_name);
}

bool SingleInstance::forward(const QStringList& files, int timeoutMs) {
    QLocalSocket s;
    s.connectToServer(m_name);
    if (!s.waitForConnected(timeoutMs)) return false;
    QJsonArray arr;
    for (const QString& f : files) arr.append(f);
    s.write(QJsonDocument(QJsonObject{{"files", arr}}).toJson(QJsonDocument::Compact) + '\n');
    if (!s.waitForBytesWritten(timeoutMs)) return false;
    // wait for the one-byte acknowledgement so the sender can exit safely
    if (!s.waitForReadyRead(timeoutMs)) return false;
    return s.readAll().startsWith("ok");
}

void SingleInstance::onConnection() {
    while (QLocalSocket* s = m_server.nextPendingConnection()) {
        connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        // The first line carries the request; cap the size. The request may already be buffered when the connection
        // is accepted (readyRead would not fire again), so the handler also runs once right away.
        auto handle = [this, s] {
            if (s->bytesAvailable() > (1 << 20)) { s->abort(); return; }
            if (!s->canReadLine() || s->property("handled").toBool()) return;
            s->setProperty("handled", true);
            const QJsonObject o = QJsonDocument::fromJson(s->readLine()).object();
            QStringList files;
            for (const QJsonValue& v : o.value("files").toArray())
                if (v.isString() && !v.toString().isEmpty()) files << v.toString();
            s->write("ok\n");
            s->flush();
            s->disconnectFromServer();
            emit openRequested(files);
        };
        connect(s, &QLocalSocket::readyRead, s, handle);
        QMetaObject::invokeMethod(s, handle, Qt::QueuedConnection);
    }
}

} // namespace folio
