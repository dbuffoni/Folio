#include "ui/actionlist.h"
#include <QRegularExpression>

namespace folio {

QString ActionList::plainText(QString t) {
    t.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    t.remove(QLatin1Char('&'));
    t.replace(QLatin1Char('\x01'), QLatin1Char('&'));
    return t;
}

QString ActionList::toolbarText(const QAction* a) {
    QString t = plainText(a->text());
    if (!a->iconText().isEmpty() && plainText(a->iconText()) != t) return plainText(a->iconText());
    t.remove(QRegularExpression(QStringLiteral("\\s*\\(.*\\)\\s*$")));
    t.remove(QStringLiteral("…")); t.remove(QStringLiteral("..."));
    return t.trimmed();
}

void ActionList::watch(QAction* a) {
    connect(a, &QAction::changed, this, [this, a] {
        const int r = rowOf(a);
        if (r >= 0) emit dataChanged(index(r), index(r));
    });
    connect(a, &QObject::destroyed, this, [this, a] {
        for (int i = 0; i < m_items.size(); ++i) if (m_items[i].action.isNull() && m_items[i].kind == Kind::Action && m_items[i].id == QString::number(quintptr(a))) { beginRemoveRows({}, i, i); m_items.removeAt(i); endRemoveRows(); emit countChanged(); return; }
    });
}

int ActionList::rowOf(QAction* a) const {
    for (int i = 0; i < m_items.size(); ++i) if (m_items[i].action == a) return i;
    return -1;
}

QAction* ActionList::addAction(QAction* a) {
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items.append({Kind::Action, a, nullptr, QString::number(quintptr(a)), {}, nullptr});
    endInsertRows();
    watch(a);
    emit countChanged();
    return a;
}

QAction* ActionList::addAction(const QString& text, const QString& iconName, std::function<void()> fn) {
    auto* a = new QAction(text, this);
    if (!iconName.isEmpty()) a->setProperty("iconName", iconName);
    if (fn) connect(a, &QAction::triggered, this, [fn] { fn(); });
    return addAction(a);
}

QAction* ActionList::addAction(const QString& text, QObject* ctx, std::function<void()> fn) {
    auto* a = new QAction(text, this);
    if (fn) connect(a, &QAction::triggered, ctx ? ctx : this, [fn] { fn(); });
    return addAction(a);
}

void ActionList::addSeparator() {
    if (m_items.isEmpty() || m_items.last().kind == Kind::Separator) return;
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items.append({Kind::Separator, nullptr, nullptr, {}, {}, nullptr});
    endInsertRows();
    emit countChanged();
}

ActionList* ActionList::addMenu(const QString& title, const QString& iconName) {
    auto* sub = new ActionList(title, this);
    sub->m_icon = iconName;
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items.append({Kind::Menu, nullptr, sub, {}, {}, nullptr});
    endInsertRows();
    connect(sub, &ActionList::titleChanged, this, [this, sub] { for (int i = 0; i < m_items.size(); ++i) if (m_items[i].sub == sub) emit dataChanged(index(i), index(i)); });
    emit countChanged();
    return sub;
}

ActionList* ActionList::addMenu(QAction* menuAction, ActionList* sub) {
    sub->setParent(this);
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items.append({Kind::Menu, menuAction, sub, {}, {}, nullptr});
    endInsertRows();
    if (menuAction) watch(menuAction);
    emit countChanged();
    return sub;
}

void ActionList::addSubmenu(ActionList* sub) {
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items.append({Kind::Menu, nullptr, sub, {}, {}, nullptr});
    endInsertRows();
    connect(sub, &ActionList::titleChanged, this, [this, sub] { for (int i = 0; i < m_items.size(); ++i) if (m_items[i].sub == sub) emit dataChanged(index(i), index(i)); });
    emit countChanged();
}

void ActionList::addCustom(const QString& id, const QUrl& qml, QObject* controller) {
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items.append({Kind::Custom, nullptr, nullptr, id, qml, controller});
    endInsertRows();
    emit countChanged();
}

void ActionList::insertAction(QAction* before, QAction* a) {
    int at = rowOf(before);
    if (at < 0) { addAction(a); return; }
    beginInsertRows({}, at, at);
    m_items.insert(at, {Kind::Action, a, nullptr, QString::number(quintptr(a)), {}, nullptr});
    endInsertRows();
    watch(a);
    emit countChanged();
}

void ActionList::removeAction(QAction* a) {
    int r = rowOf(a);
    if (r < 0) return;
    beginRemoveRows({}, r, r);
    m_items.removeAt(r);
    endRemoveRows();
    emit countChanged();
}

void ActionList::clear() {
    beginResetModel();
    for (auto& it : m_items) if (it.sub) it.sub->deleteLater();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

void ActionList::regroup(const QList<Group>& groups) {
    beginResetModel();
    const QList<Item> old = m_items;
    m_items.clear();
    QHash<int, ActionList*> made;
    for (const Item& it : old) {
        if (it.kind == Kind::Separator) continue;
        int g = -1;
        if (it.kind == Kind::Action && it.action) {
            const QString id = it.action->objectName();
            for (int i = 0; i < groups.size() && g < 0; ++i)
                for (const QString& pre : groups[i].prefixes) if (id.startsWith(pre)) { g = i; break; }
        }
        if (g < 0) { m_items.append(it); continue; }
        if (!made.contains(g)) {
            auto* sub = new ActionList(groups[g].title, this);
            sub->m_icon = groups[g].icon;
            m_items.append({Kind::Menu, nullptr, sub, {}, {}, nullptr});
            made[g] = sub;
        }
        made[g]->addAction(it.action);
    }
    endResetModel();
    emit countChanged();
}

QList<QAction*> ActionList::actions() const {
    QList<QAction*> l;
    for (const auto& it : m_items) if (it.kind == Kind::Action && it.action) l << it.action;
    return l;
}

void ActionList::trigger(int row) {
    if (row >= 0 && row < m_items.size() && m_items[row].action) m_items[row].action->trigger();
}

QHash<int, QByteArray> ActionList::roleNames() const {
    return {{KindRole, "kind"}, {TextRole, "text"}, {IconRole, "icon"}, {ShortcutRole, "shortcut"}, {EnabledRole, "enabled"},
            {CheckedRole, "checked"}, {CheckableRole, "checkable"}, {TipRole, "tip"}, {PriorityRole, "priority"}, {IconOnlyRole, "iconOnly"},
            {PrimaryRole, "primary"}, {ActionRole, "action"}, {SubmenuRole, "submenu"}, {UrlRole, "url"}, {ControllerRole, "controller"},
            {VisibleRole, "itemVisible"}, {IdRole, "itemId"}, {LabelRole, "label"}, {SeqRole, "seq"}};
}

QVariant ActionList::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_items.size()) return {};
    const Item& it = m_items[idx.row()];
    QAction* a = it.action;
    switch (role) {
    case KindRole: return it.kind == Kind::Action ? "action" : it.kind == Kind::Separator ? "separator" : it.kind == Kind::Menu ? "menu" : "custom";
    case TextRole:
        if (it.kind == Kind::Menu) return a ? plainText(a->text()) : plainText(it.sub->title());
        return a ? plainText(a->text()) : QString();
    case IconRole:
        if (it.kind == Kind::Menu && !a) return it.sub->iconName();
        return a ? a->property("iconName").toString() : QString();
    case ShortcutRole: return a && !a->shortcut().isEmpty() ? a->shortcut().toString(QKeySequence::NativeText) : (a ? a->property("shortcutHint").toString() : QString());   // shortcutHint: keys handled by a canvas, only shown
    case EnabledRole: return a ? a->isEnabled() : true;
    case CheckedRole: return a ? a->isChecked() : false;
    case CheckableRole: return a ? a->isCheckable() : false;
    case TipRole: {
        if (!a) return {};
        QString t = a->property("tooltip").toString();
        if (t.isEmpty()) t = plainText(a->toolTip());
        if (t.isEmpty() || t == a->text()) { t = plainText(a->text()); t.remove(QStringLiteral("…")); if (!a->shortcut().isEmpty()) t += QStringLiteral(" (%1)").arg(a->shortcut().toString(QKeySequence::NativeText)); }
        return t;
    }
    case PriorityRole: { QVariant v = a ? a->property("labelPriority") : (it.sub ? it.sub->property("labelPriority") : QVariant()); return v.isValid() ? v.toInt() : 5; }
    case IconOnlyRole: return a && a->property("iconOnly").toBool();
    case PrimaryRole: return a && a->property("primary").toBool();
    case ActionRole: return QVariant::fromValue<QObject*>(a);
    case SubmenuRole: return QVariant::fromValue<QObject*>(it.sub);
    case UrlRole: return it.url;
    case ControllerRole: return QVariant::fromValue<QObject*>(it.controller.data());
    case VisibleRole: return a ? a->isVisible() : true;
    case LabelRole: return it.kind == Kind::Menu && !a ? plainText(it.sub->title()) : (a ? toolbarText(a) : QString());
    case SeqRole: return a ? a->shortcut().toString(QKeySequence::PortableText) : QString();
    case IdRole: return it.kind == Kind::Action && a ? a->objectName() : it.id;
    }
    return {};
}
} // namespace folio
