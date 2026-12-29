import QtQuick
import QtQuick.Layouts
import Folio.Ui

// The ONE banner on the canvas (every mode, never two together): what this page is and the single next step, or, after a poor local
// step, one "Try with AI" notice with a tick per failed step. `controller` is a GuideController.
Item {
    id: root
    property var view
    property var page
    property var controller
    readonly property bool offerMode: controller && controller.kind === "ai"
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
                Icon {
                    Layout.alignment: Qt.AlignTop
                    name: !root.controller ? "sparkles" : root.controller.kind === "blocked" ? "info" : (root.controller.kind === "scanned" || root.controller.kind === "scan") ? "scan-text" : "sparkles"
                    size: 18; color: Theme.accent
                }
                Text { objectName: "fill-guide-text"; Layout.fillWidth: true; text: root.controller ? root.controller.text : ""; color: Theme.text; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap }
            }
            // the AI offer: one tick per failed step, one permission and one cost for all of them
            Flow {
                objectName: "fill-guide-offer"
                visible: root.offerMode && offerSteps.count > 1
                Layout.fillWidth: true; spacing: Theme.s3
                Repeater {
                    id: offerSteps
                    model: root.offerMode && root.controller.offer ? root.controller.offer.steps : []
                    delegate: FCheckBox {
                        required property var modelData
                        required property int index
                        objectName: "fill-guide-offer-" + index
                        text: modelData.label
                        checked: modelData.checked
                        onToggled: root.controller.offer.setChecked(index, checked)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s2
                Item { Layout.fillWidth: true }
                FButton { objectName: "fill-guide-skip"; visible: root.controller && root.controller.secondaryText !== ""; text: root.controller ? root.controller.secondaryText : ""; outlined: true; onClicked: root.controller.skip() }
                FButton { objectName: "fill-guide-secondary2"; visible: root.controller && root.controller.secondary2Text !== ""; text: root.controller ? root.controller.secondary2Text : ""; outlined: true; onClicked: root.controller.secondary2() }
                FButton { objectName: "fill-guide-dismiss"; text: qsTr("Dismiss"); outlined: true; onClicked: root.controller.dismiss() }
                FButton {
                    objectName: "fill-guide-run"
                    visible: root.controller && root.controller.actionText !== ""
                    text: root.controller ? root.controller.actionText : ""
                    iconName: "sparkles"; primary: true
                    onClicked: root.controller.run()
                }
            }
        }
    }
}
