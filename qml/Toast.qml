import QtQuick
import QtQuick.Layouts
import Folio.Ui

Rectangle {
    id: root
    objectName: "toast"
    visible: shell.toastText !== ""
    opacity: visible ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 140 } }
    width: Math.min(parent.width - 32, row.implicitWidth + 28)
    height: 40; radius: 20
    color: Theme.dark ? "#e8eaee" : "#1b1f27"
    RowLayout {
        id: row
        anchors.centerIn: parent; spacing: Theme.s3
        Text { text: shell.toastText; color: Theme.dark ? "#1b1f27" : "#f5f6f8"; font.pixelSize: Theme.fontSize; elide: Text.ElideRight; Layout.maximumWidth: 520 }
        Text { visible: shell.toastCanUndo; text: qsTr("Undo"); font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold; color: Theme.dark ? "#2563eb" : "#8db0ff"
            MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: shell.toastUndo() } }
    }
}
