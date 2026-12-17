// Tiny helpers for background work and for opening a private copy of a document in a worker (no QtConcurrent dependency).
#pragma once
#include "core/pdfdoc.h"
#include <QByteArray>
#include <QRunnable>
#include <QString>
#include <QThreadPool>
#include <functional>
#include <memory>

namespace folio::view {
/// Run `f` on the shared pool.
inline void runAsync(std::function<void()> f, int priority = 0) {
    QThreadPool::globalInstance()->start(QRunnable::create(std::move(f)), priority);
}

/// Everything a worker needs to open its own copy of a document: the file when it is unmodified, otherwise a snapshot.
/// Take it on the GUI thread (cheap for clean documents), use it from any thread.
struct DocSource {
    QString path;
    QByteArray bytes;
    QString password;
    quint64 generation = 0;
    bool valid() const { return !path.isEmpty() || !bytes.isEmpty(); }
    /// Open a private PdfDoc. Caller owns it; it must be used by one thread.
    PdfDoc* open(QString* error = nullptr) const {
        if (!bytes.isEmpty()) return PdfDoc::openData(bytes, password, error);
        return PdfDoc::open(path, password, error);
    }
};
/// `cache` lets the caller reuse a snapshot while the document generation is unchanged.
DocSource sourceFor(PdfDoc& doc, DocSource* cache = nullptr);
}
