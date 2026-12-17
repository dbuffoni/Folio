#include "core/view_async.h"
#include <QFileInfo>

namespace folio::view {
DocSource sourceFor(PdfDoc& doc, DocSource* cache) {
    if (cache && cache->valid() && cache->generation == doc.generation() && !(doc.isDirty() && cache->bytes.isEmpty())) return *cache;
    DocSource s;
    s.generation = doc.generation();
    s.password = doc.password();
    if (!doc.isDirty() && !doc.path().isEmpty() && QFileInfo::exists(doc.path())) s.path = doc.path();
    else {
        SaveOptions o; o.compress = false; o.garbage = false;
        s.bytes = doc.toBytes(o);
    }
    if (cache) *cache = s;
    return s;
}
}
