// Single-instance support: the first Folio process listens on a per-user local socket; later launches forward
// their file arguments to it and exit. Used by main.cpp and tested in tests/gui/test_quality_instance.cpp.
#pragma once
#include <QLocalServer>
#include <QObject>
#include <QStringList>

namespace folio {

class SingleInstance : public QObject {
    Q_OBJECT
public:
    /// `key` distinguishes independent instance groups (tests use a unique key); the default is per user.
    explicit SingleInstance(const QString& key = {}, QObject* parent = nullptr);
    ~SingleInstance() override;

    /// Try to become the primary instance. Returns true when this process now listens.
    /// Returns false when another instance already runs (and answers).
    bool listen();
    /// Send the file list to the running instance (empty list = just raise it). True when it acknowledged.
    bool forward(const QStringList& files, int timeoutMs = 1500);

    QString serverName() const { return m_name; }

signals:
    /// Files requested by a later launch (absolute paths). Emitted on the GUI thread.
    void openRequested(const QStringList& files);

private:
    void onConnection();
    QString m_name;
    QLocalServer m_server;
};

} // namespace folio
