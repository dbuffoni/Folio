// Bookmark (outline) model and writer (FR-EDT-11, FR-EDT-27). No widgets.
#pragma once
#include "core/pdfdoc.h"
#include <QList>
#include <QVector>

namespace folio::edit {

struct BNode {
    QString title;
    int page = -1;               // target page (0-based) or -1
    double x = 0, y = 0;         // target position, page space (top-left origin); only used when setTarget
    QString uri;                 // external link
    bool open = false;
    bool targetRemoved = false;  // internal target no longer exists (deleted page)
    int objNum = 0;              // original PDF object (0 = new)
    bool titleChanged = false;   // renamed by the user
    bool targetChanged = false;  // target set by the user (new nodes always write their target)
    QVector<BNode> kids;
};
using Path = QList<int>;

QVector<BNode> loadOutline(PdfDoc& d);
/// Rewrite /Outlines from the tree. Untouched entries keep their original dictionary (action, colour, flags, open state).
/// One undo step.
void saveOutline(PdfDoc& d, const QVector<BNode>& tree, const QString& label = {});

// ---- tree operations (pure; return false when not possible)
BNode* nodeAt(QVector<BNode>& t, const Path& p);
Path addNode(QVector<BNode>& t, const Path& after, const QString& title, int page, double x = 0, double y = 0);   // sibling after `after` (or at the end)
bool removeNode(QVector<BNode>& t, const Path& p);
bool indentNode(QVector<BNode>& t, Path& p);       // Tab: becomes last child of the previous sibling
bool outdentNode(QVector<BNode>& t, Path& p);      // Shift+Tab: becomes sibling after its parent
bool moveNode(QVector<BNode>& t, Path& p, int delta);   // Alt+Up/Down among siblings
bool moveNodeTo(QVector<BNode>& t, const Path& from, const Path& parent, int index, Path* result = nullptr);   // drag and drop
int countAll(const QVector<BNode>& t);

} // namespace folio::edit
