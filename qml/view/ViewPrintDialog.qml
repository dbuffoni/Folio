import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Print options (FR-VIEW-09): how pages are scaled. The printer, page range and copies come next from the system print dialog.
FDialog {
    id: root
    title: qsTr("Print")
    acceptText: qsTr("Next…")
    dialogWidth: 420
    property string scaling: "fit"
    result: ({ scale: root.scaling })

    Text { Layout.fillWidth: true; text: qsTr("Choose how pages are scaled. You pick the printer, page range and copies in the next step."); wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSize }
    FField {
        label: qsTr("Page scaling")
        FComboBox {
            id: combo
            objectName: "print-scale"
            Layout.fillWidth: true
            textRole: "text"; valueRole: "value"
            model: [{ text: qsTr("Fit to printable area"), value: "fit" }, { text: qsTr("Actual size"), value: "actual" }]
            Component.onCompleted: currentIndex = root.scaling === "actual" ? 1 : 0
            onActivated: root.scaling = currentValue
        }
    }
}
