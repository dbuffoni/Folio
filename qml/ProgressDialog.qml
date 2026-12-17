import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

Popup {
    id: root
    property var task
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true; dim: true; padding: 0
    width: Math.min(420, (parent ? parent.width : 600) - 32)
    closePolicy: Popup.NoAutoClose
    Overlay.modal: Rectangle { color: Theme.scrim }
    background: Rectangle { radius: Theme.radius + 4; color: Theme.surface; border.width: 1; border.color: Theme.border }
    contentItem: ColumnLayout {
        spacing: Theme.s3
        Text { Layout.margins: Theme.s5; Layout.bottomMargin: 0; text: root.task ? root.task.title : ""; font.pixelSize: Theme.fontLarge + 1; font.weight: Font.DemiBold; color: Theme.text }
        Text { Layout.leftMargin: Theme.s5; Layout.rightMargin: Theme.s5; text: root.task ? root.task.text : ""; visible: text !== ""; color: Theme.textMuted; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap; Layout.fillWidth: true }
        ProgressBar {
            id: bar
            Layout.leftMargin: Theme.s5; Layout.rightMargin: Theme.s5; Layout.fillWidth: true
            indeterminate: !root.task || root.task.value < 0
            value: root.task ? Math.max(0, root.task.value) : 0
            background: Rectangle { implicitHeight: 6; radius: 3; color: Theme.surfaceAlt }
            contentItem: Item {
                implicitHeight: 6; clip: true
                Rectangle { width: bar.indeterminate ? parent.width * 0.3 : parent.width * bar.position; height: parent.height; radius: 3; color: Theme.accent
                    SequentialAnimation on x { running: bar.indeterminate && root.visible; loops: Animation.Infinite
                        NumberAnimation { from: -50; to: bar.width; duration: 1100 } } }
            }
        }
        RowLayout {
            Layout.margins: Theme.s5; Layout.topMargin: Theme.s2
            Item { Layout.fillWidth: true }
            FButton { visible: root.task && root.task.cancellable; text: qsTr("Cancel"); outlined: true; objectName: "progress-cancel"; onClicked: root.task.cancel() }
        }
    }
}
