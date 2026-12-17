// Small dialogs of the Organise mode.
#pragma once
#include "core/organise_ops.h"
#include "core/pdfdoc.h"
#include <QDialog>
#include <QMarginsF>
#include <memory>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QCheckBox;
class QRadioButton;
class QDialogButtonBox;

namespace folio {

/// Opens a PDF for reading, asking for the password when needed. nullptr on failure/cancel (error shown unless `quiet`).
PdfDoc* openPdfAsking(QWidget* parent, const QString& path, bool quiet = false);

/// File line edit with a Browse button.
class FilePicker : public QWidget {
    Q_OBJECT
public:
    FilePicker(const QString& title, const QString& filter, QWidget* parent = nullptr);
    QString path() const;
    void setPath(const QString& p);
signals:
    void pathChanged(const QString& path);
private:
    QLineEdit* m_edit;
    QString m_title, m_filter;
};

// ---- insert blank page(s) (FR-ORG-07) ----
class BlankPageDialog : public QDialog {
    Q_OBJECT
public:
    BlankPageDialog(PdfDoc* doc, const QList<int>& selection, QWidget* parent = nullptr);
    int insertAt() const;
    int count() const;
    QSizeF pageSize() const;
    // for tests
    QComboBox* positionBox() const { return m_pos; }
    QComboBox* sizeBox() const { return m_size; }
    QComboBox* orientationBox() const { return m_orient; }
    QSpinBox* countBox() const { return m_count; }
    QDoubleSpinBox* customW() const { return m_w; }
    QDoubleSpinBox* customH() const { return m_h; }
private:
    PdfDoc* m_doc;
    QList<int> m_sel;
    QComboBox *m_pos, *m_size, *m_orient;
    QSpinBox* m_count;
    QDoubleSpinBox *m_w, *m_h;
};

// ---- insert pages from / replace pages with another PDF (FR-ORG-08, FR-ORG-10) ----
class PagePickDialog : public QDialog {
    Q_OBJECT
public:
    enum class Kind { Insert, Replace };
    PagePickDialog(Kind kind, PdfDoc* target, const QList<int>& selection, QWidget* parent = nullptr);
    /// Preselect a file (used by drag and drop).
    void setFile(const QString& path);
    std::unique_ptr<PdfDoc> takeSource() { return std::move(m_src); }
    PdfDoc* source() const { return m_src.get(); }
    QList<int> pages() const { return m_pages; }
    int insertAt() const;
    FilePicker* picker() const { return m_file; }
    QLineEdit* rangeEdit() const { return m_range; }
    QComboBox* positionBox() const { return m_pos; }
private:
    void validate();
    Kind m_kind;
    PdfDoc* m_target;
    QList<int> m_sel;
    FilePicker* m_file;
    QLineEdit* m_range;
    QLabel* m_info;
    QComboBox* m_pos = nullptr;
    QSpinBox* m_before = nullptr;
    QDialogButtonBox* m_buttons;
    std::unique_ptr<PdfDoc> m_src;
    QList<int> m_pages;
};

// ---- extract (FR-ORG-09) ----
class ExtractDialog : public QDialog {
    Q_OBJECT
public:
    explicit ExtractDialog(int pages, QWidget* parent = nullptr);
    bool toNewTab() const;
    bool removeFromSource() const;
    QRadioButton* newTabRadio() const { return m_tab; }
    QRadioButton* fileRadio() const { return m_file; }
    QCheckBox* removeBox() const { return m_remove; }
private:
    QRadioButton *m_tab, *m_file;
    QCheckBox* m_remove;
};

// ---- crop (FR-ORG-11) ----
class CropPreview;
class CropDialog : public QDialog {
    Q_OBJECT
public:
    enum class Scope { Selection, All, Odd, Even };
    CropDialog(PdfDoc* doc, const QList<int>& selection, QWidget* parent = nullptr);
    QMarginsF margins() const;            // points, page space
    QList<int> pages() const;
    bool removeCrop() const { return m_remove; }
    // for tests
    QDoubleSpinBox* marginBox(int side) const { return m_m[side]; }       // 0 left 1 top 2 right 3 bottom
    QComboBox* scopeBox() const { return m_scope; }
    QComboBox* unitBox() const { return m_unit; }
    CropPreview* preview() const { return m_preview; }
private:
    void fromRect();
    void toRect();
    PdfDoc* m_doc;
    QList<int> m_sel;
    QDoubleSpinBox* m_m[4];
    QComboBox *m_unit, *m_scope;
    CropPreview* m_preview;
    bool m_remove = false;
    bool m_busy = false;
    double m_factor = 25.4 / 72.0;       // display unit per point
};

// ---- interleave (FR-ORG-12) ----
class InterleaveDialog : public QDialog {
    Q_OBJECT
public:
    explicit InterleaveDialog(const QString& currentPath, QWidget* parent = nullptr);
    QString fronts() const { return m_a->path(); }
    QString backs() const { return m_b->path(); }
    bool reverseBacks() const;
    FilePicker *frontsPicker() const { return m_a; }
    FilePicker *backsPicker() const { return m_b; }
    QCheckBox* reverseBox() const { return m_rev; }
private:
    FilePicker *m_a, *m_b;
    QCheckBox* m_rev;
};

} // namespace folio
