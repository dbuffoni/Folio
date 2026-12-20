import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Canvas overlay in Fill & Sign: what this document is and the one next step. `controller` is a GuideController.
Item {
    id: root
    property var view
    property var page
    property var controller
    Rectangle {
        id: bar
        objectName: "fill-guide"
        visible: root.controller && root.controller.shown
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; anchors.margins: Theme.s2
        height: row.implicitHeight + 2 * Theme.s2
        radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border
        ColumnLayout {
            id: row
            anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s2; anchors.topMargin: Theme.s2; anchors.bottomMargin: Theme.s2; spacing: Theme.s2
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s2
                Icon { Layout.alignment: Qt.AlignTop; name: root.controller && root.controller.kind === "scanned" ? "scan-text" : "sparkles"; size: 18; color: Theme.accent }
                Text { objectName: "fill-guide-text"; Layout.fillWidth: true; text: root.controller ? root.controller.text : ""; color: Theme.text; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s2
                Item { Layout.fillWidth: true }
                FButton { objectName: "fill-guide-skip"; visible: root.controller && root.controller.secondaryText !== ""; text: root.controller ? root.controller.secondaryText : ""; outlined: true; onClicked: root.controller.skip() }
                FButton { objectName: "fill-guide-dismiss"; text: qsTr("Dismiss"); outlined: true; onClicked: root.controller.dismiss() }
                FButton { objectName: "fill-guide-run"; visible: root.controller && root.controller.actionText !== ""; text: root.controller ? root.controller.actionText : ""; iconName: "sparkles"; primary: true; onClicked: root.controller.run() }
            }
        }
    }
}
