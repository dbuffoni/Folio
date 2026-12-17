// Profiles editor (SQLite) and the local Auto-fill side panel (no network).
#include "features/fill_ctl.h"
#include "ui/icons.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QToolBar>
#include <QVBoxLayout>

namespace folio::fillsign {
using namespace profile;

namespace {
QString presetName(const QString& k) {
    if (k == "identity") return QObject::tr("Identity");
    if (k == "address") return QObject::tr("Address");
    if (k == "contacts") return QObject::tr("Contacts");
    if (k == "company") return QObject::tr("Company");
    if (k == "bank") return QObject::tr("Bank");
    if (k == "dates") return QObject::tr("Dates");
    return k;
}
}

void editProfilesDialog(QWidget* parent) {
    QDialog dlg(parent);
    dlg.setObjectName("profiles-dialog");
    dlg.setWindowTitle(QObject::tr("Profiles"));
    dlg.resize(760, 480);
    auto* top = new QHBoxLayout(&dlg);
    auto* left = new QVBoxLayout;
    auto* list = new QListWidget; list->setObjectName("profile-list"); list->setAccessibleName(QObject::tr("Profiles"));
    left->addWidget(list);
    auto btn = [&](const QString& text, const char* oname) { auto* b = new QPushButton(text); b->setObjectName(oname); left->addWidget(b); return b; };
    auto* bNew = btn(QObject::tr("&New profile\u2026"), "profile-new");
    auto* bRen = btn(QObject::tr("Re&name\u2026"), "profile-rename");
    auto* bDef = btn(QObject::tr("Make &default"), "profile-default");
    auto* bDel = btn(QObject::tr("&Delete profile"), "profile-delete");
    top->addLayout(left);
    auto* right = new QVBoxLayout;
    auto* table = new QTableWidget(0, 2); table->setObjectName("profile-fields");
    table->setAccessibleName(QObject::tr("Profile fields"));
    table->setHorizontalHeaderLabels({QObject::tr("Label"), QObject::tr("Value")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    auto* msg = new QLabel; msg->setObjectName("profile-message"); msg->setWordWrap(true);
    right->addWidget(table, 1); right->addWidget(msg);
    auto* rb = new QHBoxLayout;
    auto rbtn = [&](const QString& text, const char* oname) { auto* b = new QPushButton(text); b->setObjectName(oname); rb->addWidget(b); return b; };
    auto* bAdd = rbtn(QObject::tr("&Add field\u2026"), "profile-add-field");
    auto* bRem = rbtn(QObject::tr("&Remove field"), "profile-remove-field");
    auto* bUp = rbtn(QObject::tr("Move &up"), "profile-field-up");
    auto* bDn = rbtn(QObject::tr("Move do&wn"), "profile-field-down");
    right->addLayout(rb);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(close, &QDialogButtonBox::clicked, &dlg, &QDialog::accept);
    right->addWidget(close);
    top->addLayout(right, 1);

    QString curId;
    QList<Field> curFields;
    bool loading = false;
    auto loadFields = [&] {
        loading = true;
        table->setRowCount(0);
        curFields.clear();
        if (auto p = profiles().get(curId)) curFields = p->fields;
        for (const auto& f : curFields) {
            int r = table->rowCount(); table->insertRow(r);
            auto* l = new QTableWidgetItem(f.label); l->setToolTip(QObject::tr("Double-click to rename the label"));
            auto* v = new QTableWidgetItem(f.value);
            if (f.sensitive) v->setToolTip(QObject::tr("Sensitive: never sent anywhere"));
            table->setItem(r, 0, l); table->setItem(r, 1, v);
        }
        loading = false;
        for (auto* b : {bAdd, bRem, bUp, bDn}) b->setEnabled(!curId.isEmpty());
    };
    auto loadList = [&](const QString& select) {
        list->clear();
        for (const auto& p : profiles().profiles()) {
            auto* it = new QListWidgetItem(p.isDefault ? QObject::tr("%1 (default)").arg(p.name) : p.name);
            it->setData(Qt::UserRole, p.id); list->addItem(it);
            if (p.id == select) list->setCurrentItem(it);
        }
        if (!list->currentItem() && list->count()) list->setCurrentRow(0);
        curId = list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString();
        for (auto* b : {bRen, bDef, bDel}) b->setEnabled(!curId.isEmpty());
        loadFields();
        invalidateProfile();
    };
    loadList({});
    QObject::connect(list, &QListWidget::currentRowChanged, &dlg, [&](int) {
        curId = list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString();
        for (auto* b : {bRen, bDef, bDel}) b->setEnabled(!curId.isEmpty());
        msg->clear(); loadFields();
    });
    QObject::connect(bNew, &QPushButton::clicked, &dlg, [&] {
        QDialog nd(&dlg); nd.setObjectName("profile-new-dialog"); nd.setWindowTitle(QObject::tr("New profile"));
        auto* l = new QVBoxLayout(&nd);
        auto* name = new QLineEdit; name->setObjectName("profile-new-name"); name->setAccessibleName(QObject::tr("Profile name"));
        l->addWidget(new QLabel(QObject::tr("Name"))); l->addWidget(name);
        l->addWidget(new QLabel(QObject::tr("Start with")));
        QList<QCheckBox*> boxes;
        for (const auto& k : presetKeys()) { auto* c = new QCheckBox(presetName(k)); c->setProperty("key", k); c->setChecked(defaultPresets().contains(k)); l->addWidget(c); boxes << c; }
        auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        QObject::connect(bb, &QDialogButtonBox::accepted, &nd, &QDialog::accept);
        QObject::connect(bb, &QDialogButtonBox::rejected, &nd, &QDialog::reject);
        l->addWidget(bb);
        if (nd.exec() != QDialog::Accepted || name->text().trimmed().isEmpty()) return;
        QStringList keys;
        for (auto* c : boxes) if (c->isChecked()) keys << c->property("key").toString();
        loadList(profiles().create(name->text().trimmed(), keys));
    });
    QObject::connect(bRen, &QPushButton::clicked, &dlg, [&] {
        bool ok = false;
        QString n = QInputDialog::getText(&dlg, QObject::tr("Rename profile"), QObject::tr("Name"), QLineEdit::Normal, list->currentItem()->text(), &ok);
        if (ok && !n.trimmed().isEmpty()) { profiles().rename(curId, n.trimmed()); loadList(curId); }
    });
    QObject::connect(bDef, &QPushButton::clicked, &dlg, [&] { profiles().setDefault(curId); loadList(curId); });
    QObject::connect(bDel, &QPushButton::clicked, &dlg, [&] { profiles().remove(curId); loadList({}); });
    QObject::connect(table, &QTableWidget::itemChanged, &dlg, [&](QTableWidgetItem* it) {
        if (loading || it->row() >= curFields.size()) return;
        const Field& f = curFields[it->row()];
        if (it->column() == 1) {
            QString err = validate(f.type, it->text());
            if (!err.isEmpty()) { msg->setText(QObject::tr("%1: %2").arg(f.label, err)); it->setBackground(QBrush(QColor(255, 220, 220))); it->setForeground(QBrush(Qt::black)); return; }
            msg->clear(); it->setBackground(QBrush());
            profiles().setValue(curId, f.key, it->text());
            curFields[it->row()].value = it->text();
        } else if (!it->text().trimmed().isEmpty()) {
            profiles().changeLabel(curId, f.key, it->text().trimmed(), f.aliases);
            curFields[it->row()].label = it->text().trimmed();
        }
        invalidateProfile();
    });
    QObject::connect(bAdd, &QPushButton::clicked, &dlg, [&] {
        bool ok = false;
        QString n = QInputDialog::getText(&dlg, QObject::tr("Add field"), QObject::tr("Label"), QLineEdit::Normal, {}, &ok);
        if (!ok || n.trimmed().isEmpty()) return;
        profiles().addField(curId, FieldDef{{}, n.trimmed(), "text", {}, false});
        loadFields(); invalidateProfile();
    });
    QObject::connect(bRem, &QPushButton::clicked, &dlg, [&] {
        int r = table->currentRow(); if (r < 0 || r >= curFields.size()) return;
        profiles().removeField(curId, curFields[r].key); loadFields(); invalidateProfile();
    });
    auto move = [&](int dir) {
        int r = table->currentRow(); if (r < 0 || r >= curFields.size()) return;
        profiles().moveField(curId, curFields[r].key, dir); loadFields(); table->setCurrentCell(qBound(0, r + dir, table->rowCount() - 1), 1); invalidateProfile();
    };
    QObject::connect(bUp, &QPushButton::clicked, &dlg, [&] { move(-1); });
    QObject::connect(bDn, &QPushButton::clicked, &dlg, [&] { move(1); });
    dlg.exec();
    invalidateProfile();
}

// ---------------------------------------------------------------------------------------------
namespace {
struct Row {
    bool form = true;
    qint64 fieldId = 0;         // widget id (radio: the widget to switch on)
    int page = 0;
    fill::Area area;
    QString label, type;
    Match m;
    fill::FieldType ftype = fill::FieldType::Text;
};

class AutofillPanel : public QWidget {
public:
    explicit AutofillPanel(FillController* c) : QWidget(nullptr), m_c(c) {
        setObjectName("autofill-panel");
        auto* l = new QVBoxLayout(this);
        auto* title = new QLabel(tr("Auto-fill from your profile")); QFont f = title->font(); f.setBold(true); title->setFont(f);
        m_status = new QLabel; m_status->setObjectName("autofill-status"); m_status->setWordWrap(true);
        m_table = new QTableWidget(0, 4); m_table->setObjectName("autofill-table");
        m_table->setAccessibleName(tr("Proposed values"));
        m_table->setHorizontalHeaderLabels({tr("Use"), tr("Field"), tr("Proposed value"), tr("Match")});
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        m_table->verticalHeader()->hide();
        auto* row = new QHBoxLayout;
        auto* scan = new QPushButton(tr("&Scan")); scan->setObjectName("autofill-scan"); scan->setToolTip(tr("Find the fields of the form and match them to your profile"));
        m_apply = new QPushButton(tr("&Apply selected")); m_apply->setObjectName("autofill-apply");
        auto* prof = new QPushButton(tr("&Edit profile\u2026")); prof->setObjectName("autofill-profile");
        row->addWidget(scan); row->addWidget(m_apply); row->addWidget(prof);
        l->addWidget(title); l->addWidget(m_status); l->addWidget(m_table, 1); l->addLayout(row);
        connect(scan, &QPushButton::clicked, this, [this] { this->scan(); });
        connect(m_apply, &QPushButton::clicked, this, [this] { applySelected(); });
        connect(prof, &QPushButton::clicked, this, [this] { editProfilesDialog(m_c->win); this->scan(); });
        m_apply->setEnabled(false);
    }
    void scan() {
        m_rows.clear();
        m_table->setRowCount(0);
        auto prof = defaultProfile();
        if (!prof) { m_status->setText(tr("Create a profile first (Profiles\u2026).")); m_apply->setEnabled(false); return; }
        PdfDoc* d = m_c->page->doc();
        m_c->form->refreshNow();
        QList<Candidate> cands; QList<Row> rows;
        QSet<QString> seenRadio;
        auto all = m_c->form->allFields();
        for (const auto& f : all) {
            if (!f.fillable()) continue;
            Row r; r.form = true; r.fieldId = f.id; r.page = f.page; r.ftype = f.type;
            r.label = !f.tooltip.isEmpty() ? f.tooltip : f.name.section('.', -1);
            Candidate c; c.ref = QString::number(rows.size()); c.label = r.label;
            switch (f.type) {
            case fill::FieldType::Checkbox: c.fieldType = "checkbox"; break;
            case fill::FieldType::Radio:
                if (seenRadio.contains(f.name)) continue;
                seenRadio << f.name; c.fieldType = "radio";
                for (const auto& g : all) if (g.name == f.name) c.options << g.exportValue;
                break;
            case fill::FieldType::Combo: case fill::FieldType::List:
                c.fieldType = "choice";
                for (const auto& o : f.options) c.options << (o.label.isEmpty() ? o.value : o.label);
                break;
            default: c.fieldType = f.multiline ? "multiline" : "text";
            }
            r.type = c.fieldType;
            cands << c; rows << r;
        }
        // flat areas of the current page (detected locally)
        int cp = m_c->page->view()->currentPage();
        if (all.isEmpty() || true) {
            const auto& areas = m_c->cover->areas(cp);
            for (const auto& a : areas) {
                if (a.label.isEmpty()) continue;
                Row r; r.form = false; r.page = cp; r.area = a; r.label = a.label;
                Candidate c; c.ref = QString::number(rows.size()); c.label = a.label;
                c.fieldType = a.kind == fill::AreaKind::Checkbox ? "checkbox" : "text";
                r.type = c.fieldType;
                cands << c; rows << r;
            }
        }
        auto ms = match(cands, *prof);
        for (int i = 0; i < rows.size(); ++i) {
            rows[i].m = ms[i];
            if (rows[i].m.profileKey.isEmpty() || rows[i].m.value.isEmpty()) continue;
            if (rows[i].type == "checkbox" && rows[i].m.value != "true") continue;
            m_rows << rows[i];
        }
        m_table->blockSignals(true);
        for (const auto& r : m_rows) {
            int i = m_table->rowCount(); m_table->insertRow(i);
            auto* use = new QTableWidgetItem; use->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
            use->setCheckState(r.m.level == "low" ? Qt::Unchecked : Qt::Checked);
            use->setToolTip(tr("Include this field"));
            auto* lab = new QTableWidgetItem(r.form ? r.label : tr("%1 (page %2)").arg(r.label).arg(r.page + 1)); lab->setFlags(Qt::ItemIsEnabled);
            QString shown = r.type == "checkbox" ? tr("\u2713 checked") : r.m.value;
            auto* val = new QTableWidgetItem(shown);
            if (r.type == "checkbox") val->setFlags(Qt::ItemIsEnabled); else val->setFlags(Qt::ItemIsEnabled | Qt::ItemIsEditable | Qt::ItemIsSelectable);
            auto* conf = new QTableWidgetItem(QString("%1% %2").arg(int(r.m.confidence * 100)).arg(r.m.level == "high" ? tr("high") : r.m.level == "medium" ? tr("medium") : tr("low")));
            conf->setFlags(Qt::ItemIsEnabled);
            m_table->setItem(i, 0, use); m_table->setItem(i, 1, lab); m_table->setItem(i, 2, val); m_table->setItem(i, 3, conf);
        }
        m_table->blockSignals(false);
        m_table->resizeColumnToContents(0);
        m_apply->setEnabled(!m_rows.isEmpty());
        m_status->setText(m_rows.isEmpty() ? tr("No fields could be matched to your profile.") : tr("%n field(s) matched. Review and apply.", "", m_rows.size()));
        (void)d;
    }
    int rowCount() const { return m_rows.size(); }
    void applySelected() {
        PdfDoc* d = m_c->page->doc();
        QVector<fill::Fill> fills; QList<fill::CoverAdd> covers;
        for (int i = 0; i < m_rows.size(); ++i) {
            if (m_table->item(i, 0)->checkState() != Qt::Checked) continue;
            const Row& r = m_rows[i];
            QString val = m_table->item(i, 2)->text();
            if (r.form) {
                if (r.type == "checkbox") val = "On";
                else if (r.type == "radio") val = r.m.value;
                fills << fill::Fill{r.fieldId, val};
            } else {
                fill::CoverAdd a; a.page = r.page; a.rect = r.area.rect;
                a.text = r.type == "checkbox" ? QString("X") : val;
                a.style.fontSize = fill::fitFontSize(a.text, r.area.rect.width(), std::min(11.0, std::max(7.0, r.area.rect.height() * 0.8)));
                covers << a;
            }
        }
        int n = 0;
        try {
            // Radio groups: the field id must be the widget whose export value is the choice
            for (auto& f : fills) {
                auto fld = fill::findField(*d, f.id);
                if (fld && fld->type == fill::FieldType::Radio)
                    for (const auto& g : m_c->form->allFields()) if (g.name == fld->name && g.exportValue.compare(f.value, Qt::CaseInsensitive) == 0) { f.id = g.id; f.value = g.exportValue; }
            }
            if (!fills.isEmpty()) n += fill::setValues(*d, fills, tr("Auto-fill"));
            if (!covers.isEmpty()) n += fill::addCoverTexts(*d, covers, tr("Auto-fill")).size();
        } catch (const std::exception& e) { m_c->win->error(tr("Auto-fill failed."), e.what()); return; }
        m_c->form->refreshNow();
        m_status->setText(tr("%n field(s) filled. Undo reverts the whole step.", "", n));
        m_c->win->toast(tr("%n field(s) filled.", "", n), [d] { d->undo(); });
        m_applied = n;
    }
    int applied() const { return m_applied; }
private:
    FillController* m_c;
    QLabel* m_status; QTableWidget* m_table; QPushButton* m_apply;
    QList<Row> m_rows;
    int m_applied = 0;
};
}

QWidget* createAutofillPanel(FillController* c) { return new AutofillPanel(c); }

void installProfileActions(MainWindow& w, QToolBar* tb) {
    QMenu* tools = w.menu("tools");
    auto ks = [](Qt::Key k) { return QKeySequence(Qt::ALT | Qt::SHIFT | k); };
    QAction* prof = w.addCommand("profile.edit", QObject::tr("&Profiles\u2026"), "id-card", ks(Qt::Key_P), tools, false);
    prof->setToolTip(QObject::tr("Edit the profiles used for auto-fill (%1)").arg(ks(Qt::Key_P).toString(QKeySequence::NativeText)));
    QObject::connect(prof, &QAction::triggered, &w, [&w] { editProfilesDialog(&w); });
    QAction* af = w.addCommand("profile.autofill", QObject::tr("A&uto-fill"), "sparkles", ks(Qt::Key_L), tools);
    af->setToolTip(QObject::tr("Fill the form from your default profile (%1)").arg(ks(Qt::Key_L).toString(QKeySequence::NativeText)));
    QObject::connect(af, &QAction::triggered, &w, [&w] {
        auto* c = controller(w.current()); if (!c) return;
        auto* panel = c->page->findChild<QWidget*>("autofill-panel");
        if (!panel) { panel = createAutofillPanel(c); c->page->addInspector("fill-autofill", panel); }
        c->page->showInspector("fill-autofill");
        static_cast<AutofillPanel*>(panel)->scan();
    });
    tb->addAction(af);
    tb->addAction(prof);
}

} // namespace folio::fillsign
