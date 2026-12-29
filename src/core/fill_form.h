// AcroForm model on top of MuPDF's widget API: list, fill, reset, flatten, import/export, and field authoring.
// No widgets here. Every mutation goes through PdfDoc::edit (one undo step per call). Geometry is page space.
#pragma once
#include "core/pdfdoc.h"
#include <QJsonObject>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace folio::fill {

enum class FieldType { Text, Checkbox, Radio, Combo, List, Button, Signature, Unknown };

struct Option { QString label, value; };

/// One widget (a radio group or a split field has several widgets sharing a name).
struct FormField {
    qint64 id = 0;                 // object number of the widget dictionary (stable across undo/redo and save)
    int page = -1;
    int widget = 0;                // index among the page's widgets
    QString name;                  // fully qualified name
    FieldType type = FieldType::Unknown;
    QRectF rect;                   // page space
    QString value;                 // text / combo value / "Off" or the on-state for buttons (field level)
    QStringList values;            // list boxes
    QString exportValue;           // the on-state name for check boxes and radio buttons (this widget)
    bool checked = false;          // this widget is on (check box / radio button)
    QVector<Option> options;       // choice fields
    QString tooltip;               // /TU
    int maxLen = 0;
    int flags = 0;                 // /Ff
    bool readOnly = false, required = false, multiline = false, comb = false, password = false, multiSelect = false, editable = false;
    int quadding = 0;
    bool fillable() const { return !readOnly && type != FieldType::Button && type != FieldType::Signature && type != FieldType::Unknown; }
};

QString typeName(FieldType t);

/// All widgets of the document in reading order of pages (document order within a page). GUI thread.
QVector<FormField> listFields(const PdfDoc& d);
/// Widgets of one page only.
QVector<FormField> listPageFields(const PdfDoc& d, int page);
/// Reading order for Tab / Shift+Tab: page, top to bottom (a row is half a field tall), left to right; a radio group is one stop.
QVector<FormField> tabOrder(const QVector<FormField>& fields);
int nextStop(int count, int current, int direction);

bool hasXfa(const PdfDoc& d);
/// Number of distinct fields (names) on the document, excluding signatures/buttons? No: all named fields.
int fieldCount(const QVector<FormField>& f);

/// Field-level formatting for display (known simple formats only; the stored value is never changed).
QString clampText(const FormField& f, const QString& text);

/// Set one field. Text: value; checkbox: "On"/"Off" or true/false strings ("true"/"false"); radio: export value or "Off";
/// choice: value (list boxes: tab-separated values). Returns false when the field refuses (read-only, validation).
bool setValue(PdfDoc& d, const FormField& f, const QString& value, const QString& label = {});
struct Fill { qint64 id; QString value; };
/// Several fields as one undo step. Returns the number of fields that changed.
int setValues(PdfDoc& d, const QVector<Fill>& items, const QString& label);
void resetForm(PdfDoc& d);
void clearField(PdfDoc& d, const FormField& f);
/// Burn the form into the page content and remove the widgets (FR-FRM-05).
void flatten(PdfDoc& d);

/// FR-FRM-05: {"version":1,"fields":{name: string|bool|[string]}}
QJsonObject exportData(const QVector<FormField>& fields);
struct ImportResult { int applied = 0; QStringList skipped; bool ok = true; QString error; };
ImportResult importData(PdfDoc& d, const QJsonObject& data);

// ---- authoring (FR-FRM-08, 11, 16, 17) ----
enum class Tool { Text, Multiline, Checkbox, Radio, Dropdown, Listbox, Button, Signature };
struct FieldSpec {
    Tool tool = Tool::Text;
    QString name;
    int page = 0;
    QRectF rect;                    // page space
    QString tooltip;
    bool required = false, readOnly = false, comb = false;
    int maxLen = 0;
    double fontSize = 0;            // text fields: fixed size in pt (0 = automatic, follows the height of the box)
    QVector<Option> options;
    QString caption;                // push buttons
    QString exportValue;            // radio / checkbox on-state (default "Yes", radio "Choice1"...)
    QString value;                  // text fields: filled in at creation (Auto-fill on flat pages); checkboxes: "On" ticks it
};
struct FieldPatch {
    std::optional<QString> tooltip;
    std::optional<bool> required, readOnly, multiline;
    std::optional<int> maxLen;
    std::optional<QVector<Option>> options;
    std::optional<QString> caption;
    std::optional<bool> asDropdown;   // list <-> dropdown
};

QSizeF defaultSize(Tool t);
QString baseName(Tool t);
QString uniqueName(const QString& base, const QSet<QString>& taken);
/// Automatic name from the nearest label ("Date of birth" -> "DateOfBirth"), else Text1, Checkbox2...
QString autoName(Tool t, const QString& nearLabel, const QSet<QString>& taken);
/// Validated name: non-empty parts, unused unless it is `own`. Returns an empty string and sets *err otherwise.
QString validName(const QString& raw, const QSet<QString>& taken, const QString& own, QString* err);
QSet<QString> takenNames(const PdfDoc& d);
/// Rectangle for a click or drag of `tool` (corners in any order), clamped to the page. Page space.
QRectF rectFor(Tool t, const QPointF& a, const std::optional<QPointF>& b, const QSizeF& page);
/// Create one field (one undo step). Returns the widget id. A radio spec with an existing group name adds an option.
qint64 createField(PdfDoc& d, const FieldSpec& s);
/// Create several fields as one undo step (detected proposals). Returns the ids.
QVector<qint64> createFields(PdfDoc& d, const QVector<FieldSpec>& specs, const QString& label);
/// New fields (with their `value`) and values for existing fields as ONE undo step (Auto-fill: flat areas become real fields).
/// Returns how many values were written (created fields with a value + changed existing fields).
int createAndFill(PdfDoc& d, const QVector<FieldSpec>& specs, const QVector<Fill>& fills, const QString& label, QVector<qint64>* ids = nullptr);
void updateField(PdfDoc& d, qint64 id, const FieldPatch& p);
/// Rename the field (partial name of the widget's field; the full name must be free).
bool renameField(PdfDoc& d, qint64 id, const QString& newName, QString* err);
void moveWidget(PdfDoc& d, qint64 id, const QRectF& pageRect);
/// Delete one widget (a radio option) or, when it is the only one, the whole field.
void deleteWidget(PdfDoc& d, qint64 id);
/// Find the widget with this id (current state of the document).
std::optional<FormField> findField(const PdfDoc& d, qint64 id);

} // namespace folio::fill
