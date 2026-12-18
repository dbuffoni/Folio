// Link handling (FR-VIEW-05). External links never open without a confirmation.
#pragma once
#include <QString>
#include <QUrl>
#include <functional>

namespace folio { class MainWindow; }

namespace folio::links {
/// Schemes Folio is willing to hand to the desktop. Everything else (file:, javascript:, launch actions) is refused.
bool schemeAllowed(const QUrl& u);
/// Ask "Open <host>?" and open with QDesktopServices when the user agrees. Returns true when it was opened.
bool confirmAndOpen(MainWindow* w, const QString& uri);
/// Test hooks: replace the confirmation dialog and the desktop opener. Pass empty functions to restore.
void setConfirmHook(std::function<bool(const QString& uri)> f);
void setOpenHook(std::function<void(const QUrl&)> f);
}
