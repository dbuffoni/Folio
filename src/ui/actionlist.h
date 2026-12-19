// ActionList: the one model behind every menu, toolbar and context menu. It replaces QMenu/QToolBar for features:
//
//   auto* open = w.addCommand("file.open", tr("&Open…"), "folder-open", QKeySequence::Open, w.menu("file"), false);
//   w.toolbar(Mode::View)->addAction(open);       // same QAction in a menu and a toolbar
//   ActionList* sub = list->addMenu(tr("Open &recent"));   sub->aboutToShow → fill it lazily
//
// QML renders it (see qml/ActionBar.qml, qml/ActionMenu.qml). Items: action, separator, submenu, custom QML item.
// Extra QAction properties understood by the toolbar: "iconName" (Lucide name), "labelPriority" (int, default 5;
// lower loses its label first), "iconOnly" (bool, never a label), "primary" (bool, filled accent button),
// "tooltip" (otherwise text + shortcut), "group" (QActionGroup like exclusivity is up to the feature).
#pragma once
#include <QAbstractListModel>
#include <QAction>
#include <QKeySequence>
#include <QQmlEngine>
#include <QUrl>
#include <functional>

namespace folio {

class ActionList : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QString iconName READ iconName WRITE setIconName NOTIFY titleChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    QML_ELEMENT
    QML_UNCREATABLE("created in C++")
public:
    enum Role { KindRole = Qt::UserRole + 1, TextRole, IconRole, ShortcutRole, EnabledRole, CheckedRole, CheckableRole, TipRole,
                PriorityRole, IconOnlyRole, PrimaryRole, ActionRole, SubmenuRole, UrlRole, ControllerRole, VisibleRole, IdRole, LabelRole, SeqRole };
    enum class Kind { Action, Separator, Menu, Custom };

    explicit ActionList(QObject* parent = nullptr) : QAbstractListModel(parent) {}
    ActionList(const QString& title, QObject* parent = nullptr) : QAbstractListModel(parent), m_title(title) {}

    // ---- building (QMenu / QToolBar compatible) ----
    QAction* addAction(QAction* a);
    QAction* addAction(const QString& text, const QString& iconName, std::function<void()> fn);
    QAction* addAction(const QString& text, QObject* ctx, std::function<void()> fn);   // QMenu::addAction(text, receiver, fn)
    void addSeparator();
    void addSubmenu(ActionList* existing);                                          // shares `existing` (no re-parenting)
    ActionList* addMenu(const QString& title, const QString& iconName = {});         // submenu / dropdown button
    ActionList* addMenu(QAction* menuAction, ActionList* sub);                       // a submenu with its own action (enabled, tooltip)
    /// A QML component shown inline (toolbar: after the buttons; menu: as a row). `controller` is handed to the item.
    void addCustom(const QString& id, const QUrl& qml, QObject* controller = nullptr);
    void insertAction(QAction* before, QAction* a);
    void removeAction(QAction* a);
    void clear();
    /// Moves top-level actions whose object name starts with one of `prefixes` into a sub-menu per group (created at the position of its
    /// first member); separators are dropped. Used to keep a long menu (Tools) readable.
    struct Group { QString title, icon; QStringList prefixes; };
    void regroup(const QList<Group>& groups);
    QList<QAction*> actions() const;
    bool isEmpty() const { return m_items.isEmpty(); }
    QString title() const { return m_title; }
    void setTitle(const QString& t) { if (t != m_title) { m_title = t; emit titleChanged(); } }
    QString iconName() const { return m_icon; }
    void setIconName(const QString& n) { m_icon = n; emit titleChanged(); }

    /// Called by QML right before a menu opens: lets features rebuild dynamic content (recent files...).
    Q_INVOKABLE void prepare() { emit aboutToShow(); }
    Q_INVOKABLE void trigger(int row);

    // ---- QAbstractListModel ----
    int rowCount(const QModelIndex& = {}) const override { return m_items.size(); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    static QString plainText(QString t);                       // strips '&' mnemonics
    static QString toolbarText(const QAction* a);              // short label: iconText, else text without "…" and "(note)"

signals:
    void aboutToShow();
    void titleChanged();
    void countChanged();

private:
    struct Item { Kind kind; QPointer<QAction> action; ActionList* sub = nullptr; QString id; QUrl url; QPointer<QObject> controller; };
    void watch(QAction* a);
    int rowOf(QAction* a) const;
    QList<Item> m_items;
    QString m_title, m_icon;
};
} // namespace folio
