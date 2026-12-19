// Signature library import/export (FR-STM-11): signatures, initials and custom stamps as one JSON file, for moving to
// another machine. Import merges: entries already in the library (same kind, name and image) are skipped.
#pragma once
#include "core/sign_db.h"

namespace folio::sign {

struct LibraryCounts { int signatures = 0, stamps = 0, skipped = 0; };

/// Writes the whole library to `path`. Returns false (and sets `err`) when the file cannot be written.
bool exportLibrary(Db& db, const QString& path, QString* err = nullptr);
/// Merges the library file into `db`. Returns false (and sets `err`) when the file is not a Folio signature library.
bool importLibrary(Db& db, const QString& path, LibraryCounts* counts = nullptr, QString* err = nullptr);

}
