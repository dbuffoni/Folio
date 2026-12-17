// Bundled Lucide icons (ISC licence), recoloured from the live palette so they follow the system light/dark theme.
#pragma once
#include <QIcon>
#include <QString>
namespace folio::icons {
/// `name` is a Lucide icon name without extension, e.g. "save", "rotate-cw". Unknown names give a null icon.
QIcon get(const QString& name);
}
