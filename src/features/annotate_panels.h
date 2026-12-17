// Inspector pane, Annotations sidebar list and the floating text-selection mini toolbar.
#pragma once
#include "features/annotate_ctrl.h"
#include "features/annotate_tools.h"
#include <QFrame>
#include <QMap>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSlider;
class QSpinBox;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace folio::annot {

QIcon swatch(const QColor& c, int size = 16);
/// Apply a colour to the selection, or to the defaults of the active tool when nothing is selected.
void applyColour(AnnotController* c, AnnotTool* t, const QColor& col);
QString typeLabel(Type t);

class InspectorPane : public QWidget {
    Q_OBJECT
public:
    InspectorPane(AnnotController* c, AnnotTool* t, QWidget* parent = nullptr);
    void refresh();
private:
    void queue(const QString& key, std::function<void(Spec&)> fn, std::function<void(StyleState&)> defaults);
    void flush();
    QToolButton* colourButton(const QString& tip);
    AnnotController* m_c;
    AnnotTool* m_t;
    QTimer m_timer;
    QMap<QString, std::function<void(Spec&)>> m_pending;
    QMap<QString, std::function<void(StyleState&)>> m_pendingDef;
    QLabel *m_title, *m_info;
    QWidget *m_colourRow, *m_fillRow, *m_widthRow, *m_opacityRow, *m_dashRow, *m_fontBox, *m_textBox, *m_linkBox;
    QVector<QToolButton*> m_swatches;
    QToolButton *m_custom, *m_fillBtn, *m_bold, *m_italic, *m_alignBtn[3];
    QCheckBox *m_fillOn, *m_border;
    QDoubleSpinBox *m_width, *m_size;
    QSlider* m_opacity;
    QLabel* m_opacityLbl;
    QComboBox *m_dash, *m_family;
    QPlainTextEdit* m_text;
    QLineEdit* m_uri;
    QSpinBox* m_destPage;
    QComboBox* m_linkKind;
    bool m_refreshing = false;
    QVector<Spec> m_cur;
};

class AnnotListPane : public QWidget {
    Q_OBJECT
public:
    AnnotListPane(AnnotController* c, QWidget* parent = nullptr);
    int rowCount() const;                          // rows currently visible
    int totalCount() const { return m_all.size(); }
    bool scanning() const { return m_scanning; }
    void rescanNow();
    QTreeWidget* tree() const { return m_tree; }
    void setFilters(const QString& typeKey, const QString& author, int page);   // page 0 = all (1-based)
    void deleteListed();
    QStringList cmdKeys() const;
private:
    void scheduleScan();
    void scanStep();
    void rebuild();
    void applyFilter();
    void onTreeSelection();
    AnnotController* m_c;
    QTreeWidget* m_tree;
    QComboBox *m_type, *m_author;
    QSpinBox* m_page;
    QLabel* m_status;
    QTimer m_scanTimer, m_debounce;
    QVector<Spec> m_all, m_acc;
    int m_next = 0;
    bool m_scanning = false;
    bool m_syncing = false;
};

class MiniBar : public QFrame {
    Q_OBJECT
public:
    MiniBar(AnnotController* c, AnnotTool* t);
    bool shown() const { return isVisible(); }
private:
    bool eventFilter(QObject* o, QEvent* e) override;
    void place();
    AnnotController* m_c;
    AnnotTool* m_t;
};
} // namespace folio::annot
