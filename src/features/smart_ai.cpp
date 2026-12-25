#include "features/smart_ai.h"
#include "core/netfetch.h"
#include "core/smartfill.h"
#include "features/sign_cert.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QPointer>
#include <QThread>
#include "core/diag.h"
#include <QUrl>
#include <memory>

namespace folio::fillsign {

AiSettingsController::AiSettingsController(MainWindow* w, QObject* parent) : QObject(parent), m_w(w) { setObjectName("ai-settings"); }
bool AiSettingsController::hasKey() const { return !smartfill::loadConfig().apiKey.isEmpty(); }

void AiSettingsController::removeKey() {
    smartfill::AiConfig c = smartfill::loadConfig();
    c.apiKey.clear();
    smartfill::saveConfig(c);
    emit keyChanged();
}

void AiSettingsController::test(const QString& baseUrl, const QString& model, const QString& key) {
    smartfill::AiConfig c = smartfill::loadConfig();
    c.baseUrl = baseUrl.trimmed();
    c.model = model.trimmed();
    if (!key.isEmpty()) c.apiKey = key;
    diag::addSecret(c.apiKey);   // never in the log
    diag::log("ai-test", QStringLiteral("button pressed: url %1, model %2, key %3 (%4 characters), local %5").arg(c.baseUrl, c.model, key.isEmpty() ? QStringLiteral("from the keyring") : QStringLiteral("typed")).arg(c.apiKey.size()).arg(c.local()));
    m_ok = false;
    if (c.baseUrl.isEmpty() || c.model.isEmpty()) { m_result = tr("Enter the address and the model first."); emit testChanged(); return; }
    if (QUrl(c.baseUrl).scheme() != "https" && !c.local()) { m_result = tr("A server that is not on this computer must use https."); emit testChanged(); return; }
    if (!c.local() && c.apiKey.isEmpty()) { m_result = tr("This server needs a key."); emit testChanged(); return; }
    if (!ensureHostsApproved(*m_w, {c.endpoint()}, tr("test the connection"))) { m_result = tr("Not tested: the server was not approved."); emit testChanged(); return; }
    m_testing = true; m_result = tr("Testing…"); emit testChanged();
    auto out = std::make_shared<QString>();
    diag::log("ai-test", QStringLiteral("host approved, starting the worker thread"));
    QThread* th = QThread::create([c, out] {
        diag::log("ai-test", QStringLiteral("worker started"));
        *out = smartfill::testConnection(c);
        diag::log("ai-test", QStringLiteral("worker finished: %1").arg(out->isEmpty() ? QStringLiteral("connected") : *out));
    });
    QPointer<AiSettingsController> self(this);
    connect(th, &QThread::finished, this, [self, th, out] {
        th->deleteLater();
        diag::log("ai-test", QStringLiteral("result reached the GUI thread, settings controller %1").arg(self ? "alive" : "already destroyed"));
        if (!self) return;
        self->m_testing = false;
        self->m_ok = out->isEmpty();
        self->m_result = self->m_ok ? tr("Connected. The model answers with JSON.") : *out;
        emit self->testChanged();
    });
    th->start();
}

void showAiSettings(MainWindow& w) {
    auto* c = new AiSettingsController(&w, &w);
    const smartfill::AiConfig cfg = smartfill::loadConfig();
    const QVariantMap res = w.execDialog("app/AppAiDialog", {{"baseUrl", cfg.baseUrl}, {"model", cfg.model}, {"includeImage", cfg.includeImage}}, c);
    if (res.value("accepted").toBool()) {
        smartfill::AiConfig n = cfg;
        n.baseUrl = res.value("baseUrl").toString().trimmed();
        n.model = res.value("model").toString().trimmed();
        n.includeImage = res.value("includeImage").toBool();
        const QString key = res.value("key").toString();
        if (!key.isEmpty()) n.apiKey = key;
        smartfill::saveConfig(n);
        w.toast(n.configured() ? QObject::tr("AI settings saved.") : QObject::tr("AI settings saved, but not complete yet: Smart Fill needs a model%1.").arg(n.local() ? QString() : QObject::tr(", a key and an https address")));
    }
    QTimer::singleShot(1500, c, &QObject::deleteLater);
}

class SmartAiFeature : public Feature {
public:
    const char* id() const override { return "smart-ai"; }
    void install(MainWindow& w) override {
        auto* a = w.addCommand("ai.settings", QObject::tr("&AI settings…"), "sparkles", QKeySequence(), w.menu("tools"), false);
        a->setToolTip(QObject::tr("Choose the AI service Smart Fill uses (off until you set it up)"));
        QObject::connect(a, &QAction::triggered, &w, [&w] { showAiSettings(w); });
    }
};
FOLIO_FEATURE(SmartAiFeature)

} // namespace folio::fillsign
