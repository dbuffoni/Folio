#include "core/fill_form.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

namespace folio::fill {

namespace {
fz_rect toFz(const QRectF& r) { return fz_make_rect(float(r.left()), float(r.top()), float(r.right()), float(r.bottom())); }
QRectF fromFz(fz_rect r) { return QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0); }

pdf_obj* fieldDict(fz_context* ctx, pdf_obj* o) {
    while (o && !pdf_dict_get(ctx, o, PDF_NAME(T))) {
        pdf_obj* p = pdf_dict_get(ctx, o, PDF_NAME(Parent));
        if (!p) break;
        o = p;
    }
    return o;
}
QString nameStr(pdf_obj* o) { return o && pdf_is_name(nullptr, o) ? QString::fromUtf8(pdf_to_name(nullptr, o)) : QString(); }

FieldType mapType(int t) {
    switch (t) {
    case PDF_WIDGET_TYPE_TEXT: return FieldType::Text;
    case PDF_WIDGET_TYPE_CHECKBOX: return FieldType::Checkbox;
    case PDF_WIDGET_TYPE_RADIOBUTTON: return FieldType::Radio;
    case PDF_WIDGET_TYPE_COMBOBOX: return FieldType::Combo;
    case PDF_WIDGET_TYPE_LISTBOX: return FieldType::List;
    case PDF_WIDGET_TYPE_BUTTON: return FieldType::Button;
    case PDF_WIDGET_TYPE_SIGNATURE: return FieldType::Signature;
    }
    return FieldType::Unknown;
}

FormField readWidget(fz_context* ctx, pdf_annot* w, int page, int idx) {
    FormField f;
    pdf_obj* o = pdf_annot_obj(ctx, w);
    f.id = pdf_to_num(ctx, o);
    f.page = page;
    f.widget = idx;
    f.type = mapType(pdf_widget_type(ctx, w));
    f.rect = fromFz(pdf_bound_widget(ctx, w));
    char* nm = pdf_load_field_name(ctx, o);
    f.name = QString::fromUtf8(nm ? nm : "");
    fz_free(ctx, nm);
    f.flags = pdf_annot_field_flags(ctx, w);
    f.readOnly = (f.flags & PDF_FIELD_IS_READ_ONLY) || pdf_widget_is_readonly(ctx, w);
    f.required = f.flags & PDF_FIELD_IS_REQUIRED;
    f.tooltip = qs(pdf_annot_field_label(ctx, w));
    pdf_obj* q = pdf_dict_get_inheritable(ctx, o, PDF_NAME(Q));
    f.quadding = q ? pdf_to_int(ctx, q) : 0;
    switch (f.type) {
    case FieldType::Text:
        f.value = qs(pdf_annot_field_value(ctx, w));
        f.maxLen = std::max(0, pdf_text_widget_max_len(ctx, w));
        f.multiline = f.flags & PDF_TX_FIELD_IS_MULTILINE;
        f.password = f.flags & PDF_TX_FIELD_IS_PASSWORD;
        f.comb = (f.flags & PDF_TX_FIELD_IS_COMB) && f.maxLen > 0;
        break;
    case FieldType::Checkbox:
    case FieldType::Radio: {
        pdf_obj* on = pdf_button_field_on_state(ctx, o);
        f.exportValue = nameStr(on);
        pdf_obj* as = pdf_dict_get(ctx, o, PDF_NAME(AS));
        QString a = nameStr(as);
        f.checked = !a.isEmpty() && a != "Off";
        pdf_obj* v = pdf_dict_get_inheritable(ctx, o, PDF_NAME(V));
        f.value = v ? (pdf_is_name(ctx, v) ? nameStr(v) : qs(pdf_to_text_string(ctx, v))) : QString("Off");
        if (f.value.isEmpty()) f.value = "Off";
        break;
    }
    case FieldType::Combo:
    case FieldType::List: {
        f.multiSelect = pdf_choice_widget_is_multiselect(ctx, w);
        f.editable = f.flags & PDF_CH_FIELD_IS_EDIT;
        int n = pdf_choice_widget_options(ctx, w, 0, nullptr);
        std::vector<const char*> lab(size_t(std::max(n, 1))), val(size_t(std::max(n, 1)));
        if (n > 0) { pdf_choice_widget_options(ctx, w, 0, lab.data()); pdf_choice_widget_options(ctx, w, 1, val.data()); }
        for (int i = 0; i < n; ++i) f.options.push_back({qs(lab[size_t(i)]), qs(val[size_t(i)])});
        int m = pdf_choice_widget_value(ctx, w, nullptr);
        std::vector<const char*> sel(size_t(std::max(m, 1)));
        if (m > 0) pdf_choice_widget_value(ctx, w, sel.data());
        for (int i = 0; i < m; ++i) f.values << qs(sel[size_t(i)]);
        f.value = f.values.isEmpty() ? QString() : f.values.first();
        if (f.type == FieldType::Combo && f.value.isEmpty()) f.value = qs(pdf_annot_field_value(ctx, w));
        break;
    }
    default: break;
    }
    return f;
}

/// Calls fn for every widget of `page`. fn(ctx, pdf_page*, pdf_annot*, index).
template <class F>
void eachWidget(const PdfDoc& d, int page, F&& fn) {
    PdfDoc::PageRef pr(d, page);
    fz_context* ctx = pr.ctx;
    pdf_page* pp = pr.pdfPage();
    if (!pp) return;
    int idx = 0;
    for (pdf_annot* w = pdf_first_widget(ctx, pp); w; w = pdf_next_widget(ctx, w)) {
        if (fn(ctx, pp, w, idx++)) return;
    }
}
/// Locate by id, trying `hint` first. Returns true when found and fn ran.
template <class F>
bool withWidget(const PdfDoc& d, qint64 id, int hint, F&& fn) {
    const int n = d.pageCount();
    for (int k = 0; k < n; ++k) {
        int pg = hint >= 0 ? (hint + k) % n : k;
        bool found = false;
        eachWidget(d, pg, [&](fz_context* ctx, pdf_page* pp, pdf_annot* w, int) {
            if (pdf_to_num(ctx, pdf_annot_obj(ctx, w)) != id) return false;
            found = true;
            fn(ctx, pp, w, pg);
            return true;
        });
        if (found) return true;
    }
    return false;
}

void setName(fz_context* ctx, pdf_obj* dict, pdf_obj* key, const QString& n) { pdf_dict_put_name(ctx, dict, key, n.toUtf8().constData()); }

/// Set check box / radio state. radio: `chosen` is the on-state name to select ("" or "Off" = none).
void setButtonState(fz_context* ctx, pdf_obj* wobj, bool radio, const QString& chosen) {
    pdf_obj* field = fieldDict(ctx, wobj);
    auto setAS = [&](pdf_obj* kid) {
        QString on = nameStr(pdf_button_field_on_state(ctx, kid));
        bool isOn = !chosen.isEmpty() && chosen != "Off" && on == chosen;
        setName(ctx, kid, PDF_NAME(AS), isOn ? on : QString("Off"));
    };
    if (radio) {
        pdf_obj* kids = pdf_dict_get(ctx, field, PDF_NAME(Kids));
        if (kids && field != wobj) {
            int n = pdf_array_len(ctx, kids);
            for (int i = 0; i < n; ++i) setAS(pdf_array_get(ctx, kids, i));
        } else setAS(wobj);
        setName(ctx, field, PDF_NAME(V), chosen.isEmpty() ? QString("Off") : chosen);
    } else {
        setAS(wobj);
        setName(ctx, field, PDF_NAME(V), (!chosen.isEmpty() && chosen != "Off") ? chosen : QString("Off"));
    }
}

QString choiceNeedle(const FormField& f, const QString& v) {
    for (const auto& o : f.options) if (o.value == v || o.label == v) return o.value;
    return v;
}

bool applyValue(fz_context* ctx, pdf_document* doc, pdf_annot* w, const FormField& f, const QString& value) {
    pdf_obj* wobj = pdf_annot_obj(ctx, w);
    switch (f.type) {
    case FieldType::Text: {
        QByteArray u = clampText(f, value).toUtf8();
        int ok = pdf_set_text_field_value(ctx, w, u.constData());
        pdf_update_annot(ctx, w);
        return ok;
    }
    case FieldType::Checkbox: {
        bool on = value == "On" || value == "true" || value == "1" || value == "Yes" || (!f.exportValue.isEmpty() && value == f.exportValue);
        setButtonState(ctx, wobj, false, on ? f.exportValue : QString("Off"));
        return true;
    }
    case FieldType::Radio:
        setButtonState(ctx, wobj, true, value);
        return true;
    case FieldType::Combo: {
        QByteArray u = choiceNeedle(f, value).toUtf8();
        int ok = pdf_set_choice_field_value(ctx, w, u.constData());
        pdf_update_annot(ctx, w);
        return ok;
    }
    case FieldType::List: {
        QStringList vals = value.isEmpty() ? QStringList() : value.split('\t');
        if (!f.multiSelect && vals.size() > 1) vals = vals.mid(0, 1);
        std::vector<QByteArray> bytes;
        std::vector<const char*> ptrs;
        for (auto& v : vals) bytes.push_back(choiceNeedle(f, v).toUtf8());
        for (auto& b : bytes) ptrs.push_back(b.constData());
        pdf_choice_widget_set_value(ctx, w, int(ptrs.size()), ptrs.data());
        pdf_update_annot(ctx, w);
        return true;
    }
    default: return false;
    }
    (void)doc;
}
} // namespace

