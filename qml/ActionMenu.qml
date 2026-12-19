import QtQuick
import QtQuick.Controls
import Qt.labs.qmlmodels
import Folio.Ui

// Popup menu rendered from an ActionList (any depth). open: menu.popupAt(item) or menu.popupXY(x, y, parentItem).
Popup {
    id: root
    property var model                     // ActionList
    property int minWidth: 200
    property var parentMenu: null
    property int fromRow: 0
    padding: 6
    margins: 8
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    modal: false
    dim: false
    focus: true
    transformOrigin: Popup.TopLeft

    function popupAt(item, below) {
        parent = item
        if (model) model.prepare()
        x = 0; y = (below === false) ? 0 : item.height + 4
        open()
    }
    function popupXY(px, py, item) {
        parent = item
        if (model) model.prepare()
        x = px; y = py
        open()
    }
    onClosed: { if (model) { /* nothing */ } }

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 60 } }

    background: Rectangle {
        color: Theme.surface
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
        layer.enabled: true
    }
    contentItem: Column {
        id: col
        spacing: 1
        Repeater {
            model: root.model
            delegate: DelegateChooser {
                role: "kind"
                DelegateChoice {
                    roleValue: "separator"
                    delegate: Rectangle { visible: index >= root.fromRow; width: Math.max(root.minWidth, col.width); height: 9; color: "transparent"
                        Rectangle { anchors.centerIn: parent; width: parent.width - 8; height: 1; color: Theme.border } }
                }
                DelegateChoice {
                    roleValue: "custom"
                    delegate: Loader { visible: index >= root.fromRow; width: Math.max(root.minWidth, col.width); source: model.url
                        onLoaded: if (item && "controller" in item) item.controller = model.controller }
                }
                DelegateChoice {
                    roleValue: "action"
                    delegate: MenuRow {
                        width: Math.max(root.minWidth, col.width)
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
                        width: Math.max(root.minWidth, col.width)
                        text: model.text; iconName: model.icon; submenu: true; enabled: model.enabled
                        function openSub() {
                            subLoader.active = true
                            if (subLoader.item) subLoader.item.popupXY(width - 4, -6, subRow)
                        }
                        onActivated: openSub()
                        onHoveredChanged: if (hovered && enabled) openSub()
                        Loader {
                            id: subLoader
                            active: false
                            source: "qrc:/qt/qml/Folio/Ui/ActionMenu.qml"
                            onLoaded: { item.model = model.submenu; item.parentMenu = root; item.popupXY(subRow.width - 4, -6, subRow) }
                        }
                    }
                }
            }
        }
    }
    function closeParents(m) { var p = m.parentMenu; while (p) { p.close(); p = p.parentMenu } }
}
