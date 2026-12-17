#include "features/organise_dialogs.h"
#include "core/organise_export.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace folio {

PdfDoc* openPdfAsking(QWidget* parent, const QString& path, bool quiet) {
    QString err, pw;
    bool need = false;
    for (int attempt = 0; attempt < 4; ++attempt) {
        PdfDoc* d = PdfDoc::open(path, pw, &err, &need);
        if (d) return d;
        if (!need) break;
        if (quiet || qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS")) return nullptr;
        bool ok = false;
        pw = QInputDialog::getText(parent, QObject::tr("Password required"),
                                   attempt ? QObject::tr("Wrong password. Enter the password for %1").arg(QFileInfo(path).fileName())
                                           : QObject::tr("Enter the password for %1").arg(QFileInfo(path).fileName()),
                                   QLineEdit::Password, {}, &ok);
        if (!ok) return nullptr;
    }
    if (!quiet && !qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS"))
        QMessageBox::warning(parent, QObject::tr("Folio"), QObject::tr("Folio could not open “%1”.").arg(QFileInfo(path).fileName()), QMessageBox::Ok);
    return nullptr;
}

// ------------------------------------------------------------------ FilePicker
FilePicker::FilePicker(const QString& title, const QString& filter, QWidget* parent) : QWidget(parent), m_title(title), m_filter(filter) {
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    m_edit = new QLineEdit;
    m_edit->setClearButtonEnabled(true);
    auto* b = new QPushButton(tr("Browse…"));
    l->addWidget(m_edit, 1);
    l->addWidget(b);
    setFocusProxy(m_edit);
    connect(b, &QPushButton::clicked, this, [this] {
        QString f = QFileDialog::getOpenFileName(this, m_title, m_edit->text(), m_filter);
        if (!f.isEmpty()) setPath(f);
    });
    connect(m_edit, &QLineEdit::editingFinished, this, [this] { emit pathChanged(m_edit->text()); });
}
QString FilePicker::path() const { return m_edit->text().trimmed(); }
void FilePicker::setPath(const QString& p) { m_edit->setText(p); emit pathChanged(p); }

// ------------------------------------------------------------------ blank pages
BlankPageDialog::BlankPageDialog(PdfDoc* doc, const QList<int>& sel, QWidget* parent) : QDialog(parent), m_doc(doc), m_sel(sel) {
    setWindowTitle(tr("Insert blank pages"));
    auto* form = new QFormLayout(this);
    m_pos = new QComboBox;
    if (!sel.isEmpty()) { m_pos->addItem(tr("After the selected pages"), 0); m_pos->addItem(tr("Before the selected pages"), 1); }
    m_pos->addItem(tr("At the start"), 2);
    m_pos->addItem(tr("At the end"), 3);
    form->addRow(tr("Position"), m_pos);
    m_count = new QSpinBox; m_count->setRange(1, 500); m_count->setValue(1);
    form->addRow(tr("Number of pages"), m_count);
    m_size = new QComboBox;
    m_size->addItem(tr("Same as neighbouring page"), int(organise::PaperSize::SameAsNeighbour));
    m_size->addItem(QStringLiteral("A4"), int(organise::PaperSize::A4));
    m_size->addItem(tr("Letter"), int(organise::PaperSize::Letter));
    m_size->addItem(QStringLiteral("A3"), int(organise::PaperSize::A3));
    m_size->addItem(QStringLiteral("A5"), int(organise::PaperSize::A5));
    m_size->addItem(tr("Legal"), int(organise::PaperSize::Legal));
    m_size->addItem(tr("Custom…"), int(organise::PaperSize::Custom));
    form->addRow(tr("Page size"), m_size);
    auto* cw = new QWidget; auto* cl = new QHBoxLayout(cw); cl->setContentsMargins(0, 0, 0, 0);
    m_w = new QDoubleSpinBox; m_w->setRange(10, 5000); m_w->setValue(210); m_w->setSuffix(tr(" mm"));
    m_h = new QDoubleSpinBox; m_h->setRange(10, 5000); m_h->setValue(297); m_h->setSuffix(tr(" mm"));
    cl->addWidget(m_w); cl->addWidget(new QLabel(QStringLiteral("×"))); cl->addWidget(m_h);
    form->addRow(tr("Custom size"), cw);
    m_orient = new QComboBox;
    m_orient->addItem(tr("Portrait"), 0);
    m_orient->addItem(tr("Landscape"), 1);
    form->addRow(tr("Orientation"), m_orient);
    auto syncEnabled = [this] {
        auto p = organise::PaperSize(m_size->currentData().toInt());
        m_w->setEnabled(p == organise::PaperSize::Custom);
        m_h->setEnabled(p == organise::PaperSize::Custom);
        m_orient->setEnabled(p != organise::PaperSize::SameAsNeighbour);
    };
    connect(m_size, qOverload<int>(&QComboBox::currentIndexChanged), this, syncEnabled);
    syncEnabled();
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}
int BlankPageDialog::insertAt() const {
    switch (m_pos->currentData().toInt()) {
    case 0: return organise::afterSelection(m_sel, m_doc->pageCount());
    case 1: return organise::beforeSelection(m_sel);
    case 2: return 0;
    default: return m_doc->pageCount();
    }
}
int BlankPageDialog::count() const { return m_count->value(); }
QSizeF BlankPageDialog::pageSize() const {
    int at = insertAt(), n = m_doc->pageCount();
    int nb = std::clamp(at > 0 ? at - 1 : 0, 0, n - 1);        // neighbour = the page before the insertion point
    return organise::blankPageSize(organise::PaperSize(m_size->currentData().toInt()), m_doc->pageSize(nb), m_orient->currentData().toInt() == 1,
                                   QSizeF(m_w->value() * 72 / 25.4, m_h->value() * 72 / 25.4));
}

// ------------------------------------------------------------------ insert / replace from another PDF
PagePickDialog::PagePickDialog(Kind kind, PdfDoc* target, const QList<int>& sel, QWidget* parent)
    : QDialog(parent), m_kind(kind), m_target(target), m_sel(sel) {
    setWindowTitle(kind == Kind::Insert ? tr("Insert pages from a PDF") : tr("Replace pages with pages from a PDF"));
    auto* form = new QFormLayout(this);
    m_file = new FilePicker(tr("Choose a PDF"), tr("PDF documents (*.pdf)"));
    form->addRow(tr("File"), m_file);
    m_info = new QLabel;
    form->addRow(QString(), m_info);
    m_range = new QLineEdit;
    m_range->setPlaceholderText(tr("All pages, or e.g. 1-3,7,10-"));
    form->addRow(tr("Pages"), m_range);
    if (kind == Kind::Insert) {
        m_pos = new QComboBox;
        if (!sel.isEmpty()) { m_pos->addItem(tr("After the selected pages"), 0); m_pos->addItem(tr("Before the selected pages"), 1); }
        m_pos->addItem(tr("At the start"), 2);
        m_pos->addItem(tr("At the end"), 3);
        m_pos->addItem(tr("Before page number…"), 4);
        m_before = new QSpinBox; m_before->setRange(1, std::max(1, target->pageCount() + 1)); m_before->setValue(1); m_before->setEnabled(false);
        auto* pw = new QWidget; auto* pl = new QHBoxLayout(pw); pl->setContentsMargins(0, 0, 0, 0);
        pl->addWidget(m_pos, 1); pl->addWidget(m_before);
        form->addRow(tr("Position"), pw);
        connect(m_pos, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { m_before->setEnabled(m_pos->currentData().toInt() == 4); });
    } else {
        form->addRow(QString(), new QLabel(tr("%n selected page(s) will be replaced by the pages chosen above.", nullptr, int(sel.size()))));
    }
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(m_buttons);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_file, &FilePicker::pathChanged, this, [this](const QString& p) {
        m_src.reset();
        if (!p.isEmpty()) m_src.reset(openPdfAsking(this, p));
        validate();
    });
    connect(m_range, &QLineEdit::textChanged, this, [this] { validate(); });
    validate();
}
void PagePickDialog::setFile(const QString& path) { m_file->setPath(path); }
void PagePickDialog::validate() {
    bool ok = false;
    if (!m_src) { m_info->setText(m_file->path().isEmpty() ? tr("Choose a PDF file.") : tr("This file cannot be opened.")); }
    else {
        QString err;
        ok = organise::parseRanges(m_range->text(), m_src->pageCount(), &m_pages, &err);
        m_info->setText(ok ? tr("%n page(s) will be used (the file has %1).", nullptr, int(m_pages.size())).arg(m_src->pageCount()) : err);
    }
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}
int PagePickDialog::insertAt() const {
    int n = m_target->pageCount();
    if (!m_pos) return n;
    switch (m_pos->currentData().toInt()) {
    case 0: return organise::afterSelection(m_sel, n);
    case 1: return organise::beforeSelection(m_sel);
    case 2: return 0;
    case 3: return n;
    default: return std::clamp(m_before->value() - 1, 0, n);
    }
}

// ------------------------------------------------------------------ extract
ExtractDialog::ExtractDialog(int pages, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Extract pages"));
    auto* l = new QVBoxLayout(this);
    l->addWidget(new QLabel(tr("Extract %n selected page(s) into a new document.", nullptr, pages)));
    m_tab = new QRadioButton(tr("Open in a new tab"));
    m_file = new QRadioButton(tr("Save as a file…"));
    m_tab->setChecked(true);
    l->addWidget(m_tab); l->addWidget(m_file);
    m_remove = new QCheckBox(tr("Remove the pages from this document"));
    l->addWidget(m_remove);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    l->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}
bool ExtractDialog::toNewTab() const { return m_tab->isChecked(); }
bool ExtractDialog::removeFromSource() const { return m_remove->isChecked(); }

// ------------------------------------------------------------------ crop
class CropPreview : public QWidget {
    Q_OBJECT
public:
    CropPreview(PdfDoc* doc, int page, QWidget* parent = nullptr) : QWidget(parent), m_doc(doc), m_page(page) {
        setMinimumSize(260, 340);
        setCursor(Qt::CrossCursor);
        setObjectName("crop-preview");
        m_size = doc->pageSize(page);
    }
    QRectF rect() const { return m_rect; }           // page space
    void setRect(const QRectF& r) { m_rect = r; update(); }
    QSizeF pageSize() const { return m_size; }
    QRectF toWidget(const QRectF& r) const { QRectF t = target(); double s = t.width() / m_size.width(); return QRectF(t.x() + r.x() * s, t.y() + r.y() * s, r.width() * s, r.height() * s); }
    QPointF toPage(const QPointF& p) const { QRectF t = target(); double s = m_size.width() / t.width(); return QPointF((p.x() - t.x()) * s, (p.y() - t.y()) * s); }
signals:
    void rectDrawn(const QRectF& pageRect);
protected:
    QRectF target() const {
        QRectF a = QRectF(rect()).adjusted(8, 8, -8, -8);
        double s = std::min(a.width() / m_size.width(), a.height() / m_size.height());
        QSizeF sz(m_size.width() * s, m_size.height() * s);
        return QRectF(a.center().x() - sz.width() / 2, a.center().y() - sz.height() / 2, sz.width(), sz.height());
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QRectF t = target();
        if (m_img.isNull() || m_imgSize != t.size().toSize()) {
            RenderOptions ro; ro.scale = t.width() * devicePixelRatioF() / m_size.width();
            try { m_img = m_doc->render(m_page, ro); } catch (...) { m_img = QImage(); }
            m_img.setDevicePixelRatio(devicePixelRatioF());
            m_imgSize = t.size().toSize();
        }
        if (!m_img.isNull()) p.drawImage(t.topLeft(), m_img);
        QRectF c = toWidget(m_rect.isNull() ? QRectF(QPointF(0, 0), m_size) : m_rect);
        QColor shade = palette().color(QPalette::Shadow); shade.setAlpha(110);
        QPainterPath outer; outer.addRect(t);
        QPainterPath inner; inner.addRect(c);
        p.fillPath(outer.subtracted(inner), shade);
        p.setPen(QPen(palette().color(QPalette::Highlight), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(c);
    }
    void mousePressEvent(QMouseEvent* e) override { m_a = toPage(e->position()); m_drawing = true; }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!m_drawing) return;
        QPointF b = toPage(e->position());
        QRectF r = QRectF(m_a, b).normalized().intersected(QRectF(QPointF(0, 0), m_size));
        m_rect = r; update();
        emit rectDrawn(r);
    }
    void mouseReleaseEvent(QMouseEvent*) override { m_drawing = false; }
private:
    PdfDoc* m_doc; int m_page; QSizeF m_size; QRectF m_rect;
    QImage m_img; QSize m_imgSize; QPointF m_a; bool m_drawing = false;
};

CropDialog::CropDialog(PdfDoc* doc, const QList<int>& sel, QWidget* parent) : QDialog(parent), m_doc(doc), m_sel(sel) {
    setWindowTitle(tr("Crop pages"));
    auto* h = new QHBoxLayout(this);
    int page = sel.isEmpty() ? 0 : sel.first();
    m_preview = new CropPreview(doc, page);
    h->addWidget(m_preview, 1);
    auto* right = new QVBoxLayout;
    h->addLayout(right);
    right->addWidget(new QLabel(tr("Draw a rectangle on the page, or enter the margins to remove.\nThe crop only hides the edges (CropBox); nothing is deleted.")));
    auto* form = new QFormLayout;
    right->addLayout(form);
    m_unit = new QComboBox;
    m_unit->addItem(tr("Millimetres"), 25.4 / 72.0);
    m_unit->addItem(tr("Points"), 1.0);
    m_unit->addItem(tr("Inches"), 1.0 / 72.0);
    m_unit->addItem(tr("Centimetres"), 2.54 / 72.0);
    form->addRow(tr("Units"), m_unit);
    const QString names[4] = {tr("Left"), tr("Top"), tr("Right"), tr("Bottom")};
    for (int i = 0; i < 4; ++i) {
        m_m[i] = new QDoubleSpinBox; m_m[i]->setDecimals(2); m_m[i]->setRange(0, 5000);
        m_m[i]->setObjectName(QStringLiteral("margin-%1").arg(i));
        form->addRow(names[i], m_m[i]);
        connect(m_m[i], qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { if (!m_busy) toRect(); });
    }
    m_scope = new QComboBox;
    if (!sel.isEmpty()) m_scope->addItem(tr("Selected pages (%1)").arg(sel.size()), int(Scope::Selection));
    m_scope->addItem(tr("All pages"), int(Scope::All));
    m_scope->addItem(tr("Odd pages"), int(Scope::Odd));
    m_scope->addItem(tr("Even pages"), int(Scope::Even));
    form->addRow(tr("Apply to"), m_scope);
    connect(m_unit, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        // re-express the same margins in the new unit
        QMarginsF pts = margins();
        m_factor = m_unit->currentData().toDouble();
        m_busy = true;
        m_m[0]->setValue(pts.left() * m_factor); m_m[1]->setValue(pts.top() * m_factor);
        m_m[2]->setValue(pts.right() * m_factor); m_m[3]->setValue(pts.bottom() * m_factor);
        m_busy = false;
    });
    connect(m_preview, &CropPreview::rectDrawn, this, [this](const QRectF&) { fromRect(); });
    right->addStretch();
    auto* bb = new QDialogButtonBox;
    auto* ok = bb->addButton(tr("Crop"), QDialogButtonBox::AcceptRole);
    ok->setDefault(true);
    auto* reset = bb->addButton(tr("Remove crop"), QDialogButtonBox::ResetRole);
    bb->addButton(QDialogButtonBox::Cancel);
    right->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(reset, &QPushButton::clicked, this, [this] { m_remove = true; accept(); });
    m_m[0]->setFocus();
}
void CropDialog::fromRect() {
    QRectF r = m_preview->rect(), s(QPointF(0, 0), m_preview->pageSize());
    m_busy = true;
    m_m[0]->setValue(r.left() * m_factor); m_m[1]->setValue(r.top() * m_factor);
    m_m[2]->setValue((s.right() - r.right()) * m_factor); m_m[3]->setValue((s.bottom() - r.bottom()) * m_factor);
    m_busy = false;
}
void CropDialog::toRect() {
    QMarginsF m = margins();
    m_preview->setRect(organise::cropRect(m_preview->pageSize(), m));
}
QMarginsF CropDialog::margins() const {
    double f = m_factor > 0 ? m_factor : 1;
    return QMarginsF(m_m[0]->value() / f, m_m[1]->value() / f, m_m[2]->value() / f, m_m[3]->value() / f);
}
QList<int> CropDialog::pages() const {
    int n = m_doc->pageCount();
    switch (Scope(m_scope->currentData().toInt())) {
    case Scope::Selection: return m_sel;
    case Scope::All: return organise::allPages(n);
    case Scope::Odd: return organise::oddPages(n);
    default: return organise::evenPages(n);
    }
}

// ------------------------------------------------------------------ interleave
InterleaveDialog::InterleaveDialog(const QString& cur, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Interleave two scans"));
    auto* form = new QFormLayout(this);
    form->addRow(new QLabel(tr("Fixes double-sided scans: the front sides and the back sides were scanned in two runs.\nThe result alternates front, back, front, back…")));
    m_a = new FilePicker(tr("Choose the PDF with the front sides"), tr("PDF documents (*.pdf)"));
    m_b = new FilePicker(tr("Choose the PDF with the back sides"), tr("PDF documents (*.pdf)"));
    m_a->setPath(cur);
    form->addRow(tr("Front sides"), m_a);
    form->addRow(tr("Back sides"), m_b);
    m_rev = new QCheckBox(tr("The back sides are in reverse order"));
    m_rev->setChecked(true);
    form->addRow(m_rev);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}
bool InterleaveDialog::reverseBacks() const { return m_rev->isChecked(); }

} // namespace folio
#include "organise_dialogs.moc"
