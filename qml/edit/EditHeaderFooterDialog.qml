import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Header, footer and page numbers. Tokens: {page} {pages} {date} {name}.
FDialog {
    id: dlg
    title: qsTr("Header, footer and page numbers")
    acceptText: qsTr("Apply")
    dialogWidth: 640
    result: ({
        headerLeft: hl.text, headerCenter: hc.text, headerRight: hr.text,
        footerLeft: fl.text, footerCenter: fc.text, footerRight: fr.text,
        font: font.currentIndex, size: size.value, color: colour.value, margin: margin.value,
        firstNumber: first.value, pages: pagesField.text
    })
    onOpened: hc.forceActiveFocus()

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        text: qsTr("Tokens: {page} {pages} {date} {name}")
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 3; columnSpacing: Theme.s3; rowSpacing: Theme.s2
        Text { text: qsTr("Header"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.columnSpan: 3 }
        FTextField { id: hl; objectName: "hf-header-left"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Header left"); Accessible.name: qsTr("Header left") }
        FTextField { id: hc; objectName: "hf-header-center"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Header centre"); Accessible.name: qsTr("Header centre") }
        FTextField { id: hr; objectName: "hf-header-right"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Header right"); Accessible.name: qsTr("Header right") }
        Text { text: qsTr("Footer"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.columnSpan: 3; Layout.topMargin: Theme.s2 }
        FTextField { id: fl; objectName: "hf-footer-left"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Footer left"); Accessible.name: qsTr("Footer left") }
        FTextField { id: fc; objectName: "hf-footer-center"; Layout.fillWidth: true; Layout.preferredWidth: 1; text: "{page} / {pages}"; placeholderText: qsTr("Footer centre"); Accessible.name: qsTr("Footer centre") }
        FTextField { id: fr; objectName: "hf-footer-right"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Footer right"); Accessible.name: qsTr("Footer right") }
    }
    RowLayout {
        Layout.fillWidth: true; Layout.topMargin: Theme.s2
        spacing: Theme.s3
        FField { label: qsTr("Font"); Layout.fillWidth: true; Layout.preferredWidth: 1
            FComboBox { id: font; objectName: "hf-font"; Layout.fillWidth: true; Accessible.name: qsTr("Font"); model: [qsTr("Sans"), qsTr("Serif"), qsTr("Monospace")] } }
        FField { label: qsTr("Size (pt)"); Layout.fillWidth: true; Layout.preferredWidth: 1
            FSpinBox { id: size; objectName: "hf-size"; Layout.fillWidth: true; Accessible.name: qsTr("Size"); from: 5; to: 72; value: 10 } }
        FField { label: qsTr("Margin (pt)"); Layout.fillWidth: true; Layout.preferredWidth: 1
            FSpinBox { id: margin; objectName: "hf-margin"; Layout.fillWidth: true; Accessible.name: qsTr("Margin"); from: 0; to: 200; value: 36 } }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s3
        FField { label: qsTr("First page number"); Layout.fillWidth: true; Layout.preferredWidth: 1
            FSpinBox { id: first; objectName: "hf-first"; Layout.fillWidth: true; Accessible.name: qsTr("First page number"); from: 0; to: 9999; value: 1 } }
        FField { label: qsTr("Pages"); Layout.fillWidth: true; Layout.preferredWidth: 2
            FTextField { id: pagesField; objectName: "hf-pages"; Layout.fillWidth: true; Accessible.name: qsTr("Pages"); placeholderText: qsTr("All pages (or e.g. 2-10)") } }
    }
    FField {
        label: qsTr("Colour")
        EditColorField { id: colour; objectName: "hf-colour"; value: "#000000"; accessibleLabel: qsTr("Colour") }
    }
}
