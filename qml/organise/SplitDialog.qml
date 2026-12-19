import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Split a PDF into several files. controller: SplitController. The split itself runs afterwards with the shell's progress dialog.
FDialog {
    id: root
    title: qsTr("Split PDF")
    acceptText: qsTr("Split")
    dialogWidth: 760
    acceptEnabled: controller ? controller.canStart : false
    result: ({})
    readonly property real previewH: 130

    OrganiseScroll {
        FField { label: qsTr("File")
            OrganiseFilePicker { objectName: "split-source"; Layout.fillWidth: true; picker: root.controller; title: qsTr("Choose the PDF to split"); filter: qsTr("PDF documents (*.pdf)")
                text: root.controller ? root.controller.sourcePath : ""; onEdited: (p) => root.controller.sourcePath = p } }

        FSection {
            title: qsTr("Split")
            FRadioButton { objectName: "split-mode-ranges"; text: qsTr("By page ranges (one file per row)"); checked: root.controller && root.controller.mode === 0; onClicked: root.controller.mode = 0 }
            ColumnLayout {
                Layout.fillWidth: true; Layout.leftMargin: 26; spacing: Theme.s1
                enabled: root.controller && root.controller.mode === 0
                opacity: enabled ? 1 : 0.5
                Repeater {
                    model: root.controller ? root.controller.ranges : []
                    delegate: RowLayout {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true; spacing: Theme.s2
                        FTextField { objectName: "split-range-" + index; Layout.fillWidth: true; implicitHeight: 28; text: modelData; placeholderText: qsTr("Pages (e.g. 1-3,7)")
                            onTextEdited: root.controller.setRange(index, text) }
                        FButton { iconName: "x"; text: qsTr("Remove range"); showText: false; tip: qsTr("Remove range"); implicitHeight: 28; implicitWidth: 28; iconSize: 14
                            enabled: root.controller.ranges.length > 1; onClicked: root.controller.removeRange(index) }
                    }
                }
                FButton { objectName: "split-add-range"; text: qsTr("Add range"); iconName: "plus"; outlined: true; implicitHeight: 28; onClicked: root.controller.addRange() }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s2
                FRadioButton { objectName: "split-mode-every"; text: qsTr("Every N pages"); checked: root.controller && root.controller.mode === 1; onClicked: root.controller.mode = 1 }
                FSpinBox { objectName: "split-every"; from: 1; to: 100000; implicitWidth: 110; enabled: root.controller && root.controller.mode === 1
                    value: root.controller ? root.controller.everyN : 1; onValueModified: root.controller.everyN = value }
                Text { text: qsTr("page(s) per file"); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
            }
            FRadioButton { objectName: "split-mode-single"; text: qsTr("Each page as a file"); checked: root.controller && root.controller.mode === 2; onClicked: root.controller.mode = 2 }
        }

        GridLayout {
            columns: 2; columnSpacing: Theme.s3; rowSpacing: Theme.s2; Layout.fillWidth: true
            FField { label: qsTr("File names"); Layout.columnSpan: 1
                FTextField { objectName: "split-template"; Layout.fillWidth: true; text: root.controller ? root.controller.nameTemplate : ""; onTextEdited: root.controller.nameTemplate = text
                    ToolTip.text: qsTr("Tokens: {name} source name, {n} file number, {from} first page, {to} last page"); ToolTip.visible: hovered; ToolTip.delay: 600 } }
            FField { label: qsTr("If a file exists")
                FComboBox { objectName: "split-conflict"; Layout.fillWidth: true; model: [qsTr("Ask me"), qsTr("Overwrite"), qsTr("Number the new file: name (2)")]
                    currentIndex: root.controller ? root.controller.conflict : 0; onActivated: root.controller.conflict = currentIndex } }
            FField { label: qsTr("Output folder"); Layout.columnSpan: 2
                OrganiseFilePicker { objectName: "split-folder"; kind: "folder"; Layout.fillWidth: true; picker: root.controller; title: qsTr("Choose the output folder")
                    text: root.controller ? root.controller.folder : ""; onEdited: (p) => root.controller.folder = p } }
        }

        Text { objectName: "split-info"; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall; visible: text !== ""
            color: root.controller && root.controller.error !== "" ? Theme.danger : Theme.textMuted
            text: root.controller ? (root.controller.error !== "" ? root.controller.error : root.controller.info) : "" }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: root.previewH
            color: Theme.surfaceAlt; radius: Theme.radius; border.width: 1; border.color: Theme.border; clip: true
            ListView {
                objectName: "split-preview"
                anchors.fill: parent; anchors.margins: 4; clip: true
                model: root.controller ? root.controller.preview : []
                ScrollBar.vertical: FScrollBar { }
                delegate: RowLayout {
                    required property var modelData
                    width: ListView.view.width - 8; height: 24; spacing: Theme.s3
                    Text { Layout.preferredWidth: 28; horizontalAlignment: Text.AlignRight; text: modelData.n; color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                    Text { Layout.fillWidth: true; text: modelData.name; elide: Text.ElideMiddle; color: Theme.text; font.pixelSize: Theme.fontSize }
                    Text { text: modelData.pages; color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                    Text { text: modelData.note; color: Theme.warning; font.pixelSize: Theme.fontSmall }
                }
            }
            FEmpty { anchors.centerIn: parent; visible: !root.controller || root.controller.preview.length === 0; icon: "scissors"; text: qsTr("The files that will be created are listed here") }
        }
    }
}
