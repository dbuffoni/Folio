#pragma once
#include "core/edit_outline.h"
#include "features/edit_ui.h"
#include <QTreeWidget>
namespace folio::edit {
/// Bookmark editor (sidebar tab). Rebuilds from the document on change.
class BookmarkPane : public QWidget {
    Q_OBJECT
public:
    explicit BookmarkPane(DocumentPage* p);
    QTreeWidget* tree() const { return m_tree; }
    void reload();
    void addAtCurrentPage();
    void renameCurrent();
    void deleteCurrent();
    void indent(bool in);
    void moveCurrent(int delta);
    int count() const;
private:
    Path currentPath() const;
    void selectPath(const Path& p);
    bool m_saving = false;
    void save(const QString& label);
    QTreeWidget* m_tree;
    DocumentPage* m_page;
};
}