QString typeName(FieldType t) {
    switch (t) {
    case FieldType::Text: return "text";
    case FieldType::Checkbox: return "checkbox";
    case FieldType::Radio: return "radio";
    case FieldType::Combo: return "dropdown";
    case FieldType::List: return "listbox";
    case FieldType::Button: return "button";
    case FieldType::Signature: return "signature";
    default: return "unknown";
    }
}

QVector<FormField> listPageFields(const PdfDoc& d, int page) {
    QVector<FormField> out;
    guard(d.ctx(), [&] {
        eachWidget(d, page, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int idx) {
            out.push_back(readWidget(ctx, w, page, idx));
            return false;
        });
    });
    return out;
}
QVector<FormField> listFields(const PdfDoc& d) {
    QVector<FormField> out;
    if (!d.info().hasForm) return out;
    for (int p = 0; p < d.pageCount(); ++p) out += listPageFields(d, p);
    return out;
}
bool hasXfa(const PdfDoc& d) { return d.info().hasXfa; }
int fieldCount(const QVector<FormField>& f) {
    QSet<QString> names;
    for (const auto& x : f) names.insert(x.name);
    return int(names.size());
}

QVector<FormField> tabOrder(const QVector<FormField>& fields) {
    QVector<FormField> stops;
    QSet<QString> radioDone;
    for (const auto& f : fields) {
        if (!f.fillable()) continue;
        if (f.type == FieldType::Radio) {
            if (radioDone.contains(f.name)) continue;
            radioDone.insert(f.name);
            const FormField* pick = &f;
            for (const auto& g : fields) if (g.name == f.name && g.type == FieldType::Radio && g.checked) { pick = &g; break; }
            stops.push_back(*pick);
        } else stops.push_back(f);
    }
    std::stable_sort(stops.begin(), stops.end(), [](const FormField& a, const FormField& b) {
        if (a.page != b.page) return a.page < b.page;
        double th = std::min(a.rect.height(), b.rect.height()) / 2;
        if (std::abs(a.rect.top() - b.rect.top()) > th) return a.rect.top() < b.rect.top();
        return a.rect.left() < b.rect.left();
    });
    return stops;
}
int nextStop(int count, int current, int direction) {
    if (count == 0) return -1;
    if (current < 0) return direction > 0 ? 0 : count - 1;
    return ((current + direction) % count + count) % count;
}

QString clampText(const FormField& f, const QString& text) {
    QString t = f.multiline ? text : QString(text).replace(QRegularExpression("[\r\n]+"), " ");
    if (f.maxLen > 0) {
        QList<uint> cps = t.toUcs4().toList();
        if (cps.size() > f.maxLen) { cps = cps.mid(0, f.maxLen); QString r; for (uint c : cps) r += QString::fromUcs4(&c, 1); t = r; }
    }
    return t;
}

std::optional<FormField> findField(const PdfDoc& d, qint64 id) {
    std::optional<FormField> out;
    guard(d.ctx(), [&] {
        withWidget(d, id, -1, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int pg) {
            int idx = 0;
            for (pdf_annot* x = pdf_first_widget(ctx, pdf_annot_page(ctx, w)); x && x != w; x = pdf_next_widget(ctx, x)) ++idx;
            out = readWidget(ctx, w, pg, idx);
        });
    });
    return out;
}

