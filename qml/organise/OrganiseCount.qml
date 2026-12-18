import QtQuick
import Folio.Ui

// "3 selected" / "12 pages" in the Organise toolbar.
Item {
    id: root
    property var controller
    implicitWidth: label.implicitWidth + Theme.s4
    implicitHeight: Theme.controlHeight
    Accessible.name: qsTr("Selected pages")
    Text {
        id: label
        objectName: "organise-count"
        anchors.centerIn: parent
        text: root.controller ? root.controller.countText : ""
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
    }
}
