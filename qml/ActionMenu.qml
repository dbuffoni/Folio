import QtQuick
import QtQuick.Controls
import Qt.labs.qmlmodels
import Folio.Ui

// Popup menu rendered from an ActionList (any depth). open: menu.popupAt(item) or menu.popupXY(x, y, parentItem).
Popup {
    id: root
    property var model                     // ActionList
    property int minWidth: 200
    property real rowsWidth: minWidth          // width of the widest row (menus size themselves to their content)
    property var parentMenu: null
    property int fromRow: 0
    padding: 6
    margins: 8
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    modal: false
    dim: false
    focus: true
    transformOrigin: Popup.TopLeft

    // ---- keyboard: Up/Down move, Right opens a sub-menu, Left closes it, Enter/Space run, Home/End jump
    property int cur: -1
    function rowItem(i) { return rep.itemAt(i) }
    function navigable() {
        var l = []
        for (var i = 0; i < rep.count; ++i) { var it = rep.itemAt(i); if (it && it.itemVisible !== false && it.enabled && it.activated !== undefined) l.push(i) }
        return l
    }
    function select(i) {
        var old = rowItem(cur); if (old) old.current = false
        cur = i
        var it = rowItem(i)
        if (it) {
            it.current = true
            var top = it.mapToItem(col, 0, 0).y
            if (top < flick.contentY) flick.contentY = top
            else if (top + it.height > flick.contentY + flick.height) flick.contentY = top + it.height - flick.height
        }
    }
    function move(d) {
        var l = navigable(); if (!l.length) return
        var pos = l.indexOf(cur)
        pos = pos < 0 ? (d > 0 ? 0 : l.length - 1) : (pos + d + l.length) % l.length
        select(l[pos])
    }
    function jump(last) { var l = navigable(); if (l.length) select(last ? l[l.length - 1] : l[0]) }
    function handleKey(e) {
        switch (e.key) {
        case Qt.Key_Down: move(1); break
        case Qt.Key_Up: move(-1); break
        case Qt.Key_Home: jump(false); break
        case Qt.Key_End: jump(true); break
        case Qt.Key_Right: { var r = rowItem(cur); if (r && r.submenu && r.openSub) r.openSub(true); break }
        case Qt.Key_Left: if (parentMenu) { close(); parentMenu.forceFocus() } break
        case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space: { var a = rowItem(cur); if (a && a.enabled) a.activated(); break }
        default: return
        }
        e.accepted = true
    }
    function forceFocus() { flick.forceActiveFocus() }
    onOpened: flick.forceActiveFocus()

    function popupAt(item, below) {
        parent = item
        if (model) model.prepare()
        x = 0; y = (below === false) ? 0 : item.height + 4
        open()
    }
    // Never taller than the window: the list scrolls instead of running off the screen.
    readonly property real maxHeight: (Overlay.overlay ? Overlay.overlay.height : 800) - 2 * margins
    height: Math.min(implicitHeight, maxHeight)

    function popupXY(px, py, item) {
        parent = item
        if (model) model.prepare()
        x = px; y = py
        // a sub-menu opens to the left of its row when there is no room on the right, never on top of its parent menu
        if (parentMenu && Overlay.overlay) {
            var g = item.mapToItem(Overlay.overlay, px, 0)
            if (g.x + implicitWidth + margins > Overlay.overlay.width) x = 4 - implicitWidth
        }
        open()
    }
    property var activeSub: null                  // the sub-menu currently open from this menu (only one at a time)
    onClosed: { if (activeSub) activeSub.close(); select(-1) }

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 60 } }

    background: Rectangle {
        color: Theme.surface
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
        layer.enabled: true
    }
    contentItem: Flickable {
      id: flick
      focus: true
      Keys.onPressed: (e) => root.handleKey(e)
      implicitWidth: root.rowsWidth
      implicitHeight: col.implicitHeight
      contentWidth: root.rowsWidth
      contentHeight: col.implicitHeight
      clip: true
      boundsBehavior: Flickable.StopAtBounds
      interactive: contentHeight > height
      ScrollBar.vertical: ScrollBar { policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
      Column {
        id: col
        spacing: 1
        Repeater {
            id: rep
            model: root.model
            onItemAdded: (i, item) => { if (item && item.implicitWidth > root.rowsWidth) root.rowsWidth = Math.min(item.implicitWidth, 420) }
            delegate: DelegateChooser {
                role: "kind"
                DelegateChoice {
                    roleValue: "separator"
                    delegate: Rectangle { visible: index >= root.fromRow; width: root.rowsWidth; height: 9; color: "transparent"
                        Rectangle { anchors.centerIn: parent; width: parent.width - 8; height: 1; color: Theme.border } }
                }
                DelegateChoice {
                    roleValue: "custom"
                    delegate: Loader { visible: index >= root.fromRow; width: root.rowsWidth; source: model.url
                        onLoaded: if (item && "controller" in item) item.controller = model.controller }
                }
                DelegateChoice {
                    roleValue: "action"
                    delegate: MenuRow {
                        width: root.rowsWidth
                        itemVisible: model.itemVisible !== false && index >= root.fromRow
                        text: model.text; iconName: model.icon; shortcut: model.shortcut
                        checkable: model.checkable; checked: model.checked; enabled: model.enabled
                        onActivated: { root.close(); closeParents(root); model.action.trigger() }
                    }
                }
                DelegateChoice {
                    roleValue: "menu"
                    delegate: MenuRow {
                        id: subRow
                        itemVisible: index >= root.fromRow
                        width: root.rowsWidth
                        text: model.text; iconName: model.icon; submenu: true; enabled: model.enabled
                        function openSub(kbd) {
                            subLoader.active = true
                            if (root.activeSub && root.activeSub !== subLoader.item) root.activeSub.close()
                            if (subLoader.item) { root.activeSub = subLoader.item; subLoader.item.popupXY(width - 4, -6, subRow); if (kbd === true) subLoader.item.move(1) }
                        }
                        onActivated: openSub(false)
                        onHoveredChanged: if (hovered && enabled) openSub(false)
                        Loader {
                            id: subLoader
                            active: false
                            source: "qrc:/qt/qml/Folio/Ui/ActionMenu.qml"
                            onLoaded: { item.model = model.submenu; item.parentMenu = root; if (root.activeSub && root.activeSub !== item) root.activeSub.close(); root.activeSub = item; item.popupXY(subRow.width - 4, -6, subRow) }
                        }
                    }
                }
            }
        }
      }
    }
    function closeParents(m) { var p = m.parentMenu; while (p) { p.close(); p = p.parentMenu } }
}
