import QtQuick
import QtQuick.Controls
import Folio.Ui

// Page thumbnails (FR-VIEW-02): a virtualised list, only the visible rows exist; each row's asynchronous Image is
// served by the image://thumb provider on the image loader thread, so scrolling never waits for MuPDF.
Item {
    id: root
    property var controller
    property var page
    readonly property int cellW: 148
    readonly property int cellH: 202

    ListView {
        id: list
        objectName: "thumb-list"
        anchors.fill: parent
        clip: true
        model: root.controller ? root.controller.model : null
        currentIndex: root.controller ? root.controller.current : -1
        cacheBuffer: root.cellH
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        highlightMoveDuration: 0
        ScrollBar.vertical: FScrollBar { }
        Accessible.name: qsTr("Page thumbnails")
        Keys.onPressed: (e) => {
            var c = root.controller
            if (!c) return
            if (e.key === Qt.Key_Down) c.step(1)
            else if (e.key === Qt.Key_Up) c.step(-1)
            else if (e.key === Qt.Key_PageDown) c.step(Math.max(1, Math.floor(height / root.cellH)))
            else if (e.key === Qt.Key_PageUp) c.step(-Math.max(1, Math.floor(height / root.cellH)))
            else if (e.key === Qt.Key_Home) c.step(-100000)
            else if (e.key === Qt.Key_End) c.step(100000)
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) c.activate(currentIndex)
            else return
            e.accepted = true
        }
        delegate: Item {
            id: cell
            objectName: "thumb-" + index
            required property int index
            required property int number
            required property real aspect
            required property string source
            width: list.width; height: root.cellH
            readonly property bool selected: index === list.currentIndex
            readonly property real boxW: Math.min(120, 160 / Math.max(0.2, aspect))
            readonly property real boxH: boxW * aspect

            Rectangle {
                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; anchors.topMargin: 3; anchors.bottomMargin: 3
                radius: 8
                color: cell.selected ? Theme.accentSoft : (hover.hovered ? Theme.hover : "transparent")
                border.width: cell.selected ? 2 : 0
                border.color: Theme.accent
            }
            Rectangle {
                id: paper
                x: (parent.width - width) / 2
                y: 8 + 160 - height
                width: cell.boxW; height: cell.boxH
                color: "#ffffff"
                border.width: 1; border.color: cell.selected ? Theme.accent : Theme.borderStrong
                Timer { id: settle; interval: 90; running: true; onTriggered: img.armed = true }   // rows flicked past are never requested
                Image {
                    id: img
                    property bool armed: false
                    anchors.fill: parent; anchors.margins: 1
                    source: armed ? cell.source : ""
                    asynchronous: true
                    cache: true
                    fillMode: Image.Stretch
                    smooth: true; mipmap: true
                    opacity: status === Image.Ready ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: 120 } }
                }
            }
            Text {
                x: 0; width: parent.width; y: 8 + 160 + 6
                horizontalAlignment: Text.AlignHCenter
                text: cell.number
                color: cell.selected ? Theme.accent : Theme.textMuted
                font.pixelSize: Theme.fontSmall
                font.weight: cell.selected ? Font.DemiBold : Font.Normal
            }
            HoverHandler { id: hover }
            MouseArea {
                anchors.fill: parent
                onClicked: root.controller.activate(cell.index)
            }
        }
    }
    Connections {
        target: root.controller ? root.controller : null
        ignoreUnknownSignals: true
        function onCurrentChanged() { list.positionViewAtIndex(root.controller.current, ListView.Contain) }
    }
    Component.onCompleted: if (root.controller) list.positionViewAtIndex(root.controller.current, ListView.Contain)
    onControllerChanged: if (controller) Qt.callLater(function () { if (root && root.controller) list.positionViewAtIndex(root.controller.current, ListView.Contain) })
}