bool setValue(PdfDoc& d, const FormField& f, const QString& value, const QString& label) {
    if (!f.fillable()) return false;
    bool ok = false;
    d.edit(label.isEmpty() ? QObject::tr("Fill field") : label, [&] {
        guard(d.ctx(), [&] {
            withWidget(d, f.id, f.page, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int) { ok = applyValue(ctx, d.pdf(), w, f, value); });
        });
        if (!ok) throw PdfError("field refused the value");
    }, {f.page});
    return ok;
}

namespace {
struct FillTodo { FormField f; QString v; };
QVector<FillTodo> buildTodo(PdfDoc& d, const QVector<Fill>& items) {
    QVector<FormField> all = listFields(d);
    std::map<qint64, FormField> byId;
    for (const auto& f : all) byId[f.id] = f;
    QVector<FillTodo> todo;
    for (const auto& it : items) {
        auto i = byId.find(it.id);
        if (i == byId.end() || !i->second.fillable()) continue;
        const FormField& f = i->second;
        if (f.type == FieldType::Checkbox) {
            bool on = it.value == "On" || it.value == "true" || it.value == "1" || it.value == "Yes" || it.value == f.exportValue;
            if (on == f.checked) continue;
        } else if (f.type == FieldType::Radio) {
            QString chosen = "Off";
            for (const auto& g : all) if (g.name == f.name && g.type == FieldType::Radio && g.checked) chosen = g.exportValue;
            if (chosen == it.value) continue;
        } else if (f.type == FieldType::List) {
            if (f.values.join('\t') == it.value) continue;
        } else if (f.value == it.value) continue;
        todo.push_back({f, it.value});
    }
    return todo;
}
int applyTodo(PdfDoc& d, const QVector<FillTodo>& todo) {
    int applied = 0;
    for (auto& t : todo) {
        bool ok = false;
        guard(d.ctx(), [&] {
            withWidget(d, t.f.id, t.f.page, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int) { ok = applyValue(ctx, d.pdf(), w, t.f, t.v); });
        });
        if (ok) ++applied;
    }
    return applied;
}
} // namespace

int setValues(PdfDoc& d, const QVector<Fill>& items, const QString& label) {
    const QVector<FillTodo> todo = buildTodo(d, items);
    if (todo.isEmpty()) return 0;
    QList<int> pages;
    for (auto& t : todo) if (!pages.contains(t.f.page)) pages << t.f.page;
    int applied = 0;
    d.edit(label.isEmpty() ? QObject::tr("Fill fields") : label, [&] { applied = applyTodo(d, todo); }, pages);
    return applied;
}

void resetForm(PdfDoc& d) {
    QVector<Fill> items;
    for (const auto& f : listFields(d)) {
        if (!f.fillable()) continue;
        items.push_back({f.id, f.type == FieldType::Checkbox || f.type == FieldType::Radio ? QString("Off") : QString()});
    }
    // checkbox "Off": setValues treats anything that is not an on-token as off.
    setValues(d, items, QObject::tr("Reset form"));
}
void clearField(PdfDoc& d, const FormField& f) {
    setValue(d, f, (f.type == FieldType::Checkbox || f.type == FieldType::Radio) ? QString("Off") : QString(), QObject::tr("Clear field"));
}

QJsonObject exportData(const QVector<FormField>& fields) {
    QJsonObject o;
    for (const auto& f : fields) {
        if (f.type == FieldType::Button || f.type == FieldType::Signature || f.type == FieldType::Unknown) continue;
        switch (f.type) {
        case FieldType::Checkbox: o[f.name] = f.checked; break;
        case FieldType::Radio:
            if (f.checked) o[f.name] = f.exportValue; else if (!o.contains(f.name)) o[f.name] = "Off";
            break;
        case FieldType::List: o[f.name] = QJsonArray::fromStringList(f.values); break;
        default: o[f.name] = f.value; break;
        }
    }
    QJsonObject root;
    root["version"] = 1;
    root["fields"] = o;
    return root;
}

ImportResult importData(PdfDoc& d, const QJsonObject& data) {
    ImportResult r;
    if (data.value("version").toInt() != 1 || !data.value("fields").isObject()) {
        r.ok = false;
        r.error = QObject::tr("This is not a Folio form data file");
        return r;
    }
    QJsonObject fo = data.value("fields").toObject();
    QVector<FormField> all = listFields(d);
    QVector<Fill> items;
    QSet<QString> seen;
    for (auto it = fo.begin(); it != fo.end(); ++it) {
        const FormField* target = nullptr;
        for (const auto& f : all) if (f.name == it.key()) { target = &f; break; }
        const QJsonValue v = it.value();
        if (!target || !target->fillable()) { r.skipped << it.key(); continue; }
        QString val;
        bool ok = true;
        switch (target->type) {
        case FieldType::Checkbox: ok = v.isBool(); val = v.toBool() ? "On" : "Off"; break;
        case FieldType::Radio: {
            ok = v.isString();
            val = v.toString();
            if (ok && val != "Off") {
                ok = false;
                for (const auto& g : all) if (g.name == target->name && g.exportValue == val) ok = true;
            }
            break;
        }
        case FieldType::List:
            ok = v.isArray();
            if (ok) { QStringList l; for (auto x : v.toArray()) l << x.toString(); val = l.join('\t'); }
            break;
        case FieldType::Combo: {
            ok = v.isString(); val = v.toString();
            if (ok && !target->editable && !val.isEmpty()) {
                ok = false;
                for (const auto& o : target->options) if (o.value == val || o.label == val) ok = true;
            }
            break;
        }
        default: ok = v.isString(); val = v.toString();
        }
        if (!ok) { r.skipped << it.key(); continue; }
        if (seen.contains(it.key())) continue;
        seen.insert(it.key());
        items.push_back({target->id, val});
    }
    r.applied = setValues(d, items, QObject::tr("Import form data"));
    return r;
}

