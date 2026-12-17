#include "features/app_settings.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace folio {
SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setObjectName("settings-dialog");
    setWindowTitle(tr("Settings"));
    auto* lay = new QVBoxLayout(this);
    auto* form = new QFormLayout;
    theme = new QComboBox; theme->setObjectName("set-theme");
    theme->addItem(tr("System"), "system"); theme->addItem(tr("Light"), "light"); theme->addItem(tr("Dark"), "dark");
    theme->setToolTip(tr("Applies immediately."));
    zoom = new QComboBox; zoom->setObjectName("set-zoom");
    zoom->addItem(tr("Fit width"), "width"); zoom->addItem(tr("Fit page"), "page"); zoom->addItem(tr("Actual size"), "actual");
    for (int pc : {50, 75, 100, 125, 150, 200}) zoom->addItem(QStringLiteral("%1%").arg(pc), QString::number(pc));
    zoom->setToolTip(tr("Used for files that have no remembered zoom."));
    units = new QComboBox; units->setObjectName("set-units");
    units->addItem(tr("Millimetres"), "mm"); units->addItem(tr("Inches"), "in"); units->addItem(tr("Points"), "pt");
    author = new QLineEdit; author->setObjectName("set-author");
    author->setToolTip(tr("Used for comments and annotations you add."));
    recovery = new QSpinBox; recovery->setObjectName("set-recovery");
    recovery->setRange(5, 600); recovery->setSuffix(tr(" s")); recovery->setSingleStep(5);
    recovery->setToolTip(tr("How often unsaved changes are written to the recovery folder."));
    form->addRow(tr("&Theme:"), theme);
    form->addRow(tr("Default &zoom:"), zoom);
    form->addRow(tr("&Units:"), units);
    form->addRow(tr("&Author name:"), author);
    form->addRow(tr("&Recovery interval:"), recovery);
    lay->addLayout(form);
    auto* note = new QLabel(tr("Folio keeps everything on this device. Unsaved changes are written to a recovery folder and offered the next time Folio starts."));
    note->setWordWrap(true);
    lay->addWidget(note);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close | QDialogButtonBox::RestoreDefaults);
    bb->button(QDialogButtonBox::RestoreDefaults)->setText(tr("Reset to defaults"));
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::accept);
    connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, &SettingsDialog::resetAll);
    reload();
    auto& s = settings::store();
    connect(theme, &QComboBox::activated, this, [this] { prefs::setTheme(theme->currentData().toString() == "light" ? prefs::Theme::Light : (theme->currentData().toString() == "dark" ? prefs::Theme::Dark : prefs::Theme::System)); });
    connect(zoom, &QComboBox::activated, this, [this, &s] { s.setValue("view/defaultZoom", zoom->currentData().toString()); s.sync(); });
    connect(units, &QComboBox::activated, this, [this, &s] { s.setValue("units", units->currentData().toString()); s.sync(); });
    connect(author, &QLineEdit::editingFinished, this, [this, &s] { if (author->text().trimmed().isEmpty()) s.remove("author"); else s.setValue("author", author->text().trimmed()); s.sync(); });
    connect(recovery, &QSpinBox::valueChanged, this, [&s](int v) { s.setValue("recovery/interval", v); s.sync(); });
}

void SettingsDialog::reload() {
    auto idx = [](QComboBox* c, const QString& data) { int i = c->findData(data); return i < 0 ? 0 : i; };
    theme->setCurrentIndex(prefs::theme() == prefs::Theme::Light ? 1 : (prefs::theme() == prefs::Theme::Dark ? 2 : 0));
    zoom->setCurrentIndex(idx(zoom, prefs::defaultZoom()));
    units->setCurrentIndex(idx(units, prefs::units()));
    author->setText(prefs::author());
    QSignalBlocker b(recovery);
    recovery->setValue(std::max(recovery->minimum(), prefs::recoveryInterval()));
}

void SettingsDialog::resetAll() {
    if (QMessageBox::question(this, tr("Reset to defaults"), tr("Reset all settings to their defaults? Your recent files are kept."), QMessageBox::Reset | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Reset) return;
    prefs::resetToDefaults();
    reload();
}

class AppSettings : public Feature {
public:
    const char* id() const override { return "app-settings"; }
    void install(MainWindow& w) override {
        prefs::applyTheme();      // stored theme at start-up
        auto* a = w.addCommand("edit.settings", QObject::tr("&Settings…"), "settings", QKeySequence(Qt::CTRL | Qt::Key_Comma), w.menu("edit"), false);
        QObject::connect(a, &QAction::triggered, &w, [&w] { SettingsDialog d(&w); d.exec(); });
    }
};
FOLIO_FEATURE(AppSettings)
} // namespace folio
