import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Check digital signatures. controller: CheckController (sigs, busy, fileName, trust(i), untrust(i)).
FDialog {
    id: root
    objectName: "sig-check"
    title: qsTr("Digital signatures")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 600
    QtObject { id: none; property var sigs: []; property bool busy: false; property string fileName: ""
        function trust(i) {} function untrust(i) {} }
    readonly property var c: controller ? controller : none

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSize
        text: root.c.busy ? qsTr("Checking…") : (root.c.sigs.length === 0 ? qsTr("This file has no digital signatures.") : root.c.fileName)
    }
    Repeater {
        model: root.c.sigs
        delegate: Rectangle {
            required property var modelData
            required property int index
            objectName: "sig-row-" + index
            Layout.fillWidth: true
            implicitHeight: col.implicitHeight + Theme.s4 * 2
            radius: Theme.radius; color: Theme.surfaceAlt
            border.width: 1; border.color: modelData.status === "valid" ? Theme.accent : (modelData.status === "invalid" ? Theme.danger : Theme.border)
            ColumnLayout {
                id: col
                anchors.fill: parent; anchors.margins: Theme.s4; spacing: 2
                RowLayout {
                    Layout.fillWidth: true; spacing: Theme.s2
                    Icon { name: modelData.status === "valid" ? "shield-check" : (modelData.status === "invalid" ? "shield-alert" : "shield"); size: 18
                           color: modelData.status === "valid" ? Theme.accent : (modelData.status === "invalid" ? Theme.danger : Theme.textMuted) }
                    Text { objectName: "sig-status-" + index; Layout.fillWidth: true; text: modelData.statusText; font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold; color: Theme.text; elide: Text.ElideRight }
                }
                Text { Layout.fillWidth: true; text: qsTr("Signed by %1").arg(modelData.signer || qsTr("unknown")); color: Theme.text; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap }
                Text { Layout.fillWidth: true; text: modelData.when; visible: modelData.when !== ""; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap }
                Text { Layout.fillWidth: true; text: modelData.detail; visible: modelData.detail !== ""; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap }
                Text { Layout.fillWidth: true; text: qsTr("Field %1").arg(modelData.field); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                RowLayout {
                    spacing: Theme.s2
                    FButton { objectName: "sig-trust-" + index; visible: modelData.canTrust; text: qsTr("Trust this signer…"); outlined: true; onClicked: root.c.trust(index) }
                    FButton { objectName: "sig-untrust-" + index; visible: modelData.trusted; text: qsTr("Stop trusting"); outlined: true; onClicked: root.c.untrust(index) }
                }
            }
        }
    }
}
