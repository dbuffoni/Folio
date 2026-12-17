import QtQuick
import Qt.labs.qmlmodels
import Folio.Ui

// Plain row of the actions of an ActionList (no overflow): undo/redo and Save.
Row {
    id: root
    property var model
    property bool compact: false
    spacing: 4
    Repeater {
        model: root.model
        delegate: DelegateChooser {
            role: "kind"
            DelegateChoice { roleValue: "separator"; delegate: Item { width: 9; height: 24; Rectangle { anchors.centerIn: parent; width: 1; height: 20; color: Theme.border } } }
            DelegateChoice {
                roleValue: "action"
                delegate: FButton {
                    objectName: model.itemId
                    text: model.label; iconName: model.icon; primary: model.primary; enabled: model.enabled; checkable: model.checkable; checked: model.checked
                    showText: model.primary ? !root.compact : false
                    tip: model.tip
                    visible: model.itemVisible
                    onClicked: model.action.trigger()
                }
            }
        }
    }
}