// ---------------------------------------------------------------------------------------------
// Flatten
// ---------------------------------------------------------------------------------------------
void flatten(PdfDoc& d) {
    d.edit(QObject::tr("Flatten form"), [&] {
        guard(d.ctx(), [&] {
            fz_context* ctx = d.ctx();
            pdf_document* doc = d.pdf();
            for (int p = 0; p < d.pageCount(); ++p) {
                // make sure every widget has an appearance stream (fields never edited may rely on NeedAppearances)
                eachWidget(d, p, [&](fz_context* c, pdf_page*, pdf_annot* w, int) {
                    if (!pdf_annot_ap(c, w)) { pdf_dirty_annot(c, w); }
                    pdf_update_annot(c, w);
                    return false;
                });
                pdf_obj* pageObj = pdf_lookup_page_obj(ctx, doc, p);
                pdf_obj* annots = pdf_dict_get(ctx, pageObj, PDF_NAME(Annots));
                if (!annots) continue;
                QByteArray content;
                pdf_obj* xobjs = nullptr;
                int n = pdf_array_len(ctx, annots);
                bool any = false;
                for (int i = n - 1; i >= 0; --i) {
                    pdf_obj* a = pdf_array_get(ctx, annots, i);
                    if (!pdf_name_eq(ctx, pdf_dict_get(ctx, a, PDF_NAME(Subtype)), PDF_NAME(Widget))) continue;
                    any = true;
                    int fl = pdf_dict_get_int(ctx, a, PDF_NAME(F));
                    pdf_obj* ap = pdf_dict_getl(ctx, a, PDF_NAME(AP), PDF_NAME(N), nullptr);
                    if (ap && !pdf_is_stream(ctx, ap)) {
                        pdf_obj* as = pdf_dict_get(ctx, a, PDF_NAME(AS));
                        ap = as ? pdf_dict_get(ctx, ap, as) : nullptr;
                    }
                    if (ap && pdf_is_stream(ctx, ap) && !(fl & (2 | 32))) {
                        if (!xobjs) {
                            pdf_obj* res = pdf_dict_get_inheritable(ctx, pageObj, PDF_NAME(Resources));
                            if (!res) res = pdf_dict_put_dict(ctx, pageObj, PDF_NAME(Resources), 2);
                            xobjs = pdf_dict_get(ctx, res, PDF_NAME(XObject));
                            if (!xobjs) xobjs = pdf_dict_put_dict(ctx, res, PDF_NAME(XObject), 4);
                        }
                        fz_rect bb = pdf_xobject_bbox(ctx, ap);
                        fz_matrix m = pdf_xobject_matrix(ctx, ap);
                        fz_rect tb = fz_transform_rect(bb, m);
                        fz_rect r = pdf_dict_get_rect(ctx, a, PDF_NAME(Rect));
                        float sx = (tb.x1 - tb.x0) > 0 ? (r.x1 - r.x0) / (tb.x1 - tb.x0) : 1;
                        float sy = (tb.y1 - tb.y0) > 0 ? (r.y1 - r.y0) / (tb.y1 - tb.y0) : 1;
                        QByteArray nm = "FolioFl" + QByteArray::number(pdf_to_num(ctx, a));
                        pdf_dict_puts(ctx, xobjs, nm.constData(), ap);
                        content = QString("q %1 0 0 %2 %3 %4 cm /%5 Do Q\n").arg(sx).arg(sy).arg(r.x0 - tb.x0 * sx).arg(r.y0 - tb.y0 * sy).arg(QString(nm)).toLatin1() + content;
                    }
                    pdf_array_delete(ctx, annots, i);
                }
                if (!any) continue;
                if (!content.isEmpty()) {
                    auto addStream = [&](const QByteArray& b) {
                        fz_buffer* buf = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(b.constData()), size_t(b.size()));
                        pdf_obj* s = nullptr;
                        fz_try(ctx) s = pdf_add_stream(ctx, doc, buf, nullptr, 0);
                        fz_always(ctx) fz_drop_buffer(ctx, buf);
                        fz_catch(ctx) fz_rethrow(ctx);
                        return s;
                    };
                    pdf_obj* contents = pdf_dict_get(ctx, pageObj, PDF_NAME(Contents));
                    pdf_obj* arr = pdf_new_array(ctx, doc, 4);
                    fz_try(ctx) {
                        pdf_array_push_drop(ctx, arr, addStream("q\n"));
                        if (pdf_is_array(ctx, contents)) { for (int i = 0; i < pdf_array_len(ctx, contents); ++i) pdf_array_push(ctx, arr, pdf_array_get(ctx, contents, i)); }
                        else if (contents) pdf_array_push(ctx, arr, contents);
                        pdf_array_push_drop(ctx, arr, addStream("Q\n" + content));
                        pdf_dict_put(ctx, pageObj, PDF_NAME(Contents), arr);
                    }
                    fz_always(ctx) pdf_drop_obj(ctx, arr);
                    fz_catch(ctx) fz_rethrow(ctx);
                }
            }
            pdf_obj* root = pdf_dict_get(ctx, pdf_trailer(ctx, doc), PDF_NAME(Root));
            pdf_obj* af = pdf_dict_get(ctx, root, PDF_NAME(AcroForm));
            if (af) {
                pdf_dict_put_array(ctx, af, PDF_NAME(Fields), 0);
                pdf_dict_dels(ctx, af, "NeedAppearances");
            }
        });
    }, {});
}

