import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Help > About Folio. Props: version, text (rich text with the licences).
FDialog {
    id: root
    objectName: "about-dialog"
    property string version
    property string text
    title: qsTr("About Folio")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 520

    RowLayout {
        Layout.fillWidth: true; spacing: Theme.s4
        Image {
            objectName: "about-logo"
            source: Theme.dark ? "qrc:/logo-dark.svg" : "qrc:/logo.svg"
            sourceSize: Qt.size(128, 128)
            Layout.preferredWidth: 64; Layout.preferredHeight: 64
            fillMode: Image.PreserveAspectFit
        }
        ColumnLayout {
            spacing: 2
            Text { text: "Folio"; color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
            Text { objectName: "about-version"; text: qsTr("Version %1").arg(root.version); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
        }
    }
    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
    Text {
        objectName: "about-text"
        Layout.fillWidth: true
        text: root.text
        textFormat: Text.RichText
        wrapMode: Text.Wrap
        color: Theme.text; linkColor: Theme.accent
        font.pixelSize: Theme.fontSize
    }
}
