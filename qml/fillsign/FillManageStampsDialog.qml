import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Custom stamps: rename, reorder, delete. `controller` is the StampLibrary model.
FDialog {
    id: root
    objectName: "stamp-manage"
    title: qsTr("Custom stamps")
    acceptText: qsTr("Close"); showReject: false
    dialogWidth: 480
    ListView {
        id: list
        objectName: "stamp-list"
        Layout.fillWidth: true; Layout.preferredHeight: 230
        clip: true; spacing: 4
        model: root.controller
        currentIndex: 0
        onCountChanged: currentIndex = count > 0 ? Math.max(0, Math.min(currentIndex, count - 1)) : -1
        ScrollBar.vertical: FScrollBar { }
        Accessible.name: qsTr("Custom stamps")
        delegate: ItemDelegate {
            required property int index
            required property string stampName
            required property string thumb
            objectName: "stamp-item-" + index
            width: list.width; height: 52
            highlighted: ListView.isCurrentItem
            onClicked: list.currentIndex = index
            contentItem: RowLayout {
                spacing: Theme.s3
                Rectangle { Layout.preferredWidth: 120; Layout.fillHeight: true; Layout.margins: 4; radius: 4; color: "#ffffff"; border.width: 1; border.color: Theme.border
                    Image { anchors.fill: parent; anchors.margins: 3; source: thumb; fillMode: Image.PreserveAspectFit; smooth: true } }
                Text { Layout.fillWidth: true; text: stampName; color: Theme.text; font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
            }
            background: Rectangle { radius: Theme.radiusSmall; color: parent.highlighted ? Theme.accentSoft : parent.hovered ? Theme.hover : Theme.surfaceAlt }
        }
        FEmpty { anchors.centerIn: parent; width: parent.width - 32; visible: list.count === 0; icon: "stamp"; text: qsTr("No custom stamps yet."); hint: qsTr("Create one from the Stamps menu.") }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: Theme.s2
        FButton { objectName: "stamp-rename"; text: qsTr("Rename\u2026"); iconName: "pencil"; outlined: true; enabled: list.currentIndex >= 0; onClicked: root.controller.rename(list.currentIndex) }
        Item { Layout.fillWidth: true }
        FButton { objectName: "stamp-up"; tip: qsTr("Move up"); iconName: "arrow-up"; outlined: true; enabled: list.currentIndex > 0; onClicked: list.currentIndex = root.controller.move(list.currentIndex, -1) }
        FButton { objectName: "stamp-down"; tip: qsTr("Move down"); iconName: "arrow-down"; outlined: true; enabled: list.currentIndex >= 0 && list.currentIndex < list.count - 1; onClicked: list.currentIndex = root.controller.move(list.currentIndex, 1) }
        FButton { objectName: "stamp-delete"; text: qsTr("Delete"); iconName: "trash-2"; danger: true; outlined: true; enabled: list.currentIndex >= 0; onClicked: root.controller.remove(list.currentIndex) }
    }
}