// ---------------------------------------------------------------------------------------------
// Authoring
// ---------------------------------------------------------------------------------------------
QSizeF defaultSize(Tool t) {
    switch (t) {
    case Tool::Text: return {160, 22};
    case Tool::Multiline: return {200, 60};
    case Tool::Checkbox: case Tool::Radio: return {16, 16};
    case Tool::Dropdown: return {160, 22};
    case Tool::Listbox: return {140, 70};
    case Tool::Button: return {90, 26};
    case Tool::Signature: return {200, 50};
    }
    return {100, 20};
}
QString baseName(Tool t) {
    switch (t) {
    case Tool::Text: case Tool::Multiline: return "Text";
    case Tool::Checkbox: return "Checkbox";
    case Tool::Radio: return "Group";
    case Tool::Dropdown: return "Dropdown";
    case Tool::Listbox: return "List";
    case Tool::Button: return "Button";
    case Tool::Signature: return "Signature";
    }
    return "Field";
}
QString uniqueName(const QString& base, const QSet<QString>& taken) {
    QString clean = base;
    clean.replace(QRegularExpression("[.\\s]+"), " ");
    clean = clean.trimmed();
    if (clean.isEmpty()) clean = "Field";
    if (!taken.contains(clean)) return clean;
    for (int n = 2;; ++n) if (!taken.contains(clean + "_" + QString::number(n))) return clean + "_" + QString::number(n);
}
QString autoName(Tool t, const QString& nearLabel, const QSet<QString>& taken) {
    QString s = nearLabel;
    s.replace(QRegularExpression("[^\\p{L}\\p{N}\\s]"), " ");
    QStringList words = s.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts).mid(0, 3);
    if (!words.isEmpty()) {
        QString n;
        for (auto w : words) { w[0] = w[0].toUpper(); n += w; }
        return uniqueName(n, taken);
    }
    for (int n = 1;; ++n) if (!taken.contains(baseName(t) + QString::number(n))) return baseName(t) + QString::number(n);
}
QString validName(const QString& raw, const QSet<QString>& taken, const QString& own, QString* err) {
    QString name = raw.trimmed();
    for (const auto& part : name.split('.'))
        if (part.trimmed().isEmpty()) { if (err) *err = QObject::tr("Give the field a name"); return {}; }
    if (name != own && taken.contains(name)) { if (err) *err = QObject::tr("A field named \"%1\" already exists").arg(name); return {}; }
    return name;
}
QSet<QString> takenNames(const PdfDoc& d) {
    QSet<QString> s;
    for (const auto& f : listFields(d)) s.insert(f.name);
    return s;
}
QRectF rectFor(Tool t, const QPointF& a, const std::optional<QPointF>& b, const QSizeF& page) {
    QRectF r;
    if (b && std::abs(a.x() - b->x()) >= 6 && std::abs(a.y() - b->y()) >= 6) r = QRectF(a, *b).normalized();
    else { QSizeF s = defaultSize(t); r = QRectF(a.x() - s.width() / 2, a.y() - s.height() / 2, s.width(), s.height()); }
    r.setWidth(std::min(r.width(), page.width()));
    r.setHeight(std::min(r.height(), page.height()));
    r.moveLeft(std::clamp(r.left(), 0.0, page.width() - r.width()));
    r.moveTop(std::clamp(r.top(), 0.0, page.height() - r.height()));
    return r;
}

namespace {
pdf_obj* acroForm(fz_context* ctx, pdf_document* doc) {
    pdf_obj* root = pdf_dict_get(ctx, pdf_trailer(ctx, doc), PDF_NAME(Root));
    pdf_obj* af = pdf_dict_get(ctx, root, PDF_NAME(AcroForm));
    if (!af) af = pdf_dict_put_dict(ctx, root, PDF_NAME(AcroForm), 4);
    if (!pdf_dict_get(ctx, af, PDF_NAME(Fields))) pdf_dict_put_array(ctx, af, PDF_NAME(Fields), 8);
    pdf_obj* dr = pdf_dict_get(ctx, af, PDF_NAME(DR));
    if (!dr) dr = pdf_dict_put_dict(ctx, af, PDF_NAME(DR), 2);
    pdf_obj* fonts = pdf_dict_get(ctx, dr, PDF_NAME(Font));
    if (!fonts) fonts = pdf_dict_put_dict(ctx, dr, PDF_NAME(Font), 2);
    if (!pdf_dict_get(ctx, fonts, PDF_NAME(Helv))) {
        pdf_obj* f = pdf_add_new_dict(ctx, doc, 5);
        fz_try(ctx) {
            pdf_dict_put(ctx, f, PDF_NAME(Type), PDF_NAME(Font));
            pdf_dict_put(ctx, f, PDF_NAME(Subtype), PDF_NAME(Type1));
            pdf_dict_put_name(ctx, f, PDF_NAME(BaseFont), "Helvetica");
            pdf_dict_put(ctx, f, PDF_NAME(Encoding), PDF_NAME(WinAnsiEncoding));
            pdf_dict_put(ctx, fonts, PDF_NAME(Helv), f);
        }
        fz_always(ctx) pdf_drop_obj(ctx, f);
        fz_catch(ctx) fz_rethrow(ctx);
    }
    if (!pdf_dict_get(ctx, af, PDF_NAME(DA))) pdf_dict_put_text_string(ctx, af, PDF_NAME(DA), "/Helv 0 Tf 0 g");
    return af;
}
pdf_obj* apStream(fz_context* ctx, pdf_document* doc, float w, float h, const QByteArray& c) {
    fz_buffer* buf = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(c.constData()), size_t(c.size()));
    pdf_obj* res = pdf_new_dict(ctx, doc, 1);
    pdf_obj* x = nullptr;
    fz_try(ctx) x = pdf_new_xobject(ctx, doc, fz_make_rect(0, 0, w, h), fz_identity, res, buf);
    fz_always(ctx) { fz_drop_buffer(ctx, buf); pdf_drop_obj(ctx, res); }
    fz_catch(ctx) fz_rethrow(ctx);
    return x;
}
QByteArray circlePath(double cx, double cy, double r) {
    const double k = 0.5523 * r;
    return QString("%1 %2 m %3 %4 %5 %6 %7 %8 c %9 %10 %11 %12 %13 %14 c %15 %16 %17 %18 %19 %20 c %21 %22 %23 %24 %25 %26 c\n")
        .arg(cx + r).arg(cy).arg(cx + r).arg(cy + k).arg(cx + k).arg(cy + r).arg(cx).arg(cy + r)
        .arg(cx - k).arg(cy + r).arg(cx - r).arg(cy + k).arg(cx - r).arg(cy)
        .arg(cx - r).arg(cy - k).arg(cx - k).arg(cy - r).arg(cx).arg(cy - r)
        .arg(cx + k).arg(cy - r).arg(cx + r).arg(cy - k).arg(cx + r).arg(cy).toLatin1();
}
void putNameArray(fz_context* ctx, pdf_obj* dict, pdf_obj* key, std::initializer_list<float> v) {
    pdf_obj* a = pdf_dict_put_array(ctx, dict, key, int(v.size()));
    for (float x : v) pdf_array_push_real(ctx, a, x);
}
void buttonAppearance(fz_context* ctx, pdf_document* doc, pdf_obj* w, bool radio, const QString& on, float W, float H) {
    QByteArray off, onC;
    double r = std::min(W, H) / 2;
    if (radio) {
        off = "1 g\n" + circlePath(W / 2, H / 2, r - 0.5) + "f\n0.35 G 1 w\n" + circlePath(W / 2, H / 2, r - 0.5) + "S\n";
        onC = off + "0 g\n" + circlePath(W / 2, H / 2, r * 0.45) + "f\n";
    } else {
        off = QString("1 g 0.5 0.5 %1 %2 re f 0.35 G 1 w 0.5 0.5 %1 %2 re S\n").arg(W - 1).arg(H - 1).toLatin1();
        onC = off + QString("0 G %1 w %2 %3 m %4 %5 l %6 %7 l S\n").arg(std::max(1.2, double(W) * 0.1)).arg(W * 0.2).arg(H * 0.52).arg(W * 0.42).arg(H * 0.22).arg(W * 0.8).arg(H * 0.8).toLatin1();
    }
    pdf_obj* ap = pdf_dict_put_dict(ctx, w, PDF_NAME(AP), 1);
    pdf_obj* n = pdf_dict_put_dict(ctx, ap, PDF_NAME(N), 2);
    pdf_obj *a = nullptr, *b = nullptr;
    fz_try(ctx) {
        a = apStream(ctx, doc, W, H, onC);
        b = apStream(ctx, doc, W, H, off);
        pdf_dict_puts(ctx, n, on.toUtf8().constData(), a);
        pdf_dict_put(ctx, n, PDF_NAME(Off), b);
    }
    fz_always(ctx) { pdf_drop_obj(ctx, a); pdf_drop_obj(ctx, b); }
    fz_catch(ctx) fz_rethrow(ctx);
}

