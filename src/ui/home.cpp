#include "ui/home.h"
#include "ui/icons.h"
#include "ui/settings.h"
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QDateTime>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QSvgRenderer>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QHBoxLayout>
#include <QLocale>
#include <QVBoxLayout>

namespace folio {
namespace {
// Recent-file row: file glyph, bold name, muted folder and date on the right.
class RecentDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return QSize(100, 58); }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QPalette& pal = opt.palette;
        const bool enabled = opt.state & QStyle::State_Enabled;
        QRect r = opt.rect.adjusted(2, 1, -2, -1);
        if (opt.state & QStyle::State_Selected) { QColor c = pal.color(QPalette::Highlight); c.setAlpha(60); p->setBrush(c); p->setPen(Qt::NoPen); p->drawRoundedRect(r, 8, 8); }
        else if (opt.state & QStyle::State_MouseOver) { QColor c = pal.color(QPalette::WindowText); c.setAlpha(16); p->setBrush(c); p->setPen(Qt::NoPen); p->drawRoundedRect(r, 8, 8); }
        QRect badge(r.left() + 10, r.top() + (r.height() - 36) / 2, 36, 36);
        QColor bg = pal.color(QPalette::Highlight); bg.setAlpha(36);
        p->setBrush(bg); p->setPen(Qt::NoPen); p->drawRoundedRect(badge, 8, 8);
        QIcon ic = qvariant_cast<QIcon>(idx.data(Qt::DecorationRole));
        ic.paint(p, badge.adjusted(8, 8, -8, -8), Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        const QString name = idx.data(Qt::DisplayRole).toString(), dir = idx.data(Qt::UserRole + 1).toString(), when = idx.data(Qt::UserRole + 2).toString();
        QFont bold = opt.font; bold.setWeight(QFont::DemiBold);
        const int left = badge.right() + 14;
        QFontMetrics fmB(bold), fm(opt.font);
        const int whenW = fm.horizontalAdvance(when);
        QRect nameR(left, r.top() + 9, r.right() - left - whenW - 24, fmB.height());
        p->setFont(bold); p->setPen(pal.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
        p->drawText(nameR, Qt::AlignLeft | Qt::AlignVCenter, fmB.elidedText(name, Qt::ElideMiddle, nameR.width()));
        QRect dirR(left, nameR.bottom() + 3, r.right() - left - 12, fm.height());
        p->setFont(opt.font); p->setPen(pal.color(QPalette::PlaceholderText));
        p->drawText(dirR, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(dir, Qt::ElideMiddle, dirR.width()));
        p->drawText(QRect(r.right() - whenW - 12, nameR.top(), whenW, nameR.height()), Qt::AlignRight | Qt::AlignVCenter, when);
        p->restore();
    }
};
}

