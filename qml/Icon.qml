import QtQuick
import Folio.Ui

// A Lucide icon from resources/icons (name without .svg), drawn in `color`.
Item {
    id: root
    property string name
    property color color: Theme.text
    property int size: Theme.icon
    property real strokeWidth: 1.75
    implicitWidth: size
    implicitHeight: size
    Image {
        anchors.fill: parent
        visible: root.name !== ""
        source: root.name === "" ? "" : "image://icon/" + root.name + "?sw=" + root.strokeWidth + "&color=" + encodeURIComponent(String(root.color))
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        smooth: true
        mipmap: true
        fillMode: Image.PreserveAspectFit
    }
}
