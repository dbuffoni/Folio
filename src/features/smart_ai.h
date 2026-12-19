// Settings → AI (FR-AIF-02, 12, 13): provider presets, base URL, model, key in the keyring, test connection.
#pragma once
#include <QObject>
#include <QString>

namespace folio {
class MainWindow;
namespace fillsign {
void showAiSettings(MainWindow& w);

class AiSettingsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString testResult READ testResult NOTIFY testChanged)
    Q_PROPERTY(bool testing READ testing NOTIFY testChanged)
    Q_PROPERTY(bool testOk READ testOk NOTIFY testChanged)
    Q_PROPERTY(bool hasKey READ hasKey NOTIFY keyChanged)
public:
    explicit AiSettingsController(MainWindow* w, QObject* parent = nullptr);
    QString testResult() const { return m_result; }
    bool testing() const { return m_testing; }
    bool testOk() const { return m_ok; }
    bool hasKey() const;
    /// Tries the given settings in a worker thread. The key box may be empty: the stored key is used then.
    Q_INVOKABLE void test(const QString& baseUrl, const QString& model, const QString& key);
    Q_INVOKABLE void removeKey();
signals:
    void testChanged();
    void keyChanged();
private:
    MainWindow* m_w;
    QString m_result;
    bool m_testing = false, m_ok = false;
};
} // namespace fillsign
} // namespace folio
