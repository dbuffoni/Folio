// Document properties dialog (FR-VIEW-11).
#pragma once
#include "core/view_docprops.h"
#include <QDialog>

class QFormLayout;
class QLabel;
class QTreeWidget;

namespace folio {
class DocumentPage;

class PropertiesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PropertiesDialog(DocumentPage* page, QWidget* parent = nullptr);
    bool ready() const { return m_ready; }             // worker finished (sizes and fonts shown)
    QString value(const QString& field) const;         // text of a form row by object name, e.g. "title", "pages", "size"
    QTreeWidget* fontTree() const { return m_fonts; }
signals:
    void scanned();
private slots:
    void onProps(const folio::view::DocProps& p);
private:
    QLabel* row(const QString& key, const QString& label);
    DocumentPage* m_page;
    QFormLayout* m_form;
    QTreeWidget* m_fonts;
    QMap<QString, QLabel*> m_rows;
    bool m_ready = false;
};
}
Q_DECLARE_METATYPE(folio::view::DocProps)
