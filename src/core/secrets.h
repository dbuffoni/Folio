// Secrets (private keys, passwords, API keys) in the operating system's keyring through the freedesktop Secret
// Service (GNOME Keyring, KWallet, KeePassXC). Without a keyring the value is kept in memory for the session only,
// and persistent() says so. Nothing secret ever goes to SQLite, settings or logs. No widgets.
#pragma once
#include <QByteArray>
#include <QString>
#include <optional>

namespace folio::secrets {

/// Stores `value` under (service, key). Returns true when it reached the keyring, false when it is only in memory.
bool store(const QString& service, const QString& key, const QByteArray& value);
std::optional<QByteArray> load(const QString& service, const QString& key);
void remove(const QString& service, const QString& key);
/// True when a keyring answers on the session bus (cached after the first call).
bool persistent();
/// Tests: never touch the bus.
void setMemoryOnly(bool on);

} // namespace folio::secrets
