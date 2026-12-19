// Certificate signatures in the UI (FR-SIG-01..08): Sign with a certificate, Check digital signatures, Certificates.
#pragma once
#include "core/pades.h"
#include "core/sign_certs.h"
#include "ui/mainwindow.h"
#include <QObject>
#include <QVariantList>

namespace folio::fillsign {

/// Network access for timestamps, OCSP and CRL: asks once per host, no redirects, no credentials, 4 MB cap.
/// `setTransportOverride` is the test seam (no network, no questions).
void setTransportOverride(pades::Transport t);
bool ensureHostsApproved(MainWindow& w, const QStringList& urls, const QString& purpose);

class CertController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList certs READ certs NOTIFY changed)
    Q_PROPERTY(QVariantList trusted READ trusted NOTIFY changed)
    Q_PROPERTY(bool keyring READ keyring NOTIFY changed)
public:
    explicit CertController(MainWindow* w, QObject* parent = nullptr);
    QVariantList certs() const;
    QVariantList trusted() const;
    bool keyring() const;
    Q_INVOKABLE bool importCert();
    Q_INVOKABLE void removeCert(const QString& id);
    Q_INVOKABLE void untrust(const QString& fingerprint);
    Q_INVOKABLE void trustFile();
signals:
    void changed();
private:
    MainWindow* m_w;
};

class CheckController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList sigs READ sigs NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
public:
    CheckController(MainWindow* w, const QString& path, QObject* parent = nullptr);
    ~CheckController() override;
    QVariantList sigs() const { return m_rows; }
    bool busy() const { return m_busy; }
    QString fileName() const { return m_name; }
    Q_INVOKABLE void trust(int index);
    Q_INVOKABLE void untrust(int index);
    void run();
    /// Waits for the check to finish (tests).
    void wait();
signals:
    void changed();
private:
    void present();
    MainWindow* m_w;
    QString m_path, m_name;
    QVariantList m_rows;
    QVector<pades::SigInfo> m_sigs;
    bool m_busy = false;
    class QThread* m_thread = nullptr;
};

bool signWithCertificate(MainWindow& w);
void checkSignatures(MainWindow& w);
void manageCertificates(MainWindow& w);

} // namespace folio::fillsign
