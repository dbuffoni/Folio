import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Start-up prompt for crash recovery. Prop: entries [{id, title, path, saved, size}]. Result: action = restore | discard
// (closing the dialog or "Ask me later" keeps the snapshots for the next start).
FDialog {
    id: root
    objectName: "recovery-dialog"
    property var entries: []
    title: qsTr("Restore unsaved changes")
    acceptText: qsTr("Restore")
    rejectText: qsTr("Ask me later")
    dialogWidth: 500
    result: ({ action: "restore" })

    footerExtra: FButton {
        objectName: "recovery-discard"
        text: qsTr("Discard"); danger: true; outlined: true
        onClicked: { root.result = ({ action: "discard" }); root.accept() }
    }

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize
        text: qsTr("Folio found unsaved changes from a previous session:")
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(220, Math.max(56, list.contentHeight + 2))
        radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: Theme.border; clip: true
        ListView {
            id: list
            objectName: "recovery-list"
            anchors.fill: parent; anchors.margins: 1
            model: root.entries
            clip: true
            ScrollBar.vertical: FScrollBar { }
            delegate: Item {
                required property var modelData
                width: list.width; height: 52
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; spacing: Theme.s3
                    Icon { name: "file-text"; size: 20; color: Theme.accent }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 1
                        Text { text: modelData.title; color: Theme.text; font.pixelSize: Theme.fontSize; font.weight: Font.Medium; elide: Text.ElideMiddle; Layout.fillWidth: true }
                        Text { text: qsTr("Saved %1 · %2").arg(modelData.saved).arg(modelData.size); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight; Layout.fillWidth: true }
                    }
                }
            }
        }
    }
}
