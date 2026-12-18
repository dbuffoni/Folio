import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Insert pages from a PDF / replace the selected pages with pages of a PDF. controller: PagePickController.
FDialog {
    id: root
    property bool insertMode: true
    property bool hasSelection: false
    property int selectedCount: 0
    property bool lockedFile: false
    title: insertMode ? qsTr("Insert pages from a PDF") : qsTr("Replace pages with pages from a PDF")
    acceptText: insertMode ? qsTr("Insert") : qsTr("Replace")
    dialogWidth: 520
    acceptEnabled: controller ? controller.valid : false
    readonly property var positions: hasSelection
        ? [{ t: qsTr("After the selected pages"), c: 0 }, { t: qsTr("Before the selected pages"), c: 1 }, { t: qsTr("At the start"), c: 2 }, { t: qsTr("At the end"), c: 3 }, { t: qsTr("Before page number…"), c: 4 }]
        : [{ t: qsTr("At the start"), c: 2 }, { t: qsTr("At the end"), c: 3 }, { t: qsTr("Before page number…"), c: 4 }]
    result: ({ path: controller ? controller.path : "", range: controller ? controller.range : "", position: controller ? controller.position : 0,
               beforePage: controller ? controller.beforePage : 1 })

    FField { label: qsTr("File")
        OrganiseFilePicker { id: file; objectName: "pick-file"; Layout.fillWidth: true; picker: root.controller; title: qsTr("Choose a PDF"); filter: qsTr("PDF documents (*.pdf)")
            text: root.controller ? root.controller.path : ""
            onEdited: (p) => root.controller.path = p } }
    Text { objectName: "pick-info"; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall
        text: root.controller ? root.controller.info : ""
        color: root.controller && root.controller.valid ? Theme.textMuted : (root.controller && root.controller.path === "" ? Theme.textMuted : Theme.danger) }
    FField { label: qsTr("Pages")
        FTextField { id: range; objectName: "pick-range"; Layout.fillWidth: true; placeholderText: qsTr("All pages, or e.g. 1-3,7,10-")
            invalid: root.controller && root.controller.path !== "" && !root.controller.valid && root.controller.range !== ""
            text: root.controller ? root.controller.range : ""
            onTextEdited: root.controller.range = text } }
    FField { visible: root.insertMode; label: qsTr("Position")
        RowLayout { Layout.fillWidth: true; spacing: Theme.s2
            FComboBox { id: pos; objectName: "pick-position"; Layout.fillWidth: true; textRole: "t"; model: root.positions
                onActivated: root.controller.position = root.positions[currentIndex].c
                Component.onCompleted: { currentIndex = 0; if (root.controller) root.controller.position = root.positions[0].c } }
            FSpinBox { visible: root.positions[pos.currentIndex].c === 4; from: 1; to: root.controller ? root.controller.targetPages + 1 : 1; value: 1
                implicitWidth: 100; onValueModified: root.controller.beforePage = value } } }
    Text { visible: !root.insertMode; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        text: qsTr("%n selected page(s) will be replaced by the pages chosen above.", "", root.selectedCount) }
}