int toolFlags(const FieldSpec& s) {
    int ff = 0;
    if (s.readOnly) ff |= PDF_FIELD_IS_READ_ONLY;
    if (s.required) ff |= PDF_FIELD_IS_REQUIRED;
    switch (s.tool) {
    case Tool::Multiline: ff |= PDF_TX_FIELD_IS_MULTILINE; break;
    case Tool::Text: if (s.comb && s.maxLen > 0) ff |= PDF_TX_FIELD_IS_COMB; break;
    case Tool::Dropdown: ff |= PDF_CH_FIELD_IS_COMBO; break;
    case Tool::Radio: ff |= PDF_BTN_FIELD_IS_RADIO | PDF_BTN_FIELD_IS_NO_TOGGLE_TO_OFF; break;
    case Tool::Button: ff |= PDF_BTN_FIELD_IS_PUSHBUTTON; break;
    default: break;
    }
    return ff;
}

pdf_obj* findParentGroup(fz_context* ctx, const PdfDoc& d, const QString& name) {
    for (const auto& f : listFields(d)) {
        if (f.name != name || f.type != FieldType::Radio) continue;
        pdf_obj* w = pdf_load_object(ctx, d.pdf(), int(f.id));
        pdf_obj* p = pdf_dict_get(ctx, w, PDF_NAME(Parent));
        pdf_drop_obj(ctx, w);
        return p;
    }
    return nullptr;
}

