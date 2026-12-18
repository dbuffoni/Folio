import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Apply redactions. Props: summary. Result: method (0 rasterise, 1 vector), dpi, scrub (remove metadata).
FDialog {
    id: root
    objectName: "sec-redact"
    property string summary
    title: qsTr("Apply redactions")
    acceptText: qsTr("Apply redactions")
    dangerAccept: true
    dialogWidth: 480
    result: ({ method: method.currentIndex, dpi: dpi.value, scrub: scrub.checked })

    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; text: root.summary; color: Theme.text; font.pixelSize: Theme.fontSize }
    FField {
        label: qsTr("Method")
        FComboBox { id: method; objectName: "redact-method"; Layout.fillWidth: true
            model: [qsTr("Rasterise affected pages (safest)"), qsTr("Remove covered content, keep the rest as vector")] }
    }
    FField {
        label: qsTr("Resolution")
        FSpinBox { id: dpi; objectName: "redact-dpi"; from: 72; to: 600; value: 200; stepSize: 10; enabled: method.currentIndex === 0
            textFromValue: function (v) { return qsTr("%1 dpi").arg(v) }
            valueFromText: function (t) { return parseInt(t) || 200 } }
    }
    FCheckBox { id: scrub; objectName: "redact-scrub"; text: qsTr("Also remove document metadata") }
}
