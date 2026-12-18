import QtQuick
import QtQuick.Layouts
import Folio.Ui

FDialog {
    id: root
    title: qsTr("Interleave two scans")
    acceptText: qsTr("Interleave")
    dialogWidth: 520
    property string fronts
    acceptEnabled: a.text !== "" && b.text !== ""
    result: ({ fronts: a.text, backs: b.text, reverse: rev.checked })
    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        text: qsTr("Fixes double-sided scans: the front sides and the back sides were scanned in two runs. The result alternates front, back, front, back…") }
    FField { label: qsTr("Front sides")
        OrganiseFilePicker { id: a; objectName: "interleave-fronts"; Layout.fillWidth: true; picker: root.controller; title: qsTr("Choose the PDF with the front sides"); filter: qsTr("PDF documents (*.pdf)"); text: root.fronts } }
    FField { label: qsTr("Back sides")
        OrganiseFilePicker { id: b; objectName: "interleave-backs"; Layout.fillWidth: true; picker: root.controller; title: qsTr("Choose the PDF with the back sides"); filter: qsTr("PDF documents (*.pdf)") } }
    FCheckBox { id: rev; objectName: "interleave-reverse"; text: qsTr("The back sides are in reverse order"); checked: true }
}