qint64 createOne(PdfDoc& d, const FieldSpec& s) {
    fz_context* ctx = d.ctx();
    pdf_document* doc = d.pdf();
    qint64 result = 0;
    // geometry in PDF space
    QRectF pr = d.pageToPdf(s.page).mapRect(s.rect).normalized();
    float W = float(pr.width()), H = float(pr.height());
    pdf_obj* pageObj = pdf_lookup_page_obj(ctx, doc, s.page);
    if (s.tool == Tool::Signature) {
        PdfDoc::PageRef pr2(d, s.page);
        pdf_annot* w = nullptr;
        QByteArray nm = s.name.toUtf8();
        w = pdf_create_signature_widget(ctx, pr2.pdfPage(), nm.data());
        fz_try(ctx) {
            pdf_set_annot_rect(ctx, w, toFz(s.rect));
            if (!s.tooltip.isEmpty()) pdf_dict_put_text_string(ctx, pdf_annot_obj(ctx, w), PDF_NAME(TU), s.tooltip.toUtf8().constData());
            pdf_dirty_annot(ctx, w);
            pdf_update_annot(ctx, w);
            result = pdf_to_num(ctx, pdf_annot_obj(ctx, w));
        }
        fz_always(ctx) pdf_drop_annot(ctx, w);
        fz_catch(ctx) fz_rethrow(ctx);
        acroForm(ctx, doc);
        return result;
    }
    pdf_obj* af = acroForm(ctx, doc);
    pdf_obj* fields = pdf_dict_get(ctx, af, PDF_NAME(Fields));
    pdf_obj* annots = pdf_dict_get(ctx, pageObj, PDF_NAME(Annots));
    if (!annots) annots = pdf_dict_put_array(ctx, pageObj, PDF_NAME(Annots), 4);

    pdf_obj *w = nullptr, *parent = nullptr;
    const bool radio = s.tool == Tool::Radio;
    fz_try(ctx) {
        w = pdf_add_new_dict(ctx, doc, 14);
        pdf_dict_put(ctx, w, PDF_NAME(Type), PDF_NAME(Annot));
        pdf_dict_put(ctx, w, PDF_NAME(Subtype), PDF_NAME(Widget));
        pdf_dict_put_rect(ctx, w, PDF_NAME(Rect), fz_make_rect(float(pr.left()), float(pr.top()), float(pr.right()), float(pr.bottom())));
        pdf_dict_put_int(ctx, w, PDF_NAME(F), 4);
        {
            pdf_obj* pref = pdf_new_indirect(ctx, doc, pdf_to_num(ctx, pageObj), 0);
            pdf_dict_put_drop(ctx, w, PDF_NAME(P), pref);
        }
        pdf_obj* field = w;
        if (radio) {
            parent = findParentGroup(ctx, d, s.name);
            if (parent) pdf_keep_obj(ctx, parent);
            else {
                parent = pdf_add_new_dict(ctx, doc, 8);
                pdf_dict_put_name(ctx, parent, PDF_NAME(FT), "Btn");
                pdf_dict_put_int(ctx, parent, PDF_NAME(Ff), toolFlags(s));
                pdf_dict_put_text_string(ctx, parent, PDF_NAME(T), s.name.toUtf8().constData());
                pdf_dict_put_name(ctx, parent, PDF_NAME(V), "Off");
                pdf_dict_put_array(ctx, parent, PDF_NAME(Kids), 4);
                pdf_array_push(ctx, fields, parent);
                if (!s.tooltip.isEmpty()) pdf_dict_put_text_string(ctx, parent, PDF_NAME(TU), s.tooltip.toUtf8().constData());
            }
            pdf_dict_put(ctx, w, PDF_NAME(Parent), parent);
            pdf_array_push(ctx, pdf_dict_get(ctx, parent, PDF_NAME(Kids)), w);
            field = parent;
        } else {
            pdf_dict_put_text_string(ctx, w, PDF_NAME(T), s.name.toUtf8().constData());
            pdf_array_push(ctx, fields, w);
            if (!s.tooltip.isEmpty()) pdf_dict_put_text_string(ctx, w, PDF_NAME(TU), s.tooltip.toUtf8().constData());
        }
        const bool plainText = s.tool == Tool::Text || s.tool == Tool::Multiline;
        pdf_obj* mk = pdf_dict_put_dict(ctx, w, PDF_NAME(MK), 3);
        if (!radio) pdf_dict_put_int(ctx, w, PDF_NAME(Ff), toolFlags(s));
        switch (s.tool) {
        case Tool::Text: case Tool::Multiline:
            pdf_dict_put_name(ctx, w, PDF_NAME(FT), "Tx");
            pdf_dict_put_text_string(ctx, w, PDF_NAME(DA), s.tool == Tool::Multiline ? "/Helv 10 Tf 0 g" : s.fontSize > 0 ? QByteArray("/Helv " + QByteArray::number(s.fontSize, 'g', 4) + " Tf 0 g").constData() : "/Helv 0 Tf 0 g");
            if (s.maxLen > 0) pdf_dict_put_int(ctx, w, PDF_NAME(MaxLen), s.maxLen);
            putNameArray(ctx, mk, PDF_NAME(BC), {0.45f, 0.45f, 0.45f});
            break;
        case Tool::Dropdown: case Tool::Listbox: {
            pdf_dict_put_name(ctx, w, PDF_NAME(FT), "Ch");
            pdf_dict_put_text_string(ctx, w, PDF_NAME(DA), "/Helv 0 Tf 0 g");
            pdf_obj* opt = pdf_dict_put_array(ctx, w, PDF_NAME(Opt), int(s.options.size()));
            for (const auto& o : s.options) {
                pdf_obj* pair = pdf_array_push_array(ctx, opt, 2);
                pdf_array_push_text_string(ctx, pair, o.value.toUtf8().constData());
                pdf_array_push_text_string(ctx, pair, (o.label.isEmpty() ? o.value : o.label).toUtf8().constData());
            }
            putNameArray(ctx, mk, PDF_NAME(BC), {0.45f, 0.45f, 0.45f});
            break;
        }
        case Tool::Button:
            pdf_dict_put_name(ctx, w, PDF_NAME(FT), "Btn");
            pdf_dict_put_text_string(ctx, w, PDF_NAME(DA), "/Helv 0 Tf 0 g");
            pdf_dict_put_text_string(ctx, mk, PDF_NAME(CA), (s.caption.isEmpty() ? QString("Button") : s.caption).toUtf8().constData());
            putNameArray(ctx, mk, PDF_NAME(BC), {0.3f, 0.3f, 0.3f});
            putNameArray(ctx, mk, PDF_NAME(BG), {0.88f, 0.88f, 0.88f});
            break;
        case Tool::Checkbox: {
            pdf_dict_put_name(ctx, w, PDF_NAME(FT), "Btn");
            QString on = s.exportValue.isEmpty() ? QString("Yes") : s.exportValue;
            pdf_dict_put_name(ctx, w, PDF_NAME(V), "Off");
            pdf_dict_put_name(ctx, w, PDF_NAME(AS), "Off");
            pdf_dict_put_text_string(ctx, w, PDF_NAME(DA), "/Helv 0 Tf 0 g");
            pdf_dict_put_text_string(ctx, mk, PDF_NAME(CA), "4");
            buttonAppearance(ctx, doc, w, false, on, W, H);
            break;
        }
        case Tool::Radio: {
            QString on = s.exportValue;
            if (on.isEmpty()) on = "Choice" + QString::number(pdf_array_len(ctx, pdf_dict_get(ctx, parent, PDF_NAME(Kids))));
            pdf_dict_put_name(ctx, w, PDF_NAME(AS), "Off");
            pdf_dict_put_text_string(ctx, mk, PDF_NAME(CA), "l");
            buttonAppearance(ctx, doc, w, true, on, W, H);
            break;
        }
        default: break;
        }
        (void)field; (void)plainText;
        pdf_array_push(ctx, annots, w);
        result = pdf_to_num(ctx, w);
    }
    fz_always(ctx) { pdf_drop_obj(ctx, w); pdf_drop_obj(ctx, parent); }
    fz_catch(ctx) fz_rethrow(ctx);
    // appearance streams for text / choice / push button come from MuPDF
    if (s.tool != Tool::Checkbox && s.tool != Tool::Radio) {
        PdfDoc::PageRef ref(d, s.page);
        for (pdf_annot* x = pdf_first_widget(ctx, ref.pdfPage()); x; x = pdf_next_widget(ctx, x))
            if (pdf_to_num(ctx, pdf_annot_obj(ctx, x)) == result) { pdf_dirty_annot(ctx, x); pdf_update_annot(ctx, x); break; }
    }
    return result;
}
} // namespace

qint64 createField(PdfDoc& d, const FieldSpec& s) {
    qint64 id = 0;
    d.edit(QObject::tr("Create field"), [&] { guard(d.ctx(), [&] { id = createOne(d, s); }); }, {s.page});
    return id;
}
QVector<qint64> createFields(PdfDoc& d, const QVector<FieldSpec>& specs, const QString& label) {
    QVector<qint64> ids;
    QList<int> pages;
    for (auto& s : specs) if (!pages.contains(s.page)) pages << s.page;
    d.edit(label.isEmpty() ? QObject::tr("Create fields") : label, [&] {
        for (auto& s : specs) guard(d.ctx(), [&] { ids << createOne(d, s); });
    }, pages);
    return ids;
}

int createAndFill(PdfDoc& d, const QVector<FieldSpec>& specs, const QVector<Fill>& fills, const QString& label, QVector<qint64>* idsOut) {
    const QVector<FillTodo> todo = buildTodo(d, fills);
    if (specs.isEmpty() && todo.isEmpty()) return 0;
    QList<int> pages;
    for (auto& s : specs) if (!pages.contains(s.page)) pages << s.page;
    for (auto& t : todo) if (!pages.contains(t.f.page)) pages << t.f.page;
    int n = 0;
    QVector<qint64> ids;
    d.edit(label.isEmpty() ? QObject::tr("Fill fields") : label, [&] {
        for (auto& s : specs) {
            qint64 id = 0;
            guard(d.ctx(), [&] { id = createOne(d, s); });
            ids << id;
            if (!id || s.value.isEmpty()) continue;
            if (auto f = findField(d, id)) {
                QVector<FillTodo> one{{*f, s.value}};
                n += applyTodo(d, one);
            }
        }
        n += applyTodo(d, todo);
    }, pages);
    if (idsOut) *idsOut = ids;
    return n;
}

