// Document properties dialog (FR-VIEW-11). The dialog is qml/view/ViewPropertiesDialog.qml; the data comes from here.
#pragma once
#include "core/view_docprops.h"
#include <QObject>
#include <QVariantList>

namespace folio {
class DocumentPage;

class PropertiesController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)         // [{key, label, value}]
    Q_PROPERTY(QVariantList fonts READ fonts NOTIFY changed)       // [{name, type, embedded}]
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
public:
    explicit PropertiesController(DocumentPage* page, QObject* parent = nullptr);
    bool ready() const { return m_ready; }               // worker finished (sizes and fonts shown)
    QVariantList rows() const { return m_rows; }
    QVariantList fonts() const { return m_fonts; }
    Q_INVOKABLE QString value(const QString& key) const; // text of a row by key, e.g. "title", "pages", "size"
signals:
    void changed();
    void scanned();
private slots:
    void onProps(const folio::view::DocProps& p);
private:
    void set(const QString& key, const QString& value);
    DocumentPage* m_page;
    QVariantList m_rows, m_fonts;
    bool m_ready = false;
};
}
Q_DECLARE_METATYPE(folio::view::DocProps)
