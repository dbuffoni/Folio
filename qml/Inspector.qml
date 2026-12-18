import QtQuick
import Folio.Ui

// Right side panel: the active inspector of the document (form fields, annotation properties, ...).
Rectangle {
    id: root
    required property var page
    color: Theme.surface
    readonly property var info: page.inspector
    Text {
        id: head
        x: Theme.s4; y: Theme.s3; height: 24
        text: root.info && root.info.title ? root.info.title : ""
        color: Theme.text; font.pixelSize: Theme.fontLarge; font.weight: Font.DemiBold
    }
    FButton {
        anchors.right: parent.right; anchors.rightMargin: Theme.s2; y: Theme.s2
        iconName: "x"; iconSize: 14; implicitWidth: 28; implicitHeight: 28; text: qsTr("Close panel"); showText: false; tip: qsTr("Close panel")
        onClicked: root.page.hideInspector()
    }
    Loader {
        anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; topMargin: Theme.s2 }
        source: root.info && root.info.url ? root.info.url : ""
        onLoaded: { if ("page" in item) item.page = root.page; if ("controller" in item) item.controller = root.info.controller }
    }
}