void updateField(PdfDoc& d, qint64 id, const FieldPatch& p) {
    auto cur = findField(d, id);
    if (!cur) return;
    d.edit(QObject::tr("Edit field"), [&] {
        guard(d.ctx(), [&] {
            withWidget(d, id, cur->page, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int) {
                pdf_obj* wo = pdf_annot_obj(ctx, w);
                pdf_obj* fo = fieldDict(ctx, wo);
                int ff = pdf_field_flags(ctx, fo);
                auto setFlag = [&](int bit, bool on) { ff = on ? (ff | bit) : (ff & ~bit); };
                if (p.tooltip) {
                    if (p.tooltip->isEmpty()) pdf_dict_del(ctx, fo, PDF_NAME(TU));
                    else pdf_dict_put_text_string(ctx, fo, PDF_NAME(TU), p.tooltip->toUtf8().constData());
                }
                if (p.required) setFlag(PDF_FIELD_IS_REQUIRED, *p.required);
                if (p.readOnly) setFlag(PDF_FIELD_IS_READ_ONLY, *p.readOnly);
                if (p.multiline && cur->type == FieldType::Text) setFlag(PDF_TX_FIELD_IS_MULTILINE, *p.multiline);
                if (p.asDropdown && (cur->type == FieldType::Combo || cur->type == FieldType::List)) setFlag(PDF_CH_FIELD_IS_COMBO, *p.asDropdown);
                pdf_dict_put_int(ctx, fo, PDF_NAME(Ff), ff);
                if (p.maxLen) {
                    if (*p.maxLen > 0) pdf_dict_put_int(ctx, fo, PDF_NAME(MaxLen), *p.maxLen);
                    else pdf_dict_del(ctx, fo, PDF_NAME(MaxLen));
                }
                if (p.options) {
                    pdf_obj* opt = pdf_dict_put_array(ctx, fo, PDF_NAME(Opt), int(p.options->size()));
                    for (const auto& o : *p.options) {
                        pdf_obj* pair = pdf_array_push_array(ctx, opt, 2);
                        pdf_array_push_text_string(ctx, pair, o.value.toUtf8().constData());
                        pdf_array_push_text_string(ctx, pair, (o.label.isEmpty() ? o.value : o.label).toUtf8().constData());
                    }
                }
                if (p.caption) pdf_field_set_button_caption(ctx, fo, p.caption->toUtf8().constData());
                if (cur->type != FieldType::Checkbox && cur->type != FieldType::Radio) { pdf_dirty_annot(ctx, w); pdf_update_annot(ctx, w); }
            });
        });
    }, {cur->page});
}

bool renameField(PdfDoc& d, qint64 id, const QString& newName, QString* err) {
    auto cur = findField(d, id);
    if (!cur) return false;
    QString fresh = newName.trimmed();
    if (fresh.isEmpty()) { if (err) *err = QObject::tr("Give the field a name"); return false; }
    if (fresh.contains('.')) { if (err) *err = QObject::tr("The name cannot contain a dot"); return false; }
    QString prefix = cur->name.contains('.') ? cur->name.left(cur->name.lastIndexOf('.') + 1) : QString();
    QString full = prefix + fresh;
    if (full != cur->name && takenNames(d).contains(full)) { if (err) *err = QObject::tr("A field named \"%1\" already exists").arg(full); return false; }
    d.edit(QObject::tr("Rename field"), [&] {
        guard(d.ctx(), [&] {
            withWidget(d, id, cur->page, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int) {
                pdf_dict_put_text_string(ctx, fieldDict(ctx, pdf_annot_obj(ctx, w)), PDF_NAME(T), fresh.toUtf8().constData());
            });
        });
    }, {cur->page});
    return true;
}

void moveWidget(PdfDoc& d, qint64 id, const QRectF& pageRect) {
    auto cur = findField(d, id);
    if (!cur) return;
    d.edit(QObject::tr("Move field"), [&] {
        guard(d.ctx(), [&] {
            withWidget(d, id, cur->page, [&](fz_context* ctx, pdf_page*, pdf_annot* w, int) {
                pdf_set_annot_rect(ctx, w, toFz(pageRect));
                if (cur->type != FieldType::Checkbox && cur->type != FieldType::Radio) { pdf_dirty_annot(ctx, w); pdf_update_annot(ctx, w); }
            });
        });
    }, {cur->page});
}

void deleteWidget(PdfDoc& d, qint64 id) {
    auto cur = findField(d, id);
    if (!cur) return;
    d.edit(QObject::tr("Delete field"), [&] {
        guard(d.ctx(), [&] {
            fz_context* ctx = d.ctx();
            pdf_document* doc = d.pdf();
            withWidget(d, id, cur->page, [&](fz_context*, pdf_page* pp, pdf_annot* w, int) {
                pdf_obj* wo = pdf_annot_obj(ctx, w);
                pdf_obj* af = acroForm(ctx, doc);
                pdf_obj* fields = pdf_dict_get(ctx, af, PDF_NAME(Fields));
                auto drop = [&](pdf_obj* arr, pdf_obj* o) { int i = arr ? pdf_array_find(ctx, arr, o) : -1; if (i >= 0) pdf_array_delete(ctx, arr, i); };
                pdf_obj* parent = pdf_dict_get(ctx, wo, PDF_NAME(Parent));
                if (parent) {
                    pdf_obj* kids = pdf_dict_get(ctx, parent, PDF_NAME(Kids));
                    drop(kids, wo);
                    if (!kids || pdf_array_len(ctx, kids) == 0) {
                        pdf_obj* gp = pdf_dict_get(ctx, parent, PDF_NAME(Parent));
                        if (gp) drop(pdf_dict_get(ctx, gp, PDF_NAME(Kids)), parent);
                        drop(fields, parent);
                    }
                } else drop(fields, wo);
                pdf_delete_annot(ctx, pp, w);
            });
        });
    }, {cur->page});
}

} // namespace folio::fill
