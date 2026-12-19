import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Canvas overlay: "this page is a scan" with a shortcut to OCR. `controller` is an OcrBannerController.
Item {
    id: root
    property var view
    property var page
    property var controller
    Rectangle {
        id: bar
        objectName: "ocr-banner"
        visible: root.controller && root.controller.shown && shell.mode !== 3   // Fill & Sign has its own scan banner ("Read the scan and auto-fill")
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; anchors.margins: Theme.s2
        height: row.implicitHeight + 2 * Theme.s2
        radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border
        RowLayout {
            id: row
            anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s2; anchors.topMargin: Theme.s2; anchors.bottomMargin: Theme.s2; spacing: Theme.s2
            Icon { name: "scan-text"; size: 18; color: Theme.accent }
            Text { Layout.fillWidth: true; text: qsTr("This page is a scan: its text cannot be searched or selected."); color: Theme.text; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap }
            FButton { objectName: "ocr-banner-run"; text: qsTr("Recognise text…"); iconName: "scan-text"; primary: true; onClicked: root.controller.run() }
            FButton { objectName: "ocr-banner-dismiss"; text: qsTr("Dismiss"); outlined: true; onClicked: root.controller.dismiss() }
        }
    }
}