HomeWidget::HomeWidget(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    setObjectName("home");
    auto* page = new QHBoxLayout(this);                 // centred column, readable on any window size
    page->setContentsMargins(32, 0, 32, 0);
    page->addStretch(1);
    auto* col = new QWidget;
    col->setMaximumWidth(920);
    col->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    page->addWidget(col, 100);
    page->addStretch(1);
    auto* outer = new QVBoxLayout(col);
    outer->setContentsMargins(0, 36, 0, 24);
    outer->setSpacing(22);

    auto* head = new QHBoxLayout;
    head->setSpacing(16);
    auto* logo = new QLabel;
    const qreal dpr = devicePixelRatioF();
    QPixmap pm(QSize(56, 56) * dpr); pm.setDevicePixelRatio(dpr); pm.fill(Qt::transparent);
    { QSvgRenderer r(QStringLiteral(":/logo.svg")); QPainter p(&pm); r.render(&p, QRectF(0, 0, 56, 56)); }
    logo->setPixmap(pm);
    logo->setFixedSize(56, 56);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    auto* title = new QLabel(tr("Folio")); title->setObjectName("home-title");
    auto* sub = new QLabel(tr("Everyday PDF editing, entirely on your device.")); sub->setObjectName("home-sub");
    titles->addWidget(title); titles->addWidget(sub);
    head->addWidget(logo); head->addLayout(titles, 1);
    auto* open = new QPushButton(icons::get("folder-open"), tr("Open a PDF…"));
    open->setObjectName("home-open");
    open->setProperty("primary", true);
    open->setDefault(true);
    open->setIconSize(QSize(18, 18));
    open->setToolTip(tr("Open a PDF (Ctrl+O)"));
    open->setMinimumHeight(38);
    connect(open, &QPushButton::clicked, this, &HomeWidget::openDialogRequested);
    head->addWidget(open, 0, Qt::AlignVCenter);
    outer->addLayout(head);

    auto* tl = new QLabel(tr("START A TASK")); tl->setObjectName("section");
    outer->addWidget(tl);
    m_tiles = new QGridLayout;
    m_tiles->setSpacing(12);
    m_tiles->setSizeConstraint(QLayout::SetMinimumSize);
    outer->addLayout(m_tiles);

    auto* rh = new QHBoxLayout;
    auto* rl = new QLabel(tr("RECENT FILES")); rl->setObjectName("section");
    rh->addWidget(rl);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Filter recent files"));
    m_filter->setClearButtonEnabled(true);
    m_filter->setMaximumWidth(240);
    m_filter->addAction(icons::get("search"), QLineEdit::LeadingPosition);
    rh->addStretch(1); rh->addWidget(m_filter);
    outer->addLayout(rh);
    m_recent = new QListWidget;
    m_recent->setObjectName("home-recent");
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setMouseTracking(true);
    m_recent->setMinimumHeight(120);
    m_recent->setItemDelegate(new RecentDelegate(m_recent));
    m_recent->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    outer->addWidget(m_recent, 1);
    m_empty = new QLabel(tr("No recent files yet.\nOpen a PDF, or drop one anywhere in this window."));
    m_empty->setObjectName("home-empty");
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setForegroundRole(QPalette::PlaceholderText);
    m_empty->setParent(m_recent->viewport());
    connect(m_filter, &QLineEdit::textChanged, this, &HomeWidget::refreshRecent);
    connect(m_recent, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { emit openRequested(it->data(Qt::UserRole).toString()); });
    connect(m_recent, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) { emit openRequested(it->data(Qt::UserRole).toString()); });
    refreshRecent();
}

void HomeWidget::addTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run) {
    auto* b = new QToolButton;
    b->setObjectName("tile-" + id);
    b->setProperty("tile", true);
    b->setText(title);
    b->setIcon(icons::get(icon));
    b->setIconSize(QSize(22, 22));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    b->setMinimumHeight(56);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoRaise(false);
    connect(b, &QToolButton::clicked, this, [run] { run(); });
    const int cols = 3;
    m_tiles->addWidget(b, m_tileCount / cols, m_tileCount % cols);
    ++m_tileCount;
}

void HomeWidget::refreshRecent() {
    m_recent->clear();
    const QString f = m_filter->text();
    for (const auto& r : settings::recentFiles()) {
        QFileInfo fi(r.path);
        if (!f.isEmpty() && !fi.fileName().contains(f, Qt::CaseInsensitive)) continue;
        auto* it = new QListWidgetItem(icons::get("file-text"), fi.fileName());
        it->setData(Qt::UserRole, r.path);
        it->setData(Qt::UserRole + 1, fi.absolutePath());
        it->setData(Qt::UserRole + 2, QLocale().toString(QDateTime::fromSecsSinceEpoch(r.opened), QLocale::ShortFormat));
        it->setToolTip(r.path);
        if (!fi.exists()) { it->setFlags(it->flags() & ~Qt::ItemIsEnabled); it->setToolTip(tr("File not found")); }
        m_recent->addItem(it);
    }
    m_empty->setVisible(m_recent->count() == 0);
    m_empty->resize(m_recent->viewport()->size());
}

void HomeWidget::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (m_empty) m_empty->resize(m_recent->viewport()->size());
}

void HomeWidget::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void HomeWidget::dropEvent(QDropEvent* e) { for (const QUrl& u : e->mimeData()->urls()) if (u.isLocalFile()) emit openRequested(u.toLocalFile()); }
}
