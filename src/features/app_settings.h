// Preferences (FR-APP-10): controller behind qml/app/AppSettingsDialog.qml. Changes apply immediately and are stored in
// settings::store() through prefs::*.
#pragma once
#include <QObject>
#include <QString>

namespace folio {
class MainWindow;

class SettingsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)             // system | light | dark
    Q_PROPERTY(QString zoom READ zoom WRITE setZoom NOTIFY changed)               // width | page | actual | <percent>
    Q_PROPERTY(QString units READ units WRITE setUnits NOTIFY changed)           // mm | in | pt
    Q_PROPERTY(QString author READ author WRITE setAuthor NOTIFY changed)
    Q_PROPERTY(int recovery READ recovery WRITE setRecovery NOTIFY changed)       // seconds
    Q_PROPERTY(int reading READ reading WRITE setReading NOTIFY changed)         // 0 normal, 1 dark, 2 sepia, 3 high contrast
public:
    explicit SettingsController(MainWindow* w, QObject* parent = nullptr);
    QString theme() const;
    QString zoom() const;
    QString units() const;
    QString author() const;
    int recovery() const;
    int reading() const;
    void setTheme(const QString& t);
    void setZoom(const QString& z);
    void setUnits(const QString& u);
    void setAuthor(const QString& a);
    void setRecovery(int s);
    void setReading(int m);
    /// Asks for confirmation, then removes every stored preference (recent files are kept).
    Q_INVOKABLE bool resetToDefaults();
signals:
    void changed();
private:
    void applyReading(int m);
    MainWindow* m_win;
};

namespace settingsui { void show(MainWindow& w); }
}
