import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Thumbnail size slider of the Organise toolbar (small picture - slider - large picture).
Item {
    id: root
    property var controller
    implicitWidth: row.implicitWidth + Theme.s2
    implicitHeight: Theme.controlHeight
    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.s2
        Icon { name: "image"; size: 14; color: Theme.textMuted }
        FSlider {
            objectName: "organise-size"
            Layout.preferredWidth: 110
            from: root.controller ? root.controller.minThumb : 80
            to: root.controller ? root.controller.maxThumb : 320
            stepSize: 10
            value: root.controller ? root.controller.thumbSize : 150
            onMoved: if (root.controller) root.controller.thumbSize = value
            Accessible.name: qsTr("Thumbnail size")
        }
        Icon { name: "image"; size: 22; color: Theme.textMuted }
    }
}
