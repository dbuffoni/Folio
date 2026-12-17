import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// New custom text stamp.
FDialog {
    id: root
    objectName: "stamp-text-dialog"
    property string stampColor: "#be1e1e"
    title: qsTr("New text stamp")
    acceptText: qsTr("Save")
    dialogWidth: 460
    acceptEnabled: stampText.text.trim() !== ""
    result: ({ text: stampText.text, color: stampColor, bold: boldBox.checked, border: borderBox.checked })
    onOpened: stampText.forceActiveFocus()
    FField {
        label: qsTr("Text")
        FTextField { id: stampText; objectName: "stamp-text"; Layout.fillWidth: true; Accessible.name: qsTr("Stamp text"); placeholderText: qsTr("RECEIVED") }
    }
    RowLayout {
        spacing: Theme.s4
        FCheckBox { id: boldBox; objectName: "stamp-bold"; text: qsTr("Bold"); checked: true }
        FCheckBox { id: borderBox; objectName: "stamp-border"; text: qsTr("Border"); checked: true }
    }
    FillInkRow { prefix: "stamp-colour-"; color: root.stampColor; onColorChanged: root.stampColor = color }
    Rectangle {
        Layout.fillWidth: true; Layout.preferredHeight: 84
        radius: Theme.radiusSmall; color: "#ffffff"; border.width: 1; border.color: Theme.borderStrong
        Image {
            objectName: "stamp-preview"
            anchors.fill: parent; anchors.margins: 10
            fillMode: Image.PreserveAspectFit; smooth: true
            source: root.controller ? root.controller.stampPreview(stampText.text, root.stampColor, boldBox.checked, borderBox.checked) : ""
        }
    }
}
