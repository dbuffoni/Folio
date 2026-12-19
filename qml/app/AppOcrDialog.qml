import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Recognise text (OCR). Props: languages [{code, label, checked}]. Result: langs, scope (0 current, 1 all, 2 without text), dpi.
FDialog {
    id: root
    objectName: "ocr-dialog"
    property var languages: []
    property var selected: []
    title: qsTr("Recognise text (OCR)")
    acceptText: qsTr("Recognise")
    dialogWidth: 460
    acceptEnabled: selected.length >= 1 && selected.length <= 3
    result: ({ langs: selected, scope: scope.currentIndex, dpi: dpi.currentIndex === 0 ? 200 : 300 })
    function recompute() {
        var s = []
        for (var i = 0; i < rep.count; ++i) { var it = rep.itemAt(i); if (it && it.checked) s.push(it.code) }
        selected = s
    }
    property string dataFolder: ""
    onLanguagesChanged: Qt.callLater(recompute)
    Component.onCompleted: Qt.callLater(recompute)

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSize
        text: qsTr("Adds an invisible text layer so the pages become searchable and selectable. The page images are not changed.")
    }
    FSection {
        title: qsTr("Languages")
        Flow {
            Layout.fillWidth: true; spacing: Theme.s4
            Repeater {
                id: rep
                model: root.languages
                delegate: FCheckBox {
                    required property var modelData
                    readonly property string code: modelData.code
                    objectName: "ocr-lang-" + modelData.code
                    text: modelData.label
                    checked: modelData.checked
                    onToggled: root.recompute()
                }
            }
        }
        Text {
            text: root.selected.length === 0 ? qsTr("Select at least one language.") : qsTr("Select up to three languages.")
            color: root.selected.length === 0 || root.selected.length > 3 ? Theme.danger : Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
        Text {
            objectName: "ocr-more-languages"
            visible: root.dataFolder !== ""
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
            text: qsTr("More languages: copy their .traineddata files (from tessdata_fast) into %1. They appear here the next time you open this dialog.").arg(root.dataFolder)
        }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: Theme.s3
        FField { label: qsTr("Pages"); FComboBox { id: scope; objectName: "ocr-scope"; Layout.fillWidth: true; model: [qsTr("Current page"), qsTr("All pages"), qsTr("Pages without text")] } }
        FField { label: qsTr("Resolution"); FComboBox { id: dpi; objectName: "ocr-dpi"; Layout.fillWidth: true; currentIndex: 1; model: ["200 dpi", "300 dpi"] } }
    }
}
