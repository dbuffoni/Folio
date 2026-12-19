import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Extracted table (editable grid). `controller` is a TableController (the table model). Prop: note.
FDialog {
    id: root
    objectName: "opt-tables"
    property string note
    title: qsTr("Extracted table")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 760

    footerExtra: [
        FButton { objectName: "table-copy-tsv"; text: qsTr("Copy TSV"); iconName: "copy"; outlined: true; onClicked: root.controller.copyTsv() },
        FButton { objectName: "table-copy-csv"; text: qsTr("Copy CSV"); iconName: "copy"; outlined: true; onClicked: root.controller.copyCsv() },
        FButton { objectName: "table-save-csv"; text: qsTr("Save CSV…"); iconName: "save"; outlined: true; onClicked: root.controller.saveCsv() }
    ]

    Text { text: root.note; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.fillWidth: true }
    GridLayout {
        Layout.fillWidth: true; columns: 2; columnSpacing: Theme.s2; rowSpacing: Theme.s2
        FButton { objectName: "table-delete-row"; Layout.fillWidth: true; text: qsTr("Delete row"); iconName: "trash-2"; outlined: true; onClicked: root.controller.deleteRow() }
        FButton { objectName: "table-delete-column"; Layout.fillWidth: true; text: qsTr("Delete column"); iconName: "trash-2"; outlined: true; onClicked: root.controller.deleteColumn() }
        FButton { objectName: "table-merge"; Layout.fillWidth: true; text: qsTr("Merge with next column"); iconName: "combine"; outlined: true; onClicked: root.controller.mergeColumns() }
        FButton { objectName: "table-split"; Layout.fillWidth: true; text: qsTr("Split column"); iconName: "columns-2"; outlined: true; onClicked: root.controller.splitColumn() }
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(160, Math.min(380, (root.parent ? root.parent.height : 600) - 330))
        radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: Theme.border; clip: true
        TableView {
            id: grid
            objectName: "opt-table-grid"
            anchors.fill: parent; anchors.margins: 1
            clip: true
            model: root.controller
            boundsBehavior: Flickable.StopAtBounds
            columnSpacing: 0; rowSpacing: 0
            columnWidthProvider: function (c) { return Math.max(96, Math.min(220, (grid.width - 4) / Math.max(1, grid.columns))) }
            rowHeightProvider: function (r) { return 32 }
            ScrollBar.horizontal: FScrollBar { }
            ScrollBar.vertical: FScrollBar { }
            delegate: Rectangle {
                id: cell
                required property int row
                required property int column
                required property string display
                readonly property bool isCurrent: root.controller && root.controller.currentRow === row && root.controller.currentColumn === column
                implicitWidth: 100; implicitHeight: 32
                color: isCurrent ? Theme.accentSoft : (row % 2 ? Theme.surfaceAlt : "transparent")
                border.width: 1; border.color: Theme.border
                TextInput {
                    id: input
                    objectName: "cell-" + cell.row + "-" + cell.column
                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter; clip: true
                    text: cell.display; color: Theme.text; font.pixelSize: Theme.fontSize; selectByMouse: true
                    selectionColor: Theme.accentSoft; selectedTextColor: Theme.text
                    onActiveFocusChanged: if (activeFocus) root.controller.setCurrent(cell.row, cell.column)
                    onEditingFinished: root.controller.setCell(cell.row, cell.column, text)
                }
            }
        }
    }
}
