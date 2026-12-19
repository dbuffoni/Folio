import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Saved signatures and initials: add, rename, make default, delete. `controller` is the SignatureLibrary model.
FDialog {
    id: root
    objectName: "sig-manage"
    title: qsTr("Signatures and initials")
    acceptText: qsTr("Close"); showReject: false
    dialogWidth: 520
    ListView {
        id: list
        objectName: "sig-list"
        Layout.fillWidth: true; Layout.preferredHeight: 250
        clip: true; spacing: 4
        model: root.controller
        currentIndex: 0
        onCountChanged: currentIndex = count > 0 ? Math.max(0, Math.min(currentIndex, count - 1)) : -1
        ScrollBar.vertical: FScrollBar { }
        Accessible.name: qsTr("Saved signatures")
        delegate: ItemDelegate {
            required property int index
            required property string label
            required property string thumb
            objectName: "sig-item-" + index
            width: list.width; height: 64
            highlighted: ListView.isCurrentItem
            onClicked: list.currentIndex = index
            contentItem: RowLayout {
                spacing: Theme.s3
                Rectangle { Layout.preferredWidth: 150; Layout.fillHeight: true; Layout.margins: 4; radius: 4; color: "#ffffff"; border.width: 1; border.color: Theme.border
                    Image { anchors.fill: parent; anchors.margins: 4; source: thumb; fillMode: Image.PreserveAspectFit; smooth: true } }
                Text { Layout.fillWidth: true; text: label; color: Theme.text; font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
            }
            background: Rectangle { radius: Theme.radiusSmall; color: parent.highlighted ? Theme.accentSoft : parent.hovered ? Theme.hover : Theme.surfaceAlt }
        }
        FEmpty { anchors.centerIn: parent; width: parent.width - 32; visible: list.count === 0; icon: "signature"; text: qsTr("No saved signatures yet."); hint: qsTr("Add one to place it with a single click.") }
    }
    ColumnLayout {
        Layout.fillWidth: true; spacing: Theme.s2
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s2
            FButton { objectName: "sig-add"; text: qsTr("Add signature\u2026"); iconName: "plus"; outlined: true; onClicked: root.controller.add("signature") }
            FButton { objectName: "sig-add-initials"; text: qsTr("Add initials\u2026"); iconName: "plus"; outlined: true; onClicked: root.controller.add("initials") }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s2
            FButton { objectName: "sig-rename"; text: qsTr("Rename\u2026"); iconName: "pencil"; outlined: true; enabled: list.currentIndex >= 0; onClicked: root.controller.rename(list.currentIndex) }
            FButton { objectName: "sig-make-default"; text: qsTr("Make default"); iconName: "check"; outlined: true; enabled: list.currentIndex >= 0; onClicked: root.controller.makeDefault(list.currentIndex) }
            Item { Layout.fillWidth: true }
            FButton { objectName: "sig-delete"; text: qsTr("Delete"); iconName: "trash-2"; danger: true; outlined: true; enabled: list.currentIndex >= 0; onClicked: root.controller.remove(list.currentIndex) }
        }
    }
}
