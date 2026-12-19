import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Help > Keyboard shortcuts (F1): searchable cheat sheet generated from every registered command. Prop: rows [{text, shortcut}].
FDialog {
    id: root
    objectName: "shortcuts-dialog"
    property var rows: []
    readonly property var shown: {
        var f = filter.text.trim().toLowerCase()
        if (f === "") return rows
        return rows.filter(function (r) { return r.text.toLowerCase().indexOf(f) >= 0 || r.shortcut.toLowerCase().indexOf(f) >= 0 })
    }
    title: qsTr("Keyboard shortcuts")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 560
    onOpened: filter.forceActiveFocus()

    FTextField {
        id: filter
        objectName: "shortcuts-filter"
        Layout.fillWidth: true
        placeholderText: qsTr("Filter")
        Accessible.name: qsTr("Filter shortcuts")
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(160, Math.min(420, (root.parent ? root.parent.height : 600) - 260))
        radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: Theme.border; clip: true
        ListView {
            id: list
            objectName: "shortcuts-list"
            anchors.fill: parent; anchors.margins: 1
            clip: true
            model: root.shown
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: FScrollBar { }
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: list.width; height: 34
                color: index % 2 ? Theme.surfaceAlt : "transparent"
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; spacing: Theme.s3
                    Text { text: modelData.text; Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.text; font.pixelSize: Theme.fontSize }
                    Rectangle {
                        implicitWidth: keys.implicitWidth + 16; implicitHeight: 22; radius: 5
                        color: Theme.surfaceAlt; border.width: 1; border.color: Theme.borderStrong
                        Text { id: keys; anchors.centerIn: parent; text: modelData.shortcut; color: Theme.text; font.pixelSize: Theme.fontSmall; font.family: "monospace" }
                    }
                }
            }
            Text {
                anchors.centerIn: parent; visible: list.count === 0
                text: qsTr("No shortcut matches “%1”").arg(filter.text); color: Theme.textMuted; font.pixelSize: Theme.fontSize
            }
        }
    }
}
