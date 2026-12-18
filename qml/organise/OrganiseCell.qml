import QtQuick
import Folio.Ui

// One page of the grid: thumbnail, size badge, rotation badge, page number.
Item {
    id: cell
    required property var canvas
    required property int index
    required property int pageNumber
    required property bool selected
    required property string token
    required property string badge
    required property int rotation
    required property real aspect
    required property bool isCurrent
    objectName: "organise-cell-" + index

    readonly property bool hovered: canvas.hoverPage === index
    readonly property bool dragged: canvas.dragging && selected
    readonly property real pageAspect: aspect > 0 ? aspect : 1 / 1.414
    readonly property real pw: Math.min(canvas.thumb, canvas.boxH * pageAspect)
    readonly property real ph: pw / pageAspect
    readonly property string url: canvas.controller ? "image://orgthumb/" + canvas.controller.docId + "/" + index + "/" + token : ""
    property string shown: ""
    opacity: dragged ? 0.35 : 1

    Rectangle {
        anchors.fill: parent; anchors.margins: 2
        radius: 6
        color: cell.selected ? Theme.accentSoft : (cell.hovered ? Theme.hover : "transparent")
        border.width: cell.selected ? 2 : 0; border.color: Theme.accent
    }
    Rectangle {
        visible: cell.isCurrent && cell.canvas.activeFocus
        anchors.fill: parent; anchors.margins: 3
        radius: 5; color: "transparent"; border.width: 1; border.color: Theme.accent; opacity: 0.8
    }
    Item {
        id: box
        x: cell.canvas.pad; y: cell.canvas.pad
        width: cell.canvas.thumb; height: cell.canvas.boxH
        Rectangle {
            id: pageRect
            anchors.centerIn: parent
            width: Math.round(cell.pw); height: Math.round(cell.ph)
            color: "#ffffff"
            border.width: 1; border.color: Theme.borderStrong
            Image {   // the previous picture stays until the new one is ready
                anchors.fill: parent; anchors.margins: 1
                source: cell.shown
                visible: fresh.status !== Image.Ready
                fillMode: Image.PreserveAspectFit; smooth: true; asynchronous: true
                sourceSize: Qt.size(cell.canvas.wantedSide(), cell.canvas.wantedSide())
            }
            Image {
                id: fresh
                objectName: "organise-thumb-" + cell.index
                anchors.fill: parent; anchors.margins: 1
                source: cell.url
                visible: status === Image.Ready
                fillMode: Image.PreserveAspectFit; smooth: true; asynchronous: true
                sourceSize: Qt.size(cell.canvas.wantedSide(), cell.canvas.wantedSide())
                onStatusChanged: if (status === Image.Ready) cell.shown = source
            }
            Rectangle {   // size badge (only when the document mixes page sizes)
                visible: cell.badge !== ""
                anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 4
                width: badgeText.implicitWidth + 10; height: 18; radius: 4
                color: Theme.surface; opacity: 0.92; border.width: 1; border.color: Theme.border
                Text { id: badgeText; anchors.centerIn: parent; text: cell.badge; font.pixelSize: 11; color: Theme.text }
            }
            Rectangle {   // rotation badge
                visible: cell.rotation !== 0
                anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.margins: 4
                width: rotRow.implicitWidth + 10; height: 18; radius: 4
                color: Theme.accent; opacity: 0.92
                Row { id: rotRow; anchors.centerIn: parent; spacing: 3
                    Icon { name: "rotate-cw"; size: 11; color: Theme.accentText; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: cell.rotation + "°"; font.pixelSize: 11; color: Theme.accentText; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
    }
    Text {
        x: 0; y: cell.canvas.pad + cell.canvas.boxH + 4
        width: parent.width; height: cell.canvas.labelH - 4
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        text: cell.pageNumber
        font.pixelSize: Theme.fontSize; font.weight: cell.selected ? Font.DemiBold : Font.Normal
        color: cell.selected ? Theme.accent : Theme.text
    }
}
