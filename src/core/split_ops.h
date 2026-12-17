// Split a document into several files (FR-MRG-04..06): planning, naming, execution in a worker.
#pragma once
#include <QByteArray>
#include <QDir>
#include <QList>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

namespace folio::split {

enum class Mode { Ranges, EveryN, Single };
struct Part {
    int n = 0;              // 1-based position among the output files
    QList<int> pages;       // 0-based source pages
    int from = 0, to = 0;   // 1-based first / last page (names and preview)
};
enum class Conflict { Ask, Overwrite, AutoNumber };
struct PlannedFile {
    Part part;
    QString name;           // file name with .pdf
    bool conflict = false;  // already exists in the folder (only set for Ask / Overwrite)
};

inline const char* kDefaultTemplate = "{name}_{n}";

/// Which pages go to which file. For Mode::Ranges, `ranges` has one expression per output file (blank rows ignored).
bool planParts(int pageCount, Mode mode, const QStringList& ranges, int everyN, QList<Part>* out, QString* error = nullptr);
/// {name} {n} {from} {to}; {n} is zero-padded to the width of the file count. Illegal characters become "_".
bool expandTemplate(const QString& tmpl, const QString& baseName, const Part& part, int total, QString* name, QString* error = nullptr);
/// Names for every part. AutoNumber appends " (2)", " (3)" until free; Ask/Overwrite keep the name and flag conflicts.
bool planFiles(const QList<Part>& parts, const QString& tmpl, const QString& sourceBaseName, const QDir& folder, Conflict policy,
               QList<PlannedFile>* out, QString* error = nullptr);

struct Result {
    QStringList written, skipped;
    QString error;
    bool cancelled = false;
};
/// Write each file. Files flagged `conflict` are written only if `overwrite` is true, otherwise skipped.
Result execute(const QByteArray& sourceData, const QString& password, const QList<PlannedFile>& files, const QDir& folder, bool overwrite,
               const std::atomic<bool>* cancel = nullptr, const std::function<void(int, int)>& progress = {});

} // namespace folio::split
