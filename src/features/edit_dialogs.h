// Controllers behind the Find & replace / Watermark / Header-footer dialogs (qml/edit/Edit*Dialog.qml).
#pragma once
#include "core/edit_text.h"
#include "ui/mainwindow.h"
#include <QAbstractListModel>

namespace folio::edit {

/// Preview list of "find and replace in document": runs the search on a worker thread, rows can be unchecked.
class ReplaceModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(int checkedCount READ checkedCount NOTIFY changed)
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
public:
    enum Role { PageRole = Qt::UserRole + 1, BeforeRole, AfterRole, FontRole, CheckedRole };
    explicit ReplaceModel(PdfDoc* doc, QObject* parent = nullptr);
    int rowCount(const QModelIndex& = {}) const override { return m_hits.size(); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    int checkedCount() const;
    Q_INVOKABLE void preview(const QString& find, const QString& with, bool matchCase, bool wholeWords);
    Q_INVOKABLE void reset();                              // the query changed: drop the preview
    Q_INVOKABLE void setChecked(int row, bool on);
    Q_INVOKABLE void setAllChecked(bool on);
    /// Apply with the checked rows. Without a (matching) preview the search runs now. Returns the number replaced.
    int apply(const QString& find, const QString& with, bool matchCase, bool wholeWords);
signals:
    void changed();
private:
    PdfDoc* m_doc;
    QVector<ReplaceHit> m_hits;
    QVector<bool> m_checked;
    QString m_status, m_qFind, m_qWith;
    bool m_qCase = false, m_qWhole = false, m_valid = false, m_busy = false;
    int m_serial = 0;
};

/// File picking for dialogs that have a "Browse…" button.
class EditDialogHelper : public QObject {
    Q_OBJECT
public:
    explicit EditDialogHelper(MainWindow* w) : QObject(w), m_win(w) {}
    Q_INVOKABLE QString pickImage();
private:
    MainWindow* m_win;
};

/// "1-3, 5" -> zero-based page numbers (clamped to `count`); empty text = all pages (empty list).
QList<int> parsePages(const QString& s, int count);

} // namespace folio::edit
