import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// What Smart Fill is about to send. Props: host, model, local, labels [string], keys [string], image, count. Result: remember.
FDialog {
    id: root
    objectName: "smart-preflight"
    property string host: ""
    property string model: ""
    property bool local: false
    property var labels: []
    property var keys: []
    property bool image: false
    property int count: 0
    property bool locate: false
    property int pages: 1
    property string estimate: ""
    property string reason: ""
    title: qsTr("Send to the AI model?")
    acceptText: qsTr("Send")
    dialogWidth: 520
    result: ({ remember: remember.checked })

    Text {
        objectName: "preflight-reason"
        visible: root.reason !== ""
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.warning; font.pixelSize: Theme.fontSize
        text: root.reason + " " + qsTr("Nothing is sent unless you agree.")
    }
    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize
        text: root.local ? qsTr("The request goes to %1 (model %2) on this computer.").arg(root.host).arg(root.model)
                         : qsTr("The request goes to %1 (model %2).").arg(root.host).arg(root.model)
    }
    FSection {
        visible: root.locate
        title: qsTr("What is sent")
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.warning; font.pixelSize: Theme.fontSize
               text: root.pages > 1 ? qsTr("The image of each of the %1 pages is sent, one request per page, and the model answers where the fields are.").arg(root.pages)
                                    : qsTr("The image of the current page is sent, and the model answers where the fields are.") }
        Text { visible: root.estimate !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSize; text: root.estimate }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.success; font.pixelSize: Theme.fontSize
               text: qsTr("Nothing from your profile is sent.") }
    }
    FSection {
        visible: !root.locate
        title: qsTr("What is sent")
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize
               text: qsTr("%1 field label(s) from this document:").arg(root.count) }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: Math.min(120, labelsText.implicitHeight + 12)
            radius: Theme.radiusSmall; color: Theme.surfaceAlt; border.width: 1; border.color: Theme.border; clip: true
            Flickable {
                anchors.fill: parent; anchors.margins: 6; contentHeight: labelsText.implicitHeight; clip: true
                ScrollBar.vertical: FScrollBar { }
                Text { id: labelsText; objectName: "preflight-labels"; width: parent.width; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSmall
                       text: root.labels.join("\n") }
            }
        }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize
               text: qsTr("The names of your profile entries: %1.").arg(root.keys.join(", ")) }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.image ? Theme.warning : Theme.success; font.pixelSize: Theme.fontSize
               text: root.image ? qsTr("The image of the current page is sent too, because this form is a scan or has no fields.") : qsTr("No page image is sent.") }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.success; font.pixelSize: Theme.fontSize
               text: qsTr("The values of your profile never leave this computer: the answer says which entry belongs in which field, and Folio fills them in locally.") }
    }
    FCheckBox { id: remember; objectName: "preflight-remember"; text: qsTr("Don't ask again for this service and model") }
}
