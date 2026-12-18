import QtQuick
import QtQuick.Layouts
import Folio.Ui

FDialog {
    id: root
    title: qsTr("Insert blank pages")
    acceptText: qsTr("Insert")
    property bool hasSelection: false
    readonly property var positions: hasSelection
        ? [{ t: qsTr("After the selected pages"), c: 0 }, { t: qsTr("Before the selected pages"), c: 1 }, { t: qsTr("At the start"), c: 2 }, { t: qsTr("At the end"), c: 3 }]
        : [{ t: qsTr("At the start"), c: 2 }, { t: qsTr("At the end"), c: 3 }]
    readonly property var papers: [{ t: qsTr("Same as neighbouring page"), c: 0 }, { t: "A4", c: 1 }, { t: qsTr("Letter"), c: 2 }, { t: "A3", c: 3 },
                                   { t: "A5", c: 4 }, { t: qsTr("Legal"), c: 5 }, { t: qsTr("Custom…"), c: 6 }]
    result: ({ position: positions[pos.currentIndex].c, count: count.value, paper: papers[paper.currentIndex].c,
               landscape: orient.currentIndex === 1, customW: Number(cw.text) || 210, customH: Number(ch.text) || 297 })
    dialogWidth: 460

    FField { label: qsTr("Position")
        FComboBox { id: pos; objectName: "blank-position"; Layout.fillWidth: true; textRole: "t"; model: root.positions; currentIndex: root.hasSelection ? 0 : 1 } }
    FField { label: qsTr("Number of pages")
        FSpinBox { id: count; objectName: "blank-count"; from: 1; to: 500; value: 1 } }
    FField { label: qsTr("Page size")
        FComboBox { id: paper; objectName: "blank-size"; Layout.fillWidth: true; textRole: "t"; model: root.papers } }
    RowLayout {
        visible: root.papers[paper.currentIndex].c === 6
        Layout.fillWidth: true; spacing: Theme.s2
        FTextField { id: cw; Layout.fillWidth: true; text: "210"; validator: DoubleValidator { bottom: 10; top: 5000 }
            Accessible.name: qsTr("Width (mm)") }
        Text { text: "×"; color: Theme.textMuted }
        FTextField { id: ch; Layout.fillWidth: true; text: "297"; validator: DoubleValidator { bottom: 10; top: 5000 }
            Accessible.name: qsTr("Height (mm)") }
        Text { text: qsTr("mm"); color: Theme.textMuted }
    }
    FField { label: qsTr("Orientation"); visible: root.papers[paper.currentIndex].c !== 0
        FComboBox { id: orient; objectName: "blank-orientation"; Layout.fillWidth: true; model: [qsTr("Portrait"), qsTr("Landscape")] } }
}
