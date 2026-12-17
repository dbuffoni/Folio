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
#include <QToolButton>
#include <QVBoxLayout>

namespace folio {
HomeWidget::HomeWidget(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    setObjectName("home");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(40, 28, 40, 20);
    outer->setSpacing(18);

    auto* head = new QHBoxLayout;
    auto* logo = new QLabel;
    QPixmap pm(56, 56); pm.fill(Qt::transparent);
    { QSvgRenderer r(QStringLiteral(":/logo.svg")); QPainter p(&pm); r.render(&p); }
    logo->setPixmap(pm);
    auto* title = new QLabel(tr("<h2 style='margin:0'>Folio</h2><span>Everyday PDF editing, entirely on your device.</span>"));
    head->addWidget(logo); head->addSpacing(8); head->addWidget(title, 1);
    auto* open = new QPushButton(icons::get("folder-open"), tr("Open…"));
    open->setObjectName("home-open");
    open->setDefault(true);
    connect(open, &QPushButton::clicked, this, &HomeWidget::openDialogRequested);
    head->addWidget(open);
    outer->addLayout(head);

    auto* drop = new QLabel(tr("Drop a PDF here, or press Ctrl+O"));
    drop->setAlignment(Qt::AlignCenter);
    drop->setMinimumHeight(70);
    drop->setStyleSheet("QLabel{border:2px dashed palette(mid);border-radius:10px;color:palette(placeholder-text);}");
    outer->addWidget(drop);

    m_tiles = new QGridLayout;
    m_tiles->setSpacing(10);
    outer->addLayout(m_tiles);

    auto* rh = new QHBoxLayout;
    rh->addWidget(new QLabel(tr("<b>Recent files</b>")));
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Filter recent files"));
    m_filter->setClearButtonEnabled(true);
    m_filter->setMaximumWidth(260);
    rh->addStretch(1); rh->addWidget(m_filter);
    outer->addLayout(rh);
    m_recent = new QListWidget;
    m_recent->setObjectName("home-recent");
    m_recent->setAlternatingRowColors(true);
    m_recent->setFrameShape(QFrame::NoFrame);
    outer->addWidget(m_recent, 1);
    connect(m_filter, &QLineEdit::textChanged, this, &HomeWidget::refreshRecent);
    connect(m_recent, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { emit openRequested(it->data(Qt::UserRole).toString()); });
    connect(m_recent, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) { emit openRequested(it->data(Qt::UserRole).toString()); });
    refreshRecent();
}

void HomeWidget::addTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run) {
    auto* b = new QToolButton;
    b->setObjectName("tile-" + id);
    b->setText(title);
    b->setIcon(icons::get(icon));
    b->setIconSize(QSize(28, 28));
    b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    b->setMinimumSize(120, 84);
    b->setAutoRaise(false);
    connect(b, &QToolButton::clicked, this, [run] { run(); });
    m_tiles->addWidget(b, 0, m_tileCount++);
}

void HomeWidget::refreshRecent() {
    m_recent->clear();
    const QString f = m_filter->text();
    for (const auto& r : settings::recentFiles()) {
        QFileInfo fi(r.path);
        if (!f.isEmpty() && !fi.fileName().contains(f, Qt::CaseInsensitive)) continue;
        auto* it = new QListWidgetItem(icons::get("file-text"), fi.fileName() + QStringLiteral("\n") + fi.absolutePath() + QStringLiteral("  ·  ") + QDateTime::fromSecsSinceEpoch(r.opened).toString(Qt::TextDate));
        it->setData(Qt::UserRole, r.path);
        if (!fi.exists()) { it->setFlags(it->flags() & ~Qt::ItemIsEnabled); it->setToolTip(tr("File not found")); }
        m_recent->addItem(it);
    }
}

void HomeWidget::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void HomeWidget::dropEvent(QDropEvent* e) { for (const QUrl& u : e->mimeData()->urls()) if (u.isLocalFile()) emit openRequested(u.toLocalFile()); }
}
