// Diagnostics (card 321): a log file for support, with secrets removed, and a crash report written by a signal handler.
// Files live in <dataDir>/logs: folio.log (+ folio.log.1 from the previous run) and crash-<time>.log.
#pragma once
#include <QString>

namespace folio::diag {
/// Folder holding folio.log and the crash reports.
QString logDir();
/// Installs the Qt message handler (file + the previous handler, usually stderr) and the crash handler. Call once, early.
void init(const QString& appVersion);
/// One line in the log for a topic, e.g. log("ai", "key from keyring: yes").
void log(const char* topic, const QString& line);
/// Any text that must never reach the log (an API key): replaced by *** in every later line. Short values are ignored.
void addSecret(const QString& s);
/// Removes the registered secrets and anything shaped like a key or a bearer token.
QString redact(QString s);
/// Environment facts that explain TLS problems (backend, OpenSSL version, plugin folders).
QString tlsReport();
/// Name of the newest crash report, empty when there is none.
QString latestCrashReport();
} // namespace folio::diag
