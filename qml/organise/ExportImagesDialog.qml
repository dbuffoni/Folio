import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Export pages as images. controller: ExportController.
FDialog {
    id: root
    title: qsTr("Export pages as images")
    acceptText: qsTr("Export")
    dialogWidth: 520
    property int pageCount: 1
    acceptEnabled: controller ? controller.canStart : false
    result: ({})
    readonly property var formats: [{ t: qsTr("PNG"), c: 0 }, { t: qsTr("JPEG"), c: 1 }, { t: qsTr("WebP"), c: 2 }]

    FField { label: qsTr("Pages")
        FTextField { objectName: "export-range"; Layout.fillWidth: true; text: root.controller ? root.controller.range : ""; placeholderText: qsTr("Pages such as 1-3,7,10-")
            invalid: root.controller && root.controller.info !== "" && !root.controller.asZip
            onTextEdited: root.controller.range = text } }
    RowLayout { Layout.fillWidth: true; spacing: Theme.s3
        FField { label: qsTr("Format")
            FComboBox { id: fmt; objectName: "export-format"; Layout.fillWidth: true; textRole: "t"; model: root.formats; currentIndex: root.controller ? root.controller.format : 0
                onActivated: root.controller.format = root.formats[currentIndex].c } }
        FField { label: qsTr("Resolution (dpi)")
            FSpinBox { objectName: "export-dpi"; from: 72; to: 600; stepSize: 10; value: root.controller ? root.controller.dpi : 150; Layout.fillWidth: true
                onValueModified: root.controller.dpi = value } }
        FField { label: qsTr("Quality"); enabled: fmt.currentIndex !== 0
            FSpinBox { objectName: "export-quality"; from: 1; to: 100; value: root.controller ? root.controller.quality : 90; Layout.fillWidth: true
                onValueModified: root.controller.quality = value } } }
    FField { label: qsTr("File names")
        FTextField { objectName: "export-template"; Layout.fillWidth: true; text: root.controller ? root.controller.nameTemplate : ""
            onTextEdited: root.controller.nameTemplate = text
            ToolTip.text: qsTr("{name} is the document name, {n} the page number"); ToolTip.visible: hovered; ToolTip.delay: 600 } }
    FRadioButton { objectName: "export-folder-radio"; text: qsTr("Save in a folder"); checked: root.controller && !root.controller.asZip; onClicked: root.controller.asZip = false }
    OrganiseFilePicker { kind: "folder"; enabled: root.controller && !root.controller.asZip; picker: root.controller; title: qsTr("Choose the output folder")
        text: root.controller ? root.controller.folder : ""; onEdited: (p) => root.controller.folder = p; Layout.fillWidth: true }
    FRadioButton { objectName: "export-zip-radio"; text: qsTr("Save as a zip archive"); checked: root.controller && root.controller.asZip; onClicked: root.controller.asZip = true }
    OrganiseFilePicker { kind: "save"; enabled: root.controller && root.controller.asZip; picker: root.controller; title: qsTr("Zip archive"); filter: qsTr("Zip archives (*.zip)")
        text: root.controller ? root.controller.zipPath : ""; onEdited: (p) => root.controller.zipPath = p; Layout.fillWidth: true }
    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.danger; font.pixelSize: Theme.fontSmall; visible: text !== ""
        text: root.controller ? root.controller.info : "" }
}
