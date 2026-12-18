import QtQuick
import Folio.Ui

// Thin overlay scroll bars for a DocView (vertical + horizontal), visible on hover/scroll.
Item {
    id: root
    required property var view
    property bool active: false
    Timer { id: hideTimer; interval: 900; onTriggered: root.active = false }
    Connections { target: root.view; function onScrolled() { root.active = true; hideTimer.restart() } }
    // a full-size HoverHandler here would swallow the canvas' own hover events (link cursor); hover only on the bar strips
    readonly property bool barHovered: vhover.hovered || hhover.hovered

    // vertical
    Rectangle {
        id: vtrack
        visible: root.view && root.view.contentHeight > root.view.height + 1
        anchors.right: parent.right; anchors.rightMargin: 2; y: 4; height: parent.height - 8; width: 10
        color: "transparent"
        HoverHandler { id: vhover; acceptedDevices: PointerDevice.Mouse }
        opacity: root.active || root.barHovered || vdrag.active ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        Rectangle {
            id: vthumb
            width: vdrag.active || vh.hovered ? 8 : 6; anchors.right: parent.right; radius: width / 2
            color: vdrag.active ? Theme.textMuted : Theme.borderStrong
            height: Math.max(36, vtrack.height * root.view.height / root.view.contentHeight)
            y: root.view.maxScrollY > 0 ? (vtrack.height - height) * root.view.scrollY / root.view.maxScrollY : 0
            HoverHandler { id: vh }
            DragHandler { id: vdrag; target: null; yAxis.enabled: true; xAxis.enabled: false
                onTranslationChanged: {}
                property real startY
                onActiveChanged: if (active) startY = root.view.scrollY
                onActiveTranslationChanged: root.view.scrollY = startY + activeTranslation.y * root.view.contentHeight / vtrack.height }
        }
        TapHandler { onTapped: (p) => root.view.scrollY = (p.position.y / vtrack.height) * root.view.contentHeight - root.view.height / 2 }
        z: -1
    }
    // horizontal
    Rectangle {
        id: htrack
        visible: root.view && root.view.contentWidth > root.view.width + 1
        anchors.bottom: parent.bottom; anchors.bottomMargin: 2; x: 4; width: parent.width - 8 - 12; height: 10
        color: "transparent"
        HoverHandler { id: hhover; acceptedDevices: PointerDevice.Mouse }
        opacity: root.active || root.barHovered || hdrag.active ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        Rectangle {
            height: 6; anchors.bottom: parent.bottom; radius: 3
            color: hdrag.active ? Theme.textMuted : Theme.borderStrong
            width: Math.max(36, htrack.width * root.view.width / root.view.contentWidth)
            x: root.view.maxScrollX > 0 ? (htrack.width - width) * root.view.scrollX / root.view.maxScrollX : 0
            DragHandler { id: hdrag; target: null; xAxis.enabled: true; yAxis.enabled: false
                property real startX
                onActiveChanged: if (active) startX = root.view.scrollX
                onActiveTranslationChanged: root.view.scrollX = startX + activeTranslation.x * root.view.contentWidth / htrack.width }
        }
    }
}
